#include "views/Wallpaper.h"
#include "views/ImagoPalette.h"
#include "views/MainTabs.h"

#include "Settings.h"
#include "Paths.h"
#include "ThemeData.h"
#include "Window.h"
#include "renderers/Renderer.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"
#include "LocaleES.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <set>

namespace
{
	unsigned int blendRgb(unsigned int rgba, unsigned int other, float amount)
	{
		auto mix = [&](unsigned int shift)
		{
			float a = (float)((rgba >> shift) & 0xFF);
			float b = (float)other;
			return (unsigned int)std::min(255.0f, std::max(0.0f, a * (1 - amount) + b * amount));
		};

		return (mix(24) << 24) | (mix(16) << 16) | (mix(8) << 8) | (rgba & 0xFF);
	}

	float randomFloat(float low, float high)
	{
		return low + (high - low) * ((float)rand() / (float)RAND_MAX);
	}

	unsigned int lerpRgba(unsigned int a, unsigned int b, float t)
	{
		auto channel = [&](unsigned int shift)
		{
			float x = (float)((a >> shift) & 0xFF), y = (float)((b >> shift) & 0xFF);
			return (unsigned int)(x + (y - x) * t);
		};

		return (channel(24) << 24) | (channel(16) << 16) | (channel(8) << 8) | channel(0);
	}

	float ease(float t)
	{
		t = std::min(std::max(t, 0.0f), 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}

	bool isImage(const std::string& path)
	{
		std::string ext = Utils::String::toLower(Utils::FileSystem::getExtension(path));
		return ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".webp" || ext == ".bmp" || ext == ".svg";
	}
}

// ---------------------------------------------------------------------------------------------
// folders and steps

std::vector<std::string> WallpaperView::directories()
{
	return {
		Paths::getHomePath() + "/.local/share/retrobox/wallpapers",
		"/usr/local/share/retrobox/wallpapers",
		"/usr/share/retrobox/wallpapers"
	};
}

// Every image of the folders, by name (a name in two folders is the one of the first)
std::vector<std::string> WallpaperView::files()
{
	std::vector<std::string> result;
	std::set<std::string> names;

	for (const std::string& dir : directories())
	{
		if (!Utils::FileSystem::isDirectory(dir))
			continue;

		for (const std::string& file : Utils::FileSystem::getDirContent(dir))
		{
			if (!isImage(file) || Utils::FileSystem::isDirectory(file))
				continue;

			if (names.insert(Utils::String::toLower(Utils::FileSystem::getFileName(file))).second)
				result.push_back(file);
		}
	}

	std::sort(result.begin(), result.end(), [](const std::string& a, const std::string& b)
	{
		return Utils::String::toLower(Utils::FileSystem::getFileName(a)) < Utils::String::toLower(Utils::FileSystem::getFileName(b));
	});
	return result;
}

const std::vector<int>& WallpaperView::fadeSteps()
{
	static const std::vector<int> steps = { 500, 1000, 1500, 2000 };
	return steps;
}

const std::vector<int>& WallpaperView::intervalSteps()
{
	static const std::vector<int> steps = { 5, 10, 15, 30, 60, 120, 300, 600, 900, 1800 };
	return steps;
}

std::string WallpaperView::intervalLabel(int seconds)
{
	if (seconds < 60)
		return std::to_string(seconds) + " s";

	return std::to_string(seconds / 60) + " min";
}

std::string WallpaperView::fadeLabel(int ms)
{
	char buffer[16];
	snprintf(buffer, sizeof(buffer), "%.1f s", ms / 1000.0f);
	return buffer;
}

WallpaperView::Mode WallpaperView::mode()
{
	std::string value = Settings::getInstance()->getString("WallpaperMode");
	if (value == "fixed") return Mode::Fixed;
	if (value == "random") return Mode::Random;
	if (value == "alphabetical") return Mode::Alphabetical;
	return Mode::Default;
}

// ---------------------------------------------------------------------------------------------

WallpaperView::WallpaperView(Window* window)
	: GuiComponent(window), mMode(Mode::Default), mFadeMs(1000), mIntervalMs(60000), mKenBurns(false), mIndex(-1),
	mHasCurrent(false), mFading(false), mFadeElapsed(0), mShown(0)
{
	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());
	reload();
}

static int nearestStep(const std::vector<int>& steps, int value, int fallback)
{
	if (value <= 0)
		return fallback;

	int best = steps.front();
	for (int step : steps)
		if (std::abs(step - value) < std::abs(best - value))
			best = step;
	return best;
}

void WallpaperView::reload()
{
	mMode = mode();
	mFixed = Settings::getInstance()->getString("WallpaperFixed");
	mColorId = Settings::getInstance()->getString("WallpaperColor");
	mFadeMs = nearestStep(fadeSteps(), atoi(Settings::getInstance()->getString("WallpaperFade").c_str()), 1000);
	mIntervalMs = nearestStep(intervalSteps(), atoi(Settings::getInstance()->getString("WallpaperInterval").c_str()), 60) * 1000;
	mKenBurns = Settings::getInstance()->getBool("WallpaperKenBurns") && (mMode == Mode::Random || mMode == Mode::Alphabetical);

	mFiles = files();
	mIndex = -1;
	mFading = false;
	mHasCurrent = false;
	mCurrent.image.reset();
	mNext.image.reset();
	showFirst();
}

// Loads an image as a layer: it covers the screen; a Ken Burns motion is chosen at random
bool WallpaperView::load(Layer& layer, const std::string& path)
{
	if (path.empty() || !Utils::FileSystem::exists(path))
		return false;

	layer.path = path;
	layer.image = std::unique_ptr<ImageComponent>(new ImageComponent(mWindow));
	layer.image->setImage(path);
	layer.age = 0;
	layer.vector = Utils::String::toLower(Utils::FileSystem::getExtension(path)) == ".svg";

	// it covers the screen, whatever its size (known when it is loaded)
	layer.image->setOrigin(0.5f, 0.5f);
	layer.image->setMinSize(mSize.x(), mSize.y());
	layer.image->setPosition(mSize.x() / 2, mSize.y() / 2);

	// in or out, always a slow motion that never shows an edge (the zoom is a transform, so it
	// does not make a vector image be drawn again)
	bool zoomIn = rand() % 2 == 0;
	float low = 1.0f, high = randomFloat(1.12f, 1.25f);
	layer.zoom0 = zoomIn ? low : high;
	layer.zoom1 = zoomIn ? high : low;
	layer.panX0 = randomFloat(-1, 1);
	layer.panY0 = randomFloat(-1, 1);
	layer.panX1 = randomFloat(-1, 1);
	layer.panY1 = randomFloat(-1, 1);
	return true;
}

void WallpaperView::showFirst()
{
	std::string path;

	if (mMode == Mode::Fixed)
		path = mFixed;
	else if (mMode != Mode::Default && !mFiles.empty())
	{
		path = pickNext();
	}

	mHasCurrent = load(mCurrent, path);
	mShown = 0;
}

// The next one: in order, or at random but not the same
std::string WallpaperView::pickNext()
{
	if (mFiles.empty())
		return "";

	if (mMode == Mode::Alphabetical)
		mIndex = (mIndex + 1) % (int)mFiles.size();
	else if (mFiles.size() == 1)
		mIndex = 0;
	else
	{
		int next = mIndex;
		while (next == mIndex)
			next = rand() % (int)mFiles.size();
		mIndex = next;
	}

	return mFiles[mIndex];
}

void WallpaperView::startNext()
{
	if (mFiles.size() < 2)
		return;

	// an image that cannot be read is skipped
	for (size_t tries = 0; tries < mFiles.size(); tries++)
		if (load(mNext, pickNext()))
		{
			mFading = true;
			mFadeElapsed = 0;
			return;
		}
}

void WallpaperView::update(int deltaTime)
{
	GuiComponent::update(deltaTime);

	if (!mHasCurrent || (mMode != Mode::Random && mMode != Mode::Alphabetical))
		return;

	mCurrent.age += deltaTime;

	if (mFading)
	{
		mFadeElapsed += deltaTime;
		mNext.age += deltaTime;

		if (mFadeElapsed >= mFadeMs)
		{
			mCurrent = std::move(mNext);
			mNext = Layer();
			mFading = false;
			mShown = 0;
		}
		return;
	}

	mShown += deltaTime;
	if (mShown >= mIntervalMs)
		startNext();
}

// A layer with its Ken Burns motion (it lasts what the image is shown plus the fades)
void WallpaperView::renderLayer(const Transform4x4f& trans, Layer& layer, unsigned char opacity)
{
	if (!layer.image)
		return;

	Transform4x4f t = trans;

	if (mKenBurns && !layer.vector)
	{
		float duration = (float)(mIntervalMs + 2 * mFadeMs);
		float k = ease(layer.age / duration);
		float zoom = layer.zoom0 + (layer.zoom1 - layer.zoom0) * k;
		float px = layer.panX0 + (layer.panX1 - layer.panX0) * k;
		float py = layer.panY0 + (layer.panY1 - layer.panY0) * k;

		// the room the zoom leaves on each side
		float roomX = mSize.x() * (zoom - 1) / 2, roomY = mSize.y() * (zoom - 1) / 2;

		t.translate(Vector3f(mSize.x() / 2 + px * roomX, mSize.y() / 2 + py * roomY, 0));
		t.scale(Vector3f(zoom, zoom, 1));
		t.translate(Vector3f(-mSize.x() / 2, -mSize.y() / 2, 0));
	}

	layer.image->setOpacity(opacity);
	layer.image->render(t);
}

void WallpaperView::render(const Transform4x4f& parentTrans)
{
	Transform4x4f trans = parentTrans * getTransform();

	if (!mHasCurrent)
	{
		renderDefault(trans, mSize.x(), mSize.y(), mColorId);
		return;
	}

	Renderer::pushClipRect(Renderer::Rect(0, 0, (int)mSize.x(), (int)mSize.y()));

	renderLayer(trans, mCurrent, 255);
	if (mFading)
		renderLayer(trans, mNext, (unsigned char)(255.0f * std::min(1.0f, mFadeElapsed / std::max(1, mFadeMs))));

	Renderer::popClipRect();
}

// ---------------------------------------------------------------------------------------------
// the default background

void WallpaperView::renderDefault(const Transform4x4f& trans, float width, float height, const std::string& colorId)
{
	unsigned int base = menuPanelColor() | 0xFF;

	// a light theme: a light page, almost white above, with the squares darker than it
	const bool light = lightScheme();
	unsigned int top = light ? blendRgb(base, 255, 0.60f) : blendRgb(base, 255, 0.10f);
	unsigned int bottom = light ? blendRgb(base, 255, 0.25f) : blendRgb(base, 0, 0.55f);

	// one of the colors of imago: its gradient, light above and dark below
	const ImagoColor* color = imagoColor(colorId);
	if (color != nullptr)
	{
		top = color->light;
		bottom = color->dark;
		auto average = [&](unsigned int shift) { return (((color->light >> shift) & 0xFF) + ((color->dark >> shift) & 0xFF)) / 2; };
		base = (average(24) << 24) | (average(16) << 16) | (average(8) << 8) | 0xFF;
	}

	Renderer::setMatrix(trans);
	Renderer::drawRect(0, 0, width, height, top, bottom, true);

	// the squares of the imago wallpaper (the same sizes, columns 88 apart on a screen of 1280x720; the
	// pitch grows with the height) but the other way round: the small ones in the middle and the big ones
	// towards the sides, each centered on its place, the same at both sides of the middle. The columns and
	// rows are as many as fill the screen, so it is the same on any size.
	static const float SIZES[] = { 50, 54, 58, 62, 66, 68, 72 }; // by the distance to the middle
	float scale = height / 720.0f;
	float pitch = 88.0f * scale;
	int columns = std::max(1, (int)(width / pitch));
	int rows = std::max(1, (int)(height / pitch));

	// the rows are centered on the screen, the columns too
	float offsetX = (width - columns * pitch) / 2;
	float offsetY = (height - rows * pitch) / 2;

	// The squares fade across the screen: the brightest in the middle, darker towards the sides (within
	// limits). Lighter than the page, and see-through like the original; darker than it on a light page,
	// where the ones at the sides are not as dark as they were.
	const unsigned int middleTint = light ? ((blendRgb(base, 0, 0.04f) & 0xFFFFFF00) | 0x40) : ((blendRgb(base, 255, 0.16f) & 0xFFFFFF00) | 0x80);
	const unsigned int sideTint = light ? ((blendRgb(base, 0, 0.09f) & 0xFFFFFF00) | 0x62) : ((blendRgb(base, 255, 0.16f) & 0xFFFFFF00) | 0x34);

	// how far from the middle (0) to a side (1) a place of the screen is
	auto tintAt = [&](float x)
	{
		float t = std::min(1.0f, std::fabs(x - width / 2) / (width / 2));
		return lerpRgba(middleTint, sideTint, t * t);
	};

	for (int row = 0; row < rows; row++)
		for (int column = 0; column < columns; column++)
		{
			float distance = std::fabs(column + 0.5f - columns / 2.0f);
			int index = std::min(6, (int)distance);
			float side = SIZES[index] * scale;

			float cx = offsetX + (column + 0.5f) * pitch;
			float cy = offsetY + (row + 0.5f) * pitch;
			// a gradient inside each square, so the fade has no steps between them
			Renderer::drawRect(cx - side / 2, cy - side / 2, side, side, tintAt(cx - side / 2), tintAt(cx + side / 2), false);
		}
}
