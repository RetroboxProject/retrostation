#include <chrono>
#include "views/MainTabs.h"
#include "views/ViewController.h"

#include "renderers/Renderer.h"
#include "ThemeData.h"
#include "UiMetrics.h"
#include "LocaleES.h"
#include "Window.h"
#include "components/ImageComponent.h"
#include "components/TextComponent.h"
#include "Paths.h"
#include "utils/FileSystemUtil.h"
#include <map>
#include <memory>

#include <algorithm>
#include <cmath>
#include <vector>

static float luma(unsigned int rgba, unsigned int under)
{
	float a = (rgba & 0xFF) / 255.0f;
	auto channel = [&](int shift) { return (((rgba >> shift) & 0xFF) * a + ((under >> shift) & 0xFF) * (1.0f - a)) / 255.0f; };
	return 0.299f * channel(24) + 0.587f * channel(16) + 0.114f * channel(8);
}

unsigned int menuSelectionColor()
{
	unsigned int color = ThemeData::getMenuTheme()->Text.selectorColor;
	return (color & 0xFF) >= 0x80 ? color : 0xFFFFFF30;
}

unsigned int menuSelectionTextColor()
{
	auto theme = ThemeData::getMenuTheme();
	unsigned int background = menuSelectionColor();
	unsigned int text = (background & 0xFF) >= 0x80 ? theme->Text.selectedColor : theme->Text.color;

	// over the dark base the views are drawn on
	if (fabsf(luma(background, 0x101010FF) - luma(text, 0x101010FF)) >= 0.35f)
		return text;

	return luma(background, 0x101010FF) > 0.5f ? 0x000000FF : 0xFFFFFFFF;
}

void placeTitle(TextComponent* title)
{
	title->setFont(UiMetrics::titleFont());
	title->setColor(statusTextColor(lightScheme()));
	title->setHorizontalAlignment(ALIGN_LEFT);
	title->setVerticalAlignment(ALIGN_CENTER);
	title->setPosition(UiMetrics::pageMargin(), UiMetrics::titleTop());
	title->setSize(Renderer::getScreenWidth() * 0.5f, UiMetrics::titleHeight());
}

unsigned int menuPanelColor()
{
	return ThemeData::getMenuTheme()->getPanelColor();
}

unsigned int faintText(unsigned int alpha)
{
	return (ThemeData::getMenuTheme()->Text.color & 0xFFFFFF00) | (alpha & 0xFF);
}

// Light when the background of the menus is lighter than the text drawn on it. Going by the text alone was wrong for a theme
// with a dark panel and grey text: the wallpaper was dark and the fades at its edges were light.
bool lightScheme()
{
	auto theme = ThemeData::getMenuTheme();
	return luma(theme->getPageColor(), 0) > luma(theme->Text.color | 0xFF, 0);
}

bool lightScreen()
{
	return ViewController::hasInstance() ? ViewController::get()->lightScreen() : lightScheme();
}

unsigned int statusTextColor(bool light)
{
	return light ? 0x2E2E2EFF : 0xF0F0F0FF;
}

// a part of the height, but never sharper than what a panel of that height can have
float panelRadius(float height)
{
	return std::max(4.0f, std::min(height * 0.3f, Renderer::getScreenHeight() * 0.022f));
}

void drawPanel(float x, float y, float w, float h, unsigned int color, float radius)
{
	if (radius < 0)
		radius = panelRadius(h);

	radius = std::min(radius, std::min(w, h) / 2);
	if (radius < 1.0f)
		Renderer::drawRect(x, y, w, h, color);
	else
		Renderer::drawRoundRect(x, y, w, h, radius, color);
}

unsigned int lighter(unsigned int rgba, float amount)
{
	unsigned int out = rgba & 0xFF;
	for (int shift = 24; shift >= 8; shift -= 8)
	{
		const float channel = (float)((rgba >> shift) & 0xFF);
		out |= (unsigned int)(channel + (255.0f - channel) * amount) << shift;
	}

	return out;
}

float buttonLight(float light, bool pressed, bool hover, int deltaTime)
{
	const float target = pressed ? 0.8f : hover ? 0.4f : 0.0f;
	return light + (target - light) * std::min(1.0f, deltaTime / (target > light ? 60.0f : 220.0f));
}

unsigned int buttonFill(float light)
{
	return faintText((unsigned int)(0x30 + 0x48 * light));
}

void drawButton(Window* window, const Transform4x4f& trans, const Renderer::Rect& rect, unsigned int fill, bool selected, bool round)
{
	const float x = (float)rect.x, y = (float)rect.y, w = (float)rect.w, h = (float)rect.h;
	const float radius = round ? std::min(w, h) / 2.0f : uiRadius();

	Renderer::setMatrix(trans);
	drawShadow(x, y, w, h, radius, h * 0.3f, 0.13f);
	drawPanel(x, y, w, h, fill, radius);
	drawVolume(window, trans, x, y, w, h, radius);
	if (selected)
		drawOutline(x, y, w, h, ThemeData::getMenuTheme()->Text.color, uiLine(), radius);
}

void drawViewBackground(float width, float height)
{
	// from dark gray to black, or from very light gray to a less light one under a light scheme
	if (lightScheme())
		Renderer::drawRect(0.0f, 0.0f, width, height, 0xF0F0F0FF, 0xD2D2D2FF, true);
	else
		Renderer::drawRect(0.0f, 0.0f, width, height, 0x2E2E2EFF, 0x000000FF, true);
}

float uiLine()
{
	return std::max(4.0f, Renderer::getScreenHeight() * 0.0065f);
}

float uiRadius()
{
	return std::max(4.0f, Renderer::getScreenHeight() * 0.014f);
}

// One ring: the stroke is `line` thick, the same in the corners as along the sides
static void drawRing(float x, float y, float w, float h, unsigned int color, float line, float radius)
{
	radius = std::min(radius, std::min(w, h) / 2);
	const float inner = std::max(0.0f, radius - line);
	const unsigned int c = Renderer::convertColor(color);

	// around the four corners (the same centers for both edges of the stroke), from the top left
	const int steps = radius < 1.0f ? 1 : 6;
	const float cx[4] = { x + radius, x + w - radius, x + w - radius, x + radius };
	const float cy[4] = { y + radius, y + radius, y + h - radius, y + h - radius };
	const float start[4] = { (float)M_PI, 1.5f * (float)M_PI, 0.0f, 0.5f * (float)M_PI };

	std::vector<Renderer::Vertex> strip;
	for (int corner = 0; corner < 4; corner++)
		for (int i = 0; i <= steps; i++)
		{
			float angle = start[corner] + ((float)M_PI / 2.0f) * (float)i / (float)steps;
			float dx = std::cos(angle), dy = std::sin(angle);
			strip.push_back(Renderer::Vertex(Vector2f(cx[corner] + dx * radius, cy[corner] + dy * radius), Vector2f(0, 0), c));
			strip.push_back(Renderer::Vertex(Vector2f(cx[corner] + dx * inner, cy[corner] + dy * inner), Vector2f(0, 0), c));
		}

	// closed: back to the first pair
	strip.push_back(strip[0]);
	strip.push_back(strip[1]);

	Renderer::bindTexture(0);
	Renderer::drawTriangleStrips(strip.data(), (unsigned int)strip.size());
}

// The ring of the cursor, around the shape without covering it, in two tones: the color given, between two thin
// rings of the opposite one, so it is seen over anything, light or dark (a picture, a panel, the page). It breathes between the color and a
// dimmer shade of it.
void drawOutline(float x, float y, float w, float h, unsigned int color, float line, float radius)
{
	if (line < 0)
		line = uiLine();
	if (radius < 0)
		radius = uiRadius();

	radius = std::min(radius, std::min(w, h) / 2);

	const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
	const float mix = 0.5f + 0.5f * (float)std::sin(seconds * 2.0 * M_PI / 1.1);
	const float keep = 1.0f - 0.38f * mix;
	const unsigned int shaded = (((unsigned int)((color >> 24 & 0xFF) * keep)) << 24) | (((unsigned int)((color >> 16 & 0xFF) * keep)) << 16) |
		(((unsigned int)((color >> 8 & 0xFF) * keep)) << 8) | (color & 0xFF);

	// the opposite of the color: dark for a light one, light for a dark one
	const float luminance = (0.299f * (color >> 24 & 0xFF) + 0.587f * (color >> 16 & 0xFF) + 0.114f * (color >> 8 & 0xFF)) / 255.0f;
	const unsigned int contrast = (luminance < 0.5f ? 0xFFFFFF00 : 0x00000000) | (color & 0xFF);
	const float halo = std::max(1.5f, line * 0.4f);

	// the main ring is `line` thick, with a thin one on each side; all of it is outside of the shape, which is
	// not covered
	const float inner = halo, mainAt = halo + line, outer = halo + line + halo;
	drawRing(x - inner, y - inner, w + 2 * inner, h + 2 * inner, contrast, halo, radius + inner);
	drawRing(x - mainAt, y - mainAt, w + 2 * mainAt, h + 2 * mainAt, shaded, line, radius + mainAt);
	drawRing(x - outer, y - outer, w + 2 * outer, h + 2 * outer, contrast, halo, radius + outer);
}

// Rings around the shape, each a little further and weaker than the one before. They are only outside of it,
// so a panel that is see-through is not darker for it.
void drawShadow(float x, float y, float w, float h, float radius, float reach, float strength)
{
	const int rings = 5;
	const float step = reach / (float)rings;

	// always dark; much fainter under a light theme, where a shadow is only a hint
	const unsigned int rgb = 0x00000000;
	if (lightScheme())
		strength *= 0.4f;

	for (int i = 1; i <= rings; i++)
	{
		float fall = 1.0f - ((float)i - 0.5f) / (float)rings;
		unsigned char alpha = (unsigned char)std::min(255.0f, 255.0f * strength * fall * fall);
		if (alpha == 0)
			continue;

		float grow = step * (float)i;
		Renderer::drawSolidRectangle(x - grow, y - grow, w + 2 * grow, h + 2 * grow, 0x00000000, rgb | alpha, step + 0.5f, radius + grow);
	}
}

float sectionFadeOpacity(float elapsed)
{
	if (elapsed < SECTION_FADE_OUT)
		return elapsed / SECTION_FADE_OUT;

	if (elapsed < SECTION_FADE_OUT + SECTION_FADE_WAIT)
		return 1.0f;

	float back = (elapsed - SECTION_FADE_OUT - SECTION_FADE_WAIT) / SECTION_FADE_IN;
	return std::max(0.0f, 1.0f - back);
}

std::string sectionTransitionStyle()
{
	if (Settings::PowerSaverMode() == "instant")
		return "instant";

	const std::string style = Settings::TransitionStyle();
	if (style == "instant" || style == "fade")
		return style;

	return "slide";
}

void drawEdgeFades(float width, float height, bool light)
{
	const unsigned int rgb = light ? 0xFFFFFF00 : 0x00000000;

	// the same at both edges: a soft ramp (it eases out) that never gets to opaque
	const float fade = height * 0.20f;
	const float strongest = 0.7f;
	const int steps = 8;

	// both ramps in one draw: a strip of rows (the colors go from one row to the next)
	std::vector<Renderer::Vertex> top, bottom;
	top.reserve(2 * (steps + 1));
	bottom.reserve(2 * (steps + 1));

	auto row = [&](std::vector<Renderer::Vertex>& rows, float y, float t)
	{
		const unsigned int c = Renderer::convertColor(rgb | (unsigned int)(strongest * (1.0f - t) * (1.0f - t) * 255.0f));
		rows.push_back(Renderer::Vertex(Vector2f(0.0f, y), Vector2f(0, 0), c));
		rows.push_back(Renderer::Vertex(Vector2f(width, y), Vector2f(0, 0), c));
	};

	// the top, from the edge in; the bottom, from the inside out to the edge
	for (int i = 0; i <= steps; i++)
		row(top, (float)i / steps * fade, (float)i / steps);

	for (int i = steps; i >= 0; i--)
		row(bottom, height - (float)i / steps * fade, (float)i / steps);

	// joined by repeating the last vertex of the first and the first of the second
	std::vector<Renderer::Vertex> strip = top;
	strip.push_back(top.back());
	strip.push_back(bottom.front());
	strip.insert(strip.end(), bottom.begin(), bottom.end());

	Renderer::bindTexture(0);
	Renderer::drawTriangleStrips(strip.data(), (unsigned int)strip.size());
}

// (one window, so one set of pictures) A picture of light and shade for a shape of this size: a highlight along the top, a shadow along the bottom and a thin
// rim that is light above and dark below. It goes over the fill of the shape, under what is drawn on it.
static std::map<std::string, std::unique_ptr<ImageComponent>>& volumes = *new std::map<std::string, std::unique_ptr<ImageComponent>>(); // (never deleted: the window goes before)

static ImageComponent* volumeFor(Window* window, float w, float h, float radius)
{
	// Sizes are rounded up to a multiple of 4 so that many shapes share one picture; the picture is then resized to the real size
	const auto quantize = [](float v) { return std::max(4, ((int)std::ceil(v) + 3) / 4 * 4); };
	const int pw = quantize(w), ph = quantize(h);
	const int pr = std::max(0, (int)std::round(std::min(radius * pw / std::max(w, 1.0f), std::min(pw, ph) / 2.0f)));
	const std::string key = std::to_string(pw) + "x" + std::to_string(ph) + "_" + std::to_string(pr) + (lightScheme() ? "l" : "d");

	auto found = volumes.find(key);
	if (found != volumes.end())
	{
		found->second->setResize(w, h);
		return found->second.get();
	}

	// Only a few shapes are in use at any time; when the sizes change a lot (editing the tiles, say) start again
	// instead of keeping every picture. The caller uses the picture straight away, so none is in use here.
	if (volumes.size() >= 24)
		volumes.clear();

	const std::string folder = Paths::getUserEmulationStationPath() + "/cache/dock";
	Utils::FileSystem::createDirectory(folder);
	const std::string path = folder + "/volume_" + key + ".svg";

	// under a light scheme the highlight is hardly seen, so the shade does more of the work
	const std::string top = lightScheme() ? "0.32" : "0.24", bottom = lightScheme() ? "0.10" : "0.13";
	const std::string size = std::to_string(pw) + "\" height=\"" + std::to_string(ph);
	const std::string rect = "x=\"0.75\" y=\"0.75\" width=\"" + std::to_string(pw - 1.5f) + "\" height=\"" + std::to_string(ph - 1.5f) + "\" rx=\"" + std::to_string(std::max(0.0f, pr - 0.75f)) + "\"";

	const std::string svg = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" + size + "\" viewBox=\"0 0 " + std::to_string(pw) + " " + std::to_string(ph) + "\">"
		"<defs><linearGradient id=\"v\" gradientUnits=\"userSpaceOnUse\" x1=\"0\" y1=\"0\" x2=\"0\" y2=\"" + std::to_string(ph) + "\">"
		"<stop offset=\"0\" stop-color=\"#ffffff\" stop-opacity=\"" + top + "\"/><stop offset=\"0.25\" stop-color=\"#ffffff\" stop-opacity=\"0.07\"/><stop offset=\"0.5\" stop-color=\"#ffffff\" stop-opacity=\"0.0\"/>"
		"<stop offset=\"0.55\" stop-color=\"#000000\" stop-opacity=\"0.0\"/><stop offset=\"1\" stop-color=\"#000000\" stop-opacity=\"" + bottom + "\"/></linearGradient>"
		"<linearGradient id=\"r\" gradientUnits=\"userSpaceOnUse\" x1=\"0\" y1=\"0\" x2=\"0\" y2=\"" + std::to_string(ph) + "\">"
		"<stop offset=\"0\" stop-color=\"#ffffff\" stop-opacity=\"0.6\"/><stop offset=\"0.5\" stop-color=\"#ffffff\" stop-opacity=\"0.0\"/>"
		"<stop offset=\"1\" stop-color=\"#000000\" stop-opacity=\"0.35\"/></linearGradient></defs>"
		"<rect " + rect + " fill=\"url(#v)\"/><rect " + rect + " fill=\"none\" stroke=\"url(#r)\" stroke-width=\"1.5\"/></svg>";

	if (!Utils::FileSystem::exists(path) || Utils::FileSystem::readAllText(path) != svg)
	{
		FILE* file = fopen(path.c_str(), "wb");
		if (file != nullptr)
		{
			fwrite(svg.data(), 1, svg.size(), file);
			fclose(file);
			Utils::FileSystem::forgetFile(path);
		}
	}

	auto image = std::unique_ptr<ImageComponent>(new ImageComponent(window));
	image->setIsLinear(true);
	image->setImage(path);
	image->setResize(w, h);
	image->setOrigin(0.0f, 0.0f);
	return (volumes[key] = std::move(image)).get();
}

void drawVolume(Window* window, const Transform4x4f& trans, float x, float y, float w, float h, float radius)
{
	ImageComponent* volume = volumeFor(window, w, h, std::min(radius, std::min(w, h) / 2));
	volume->setPosition(x, y);
	volume->render(trans);
	Renderer::setMatrix(trans);
}
