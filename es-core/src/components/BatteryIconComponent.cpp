#include "components/BatteryIconComponent.h"
#include "Settings.h"
#include "watchers/BatteryLevelWatcher.h"
#include "resources/TextureResource.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace
{
	// The battery of the overlay (crates retrobox-overlay/src/ui/battery.rs, the same as the lock screen's), on its grid of
	// 24 units high: the body outlined, the nub, the level and, charging, a bolt with a gap around it. Each pixel is
	// sampled 4 x 4 times.
	const float GRID = 24.0f;
	const float WIDTH = 29.5f;

	float roundedBox(float px, float py, float x, float y, float w, float h, float radius)
	{
		radius = std::min(radius, std::min(w, h) / 2.0f);
		const float qx = std::fabs(px - (x + w / 2.0f)) - (w / 2.0f - radius);
		const float qy = std::fabs(py - (y + h / 2.0f)) - (h / 2.0f - radius);
		const float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f);
		return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - radius;
	}

	struct Point { float x, y; };

	const Point BOLT[6] = { { 9.0f + 0.62f * 9.0f, 4.5f }, { 9.0f + 0.12f * 9.0f, 4.5f + 0.58f * 15.0f }, { 9.0f + 0.46f * 9.0f, 4.5f + 0.58f * 15.0f },
		{ 9.0f + 0.36f * 9.0f, 4.5f + 15.0f }, { 9.0f + 0.9f * 9.0f, 4.5f + 0.38f * 15.0f }, { 9.0f + 0.54f * 9.0f, 4.5f + 0.38f * 15.0f } };

	bool insideBolt(float px, float py)
	{
		bool inside = false;
		for (int i = 0, j = 5; i < 6; j = i++)
			if (((BOLT[i].y > py) != (BOLT[j].y > py)) && (px < (BOLT[j].x - BOLT[i].x) * (py - BOLT[i].y) / (BOLT[j].y - BOLT[i].y) + BOLT[i].x))
				inside = !inside;
		return inside;
	}

	float distanceToBolt(float px, float py)
	{
		float best = 1e9f;
		for (int i = 0, j = 5; i < 6; j = i++)
		{
			const float dx = BOLT[i].x - BOLT[j].x, dy = BOLT[i].y - BOLT[j].y;
			const float t = std::min(1.0f, std::max(0.0f, ((px - BOLT[j].x) * dx + (py - BOLT[j].y) * dy) / (dx * dx + dy * dy)));
			const float cx = BOLT[j].x + t * dx - px, cy = BOLT[j].y + t * dy - py;
			best = std::min(best, std::sqrt(cx * cx + cy * cy));
		}
		return best;
	}

	// RGBA (straight alpha) of the icon `height` pixels high; the level in red when low
	std::vector<unsigned char> renderBattery(int percent, bool charging, int height, unsigned int color, int& width)
	{
		width = std::max(1, (int)std::lround(height * WIDTH / GRID));
		std::vector<unsigned char> out((size_t)width * height * 4, 0);

		const float unit = height / GRID;
		const float level = 19.0f * std::min(std::max(percent, 0), 100) / 100.0f;
		const bool low = !charging && percent <= 15;
		const unsigned int lowColor = 0xFF4D4DFF;
		const int S = 4;

		for (int y = 0; y < height; y++)
			for (int x = 0; x < width; x++)
			{
				float main = 0, red = 0;
				for (int sy = 0; sy < S; sy++)
					for (int sx = 0; sx < S; sx++)
					{
						const float gx = (x + (sx + 0.5f) / S) / unit, gy = (y + (sy + 0.5f) / S) / unit;

						bool cleared = false;
						bool bolt = false;
						if (charging)
						{
							bolt = insideBolt(gx, gy);
							cleared = bolt || distanceToBolt(gx, gy) <= 1.5f;
						}

						if (bolt)
						{
							main += 1;
							continue;
						}
						if (cleared)
							continue;

						if (std::fabs(roundedBox(gx, gy, 1.5f, 6.5f, 24.0f, 11.0f, 2.5f)) <= 1.0f || roundedBox(gx, gy, 26.0f, 9.5f, 3.0f, 5.0f, 1.0f) <= 0.0f)
							main += 1;
						else if (roundedBox(gx, gy, 4.0f, 9.0f, std::max(level, 1.0f), 6.0f, 1.0f) <= 0.0f)
						{
							if (low)
								red += 1;
							else
								main += 1;
						}
					}

				const float total = main + red;
				if (total <= 0)
					continue;

				const unsigned int c = red > 0 && main == 0 ? lowColor : color;
				float r = (c >> 24 & 0xFF), g = (c >> 16 & 0xFF), b = (c >> 8 & 0xFF);
				if (red > 0 && main > 0)
				{
					r = (r * main + (lowColor >> 24 & 0xFF) * red) / total;
					g = (g * main + (lowColor >> 16 & 0xFF) * red) / total;
					b = (b * main + (lowColor >> 8 & 0xFF) * red) / total;
				}

				unsigned char* pixel = &out[((size_t)y * width + x) * 4];
				pixel[0] = (unsigned char)std::lround(r);
				pixel[1] = (unsigned char)std::lround(g);
				pixel[2] = (unsigned char)std::lround(b);
				pixel[3] = (unsigned char)std::lround((total / (S * S)) * (c & 0xFF));
			}

		return out;
	}
}

BatteryIconComponent::BatteryIconComponent(Window* window) : ImageComponent(window), mDirty(true)
{	
	mIncharge = ResourceManager::getInstance()->getResourcePath(":/battery/incharge.svg");
	mFull = ResourceManager::getInstance()->getResourcePath(":/battery/full.svg");
	mAt75 = ResourceManager::getInstance()->getResourcePath(":/battery/75.svg");
	mAt50 = ResourceManager::getInstance()->getResourcePath(":/battery/50.svg");
	mAt25 = ResourceManager::getInstance()->getResourcePath(":/battery/25.svg");
	mEmpty = ResourceManager::getInstance()->getResourcePath(":/battery/empty.svg");

	mBatteryInfo = Utils::Platform::BatteryInformation();	

	WatchersManager::getInstance()->RegisterNotify(this);

	BatteryLevelWatcher* watcher = WatchersManager::GetComponent<BatteryLevelWatcher>();
	if (watcher != nullptr)
		mBatteryInfo = watcher->getBatteryInfo();
}

BatteryIconComponent::~BatteryIconComponent()
{
	WatchersManager::getInstance()->UnregisterNotify(this);
}

void BatteryIconComponent::OnWatcherChanged(IWatcher* component)
{
	BatteryLevelWatcher* watcher = dynamic_cast<BatteryLevelWatcher*>(component);
	if (watcher != nullptr)
	{
		mBatteryInfo = watcher->getBatteryInfo();
		mDirty = true;
	}
}

void BatteryIconComponent::update(int deltaTime)
{
	ImageComponent::update(deltaTime);

	if (!mDirty)
		return;

	if (Settings::getInstance()->getString("ShowBattery").empty())
		mBatteryInfo.hasBattery = false;
	else
		mBatteryInfo = Utils::Platform::queryBatteryInformation();

	setVisible(mBatteryInfo.hasBattery); // Settings::getInstance()->getBool("ShowNetworkIndicator") && !Utils::Platform::queryIPAddress().empty());

	if (mBatteryInfo.hasBattery && mOverlay)
	{
		updateOverlayImage();
	}
	else if (mBatteryInfo.hasBattery)
	{
		std::string txName = mIncharge;

		if (mBatteryInfo.isCharging && !mIncharge.empty())
			txName = mIncharge;
		else if (mBatteryInfo.level > 75 && !mFull.empty())
			txName = mFull;
		else if (mBatteryInfo.level > 50 && !mAt75.empty())
			txName = mAt75;
		else if (mBatteryInfo.level > 25 && !mAt50.empty())
			txName = mAt50;
		else if (mBatteryInfo.level > 5 && !mAt25.empty())
			txName = mAt25;
		else
			txName = mEmpty;

		setImage(txName);
	}

	mDirty = false;
}

void BatteryIconComponent::setOverlayStyle(int height, unsigned int color)
{
	if (mOverlay && mOverlayHeight == height && mOverlayColor == color)
		return;

	mOverlay = true;
	mOverlayHeight = height;
	mOverlayColor = color;
	mDirty = true;
}

void BatteryIconComponent::updateOverlayImage()
{
	int width = 0;
	std::vector<unsigned char> pixels = renderBattery(mBatteryInfo.level, mBatteryInfo.isCharging, mOverlayHeight, mOverlayColor, width);

	auto texture = TextureResource::get("");
	texture->initFromPixels(pixels.data(), width, mOverlayHeight);
	setColorShift(0xFFFFFFFF);
	setImage(texture);
	setMaxSize((float)width, (float)mOverlayHeight);
}

void BatteryIconComponent::applyTheme(const std::shared_ptr<ThemeData>& theme, const std::string& view, const std::string& element, unsigned int properties)
{
	ImageComponent::applyTheme(theme, view, element, properties);

	const ThemeData::ThemeElement* elem = theme->getElement(view, element, getThemeTypeName());
	if (!elem)
		return;

	if (elem->has("incharge") && ResourceManager::getInstance()->fileExists(elem->get<std::string>("incharge")))
		mIncharge = elem->get<std::string>("incharge");

	if (elem->has("full") && ResourceManager::getInstance()->fileExists(elem->get<std::string>("full")))
		mFull = elem->get<std::string>("full");

	if (elem->has("at75") && ResourceManager::getInstance()->fileExists(elem->get<std::string>("at75")))
		mAt75 = elem->get<std::string>("at75");

	if (elem->has("at50") && ResourceManager::getInstance()->fileExists(elem->get<std::string>("at50")))
		mAt50 = elem->get<std::string>("at50");

	if (elem->has("at25") && ResourceManager::getInstance()->fileExists(elem->get<std::string>("at25")))
		mAt25 = elem->get<std::string>("at25");

	if (elem->has("empty") && ResourceManager::getInstance()->fileExists(elem->get<std::string>("empty")))
		mEmpty = elem->get<std::string>("empty");
}

