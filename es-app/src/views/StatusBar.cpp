#include "views/StatusBar.h"
#include "views/MainTabs.h"

#include "Settings.h"
#include "UiMetrics.h"
#include "ThemeData.h"
#include "Window.h"
#ifdef __ANDROID__
#include "platform/android/AndroidBridge.h"
#endif
#include "renderers/Renderer.h"
#include "resources/Font.h"
#include <cmath>
#include <cstdlib>
#include <ctime>
#include "utils/FileSystemUtil.h"
#include "watchers/BatteryLevelWatcher.h"

#include <algorithm>

namespace
{
	// the same whatever the theme: light text on dark menus and dark on light ones
	unsigned int statusColor(bool light) { return statusTextColor(light); }
	unsigned int activityColor(bool light) { return light ? 0x2563D8FF : 0x8DB4FFFF; }
	unsigned int hotkeyColor(bool light) { return light ? 0xC83C3CFF : 0xFF9B9BFF; }

	// Red when little is left, green when it is full and plugged in, and as the rest of the line if not
	unsigned int batteryColor(bool light)
	{
		const auto battery = BatteryLevelWatcher::current();
		if (battery.isCharging && battery.level >= 100)
			return light ? 0x1E8E3EFF : 0x5EDC7AFF;
		if (!battery.isCharging && battery.level <= 15)
			return light ? 0xC62828FF : 0xFF5A5AFF;

		return statusColor(light);
	}

	// The overlay's status line (retrobox-overlay, src/ui/panel.rs), in the fractions of its unit
	const float OVERLAY_FONT = 0.0183f;   // FONT_SIZE_SMALL
	const float STATUS_SCALE = 1.25f;     // the status line is larger than the small text
	const float ICON_SCALE = 1.35f;       // the icons, relative to the capitals
	const float BATTERY_SCALE = 1.25f;    // the battery, relative to the icons (it is wide: it only takes half of its square)
	const float LETTER_HEIGHT = 0.7f;     // of the size of the font
	const float HALF_DIGIT = 0.355f;      // half the height of the digits, relative to the font's size
	const float LINE_SPACING = 1.5f;
	const float SIDE_MARGIN = 0.0171f * 0.67f;
	const float MERIDIEM_SCALE = 0.7f;

	std::string statusFontPath()
	{
		return FONT_PATH_BOLD;
	}
}

int StatusBar::sAppliedKey = -1;

// What is at the top of the screens: 0 the indicators of the frontend, 1 nothing, 2 the bar of Android
static int topMode()
{
	const std::string mode = Settings::getInstance()->getString("TopBarMode");
#ifdef __ANDROID__
	if (mode == "system")
		return 2;
#endif
	return mode == "none" ? 1 : 0;
}

void StatusBar::reserveTop()
{
	int height = 0;
#ifdef __ANDROID__
	if (topMode() == 2)
		height = std::max(0, AndroidBridge::statusBar(true, false));
#endif
	Renderer::setTopInset(height);
}

StatusBar::StatusBar(Window* window)
	: GuiComponent(window), mElapsed(1000), mHeight(0), mLight(false)
{
	mPads = std::unique_ptr<ControllerActivityComponent>(new ControllerActivityComponent(window));
	mBatteryIcon = std::unique_ptr<BatteryIconComponent>(new BatteryIconComponent(window));
	mBatteryText = std::unique_ptr<BatteryTextComponent>(new BatteryTextComponent(window));
	mNetwork = std::unique_ptr<NetworkIconComponent>(new NetworkIconComponent(window));
	mClock = std::unique_ptr<TextComponent>(new TextComponent(window));
	mMeridiem = std::unique_ptr<TextComponent>(new TextComponent(window));
	// the icons of the overlay (Remix Icon): connected, and without network
	mNetwork->setIcons(":/status/wifi.svg", ":/status/wifi-off.svg");

	mHeight = std::max(22.0f, Renderer::getScreenHeight() * 0.036f);
	sizes();

	mPads->setTextures(":/status/gamepad.svg", ":/status/gun.svg", ":/status/wheel.svg");
	mPads->setSpacing(mHeight * 0.3f);
	mPads->setSize(Renderer::getScreenWidth() * 0.4f, mHeight);

	// the controllers have their height; the line of the right has the overlay's
	mNetwork->setMaxSize(mIconSize, mIconSize);

	setSize((float)Renderer::getScreenWidth(), mHeight);
}

// The sizes of the overlay's status line (its `StatusLine`), from the unit: the font, the icons, and where the row is, which is
// closer to the edge of the screen above than at the sides (the row has its own room over the digits)
void StatusBar::sizes()
{
	const float unit = UiMetrics::unit();
	const float small = OVERLAY_FONT * unit;

	mFontSize = std::round(small * STATUS_SCALE);
	mRow = mFontSize * LINE_SPACING;
	mIconSize = std::max(1.0f, std::round(small * LETTER_HEIGHT * STATUS_SCALE * ICON_SCALE));
	mMargin = std::round(SIDE_MARGIN * unit);

	mTop = std::round(mMargin * 0.25f);
	mCenterY = mTop + mRow / 2.0f;
}

bool StatusBar::input(InputConfig* config, Input input)
{
	return mPads->input(config, input);
}

void StatusBar::update(int deltaTime)
{
	GuiComponent::update(deltaTime);
	mElapsed += deltaTime;

	// (the colors follow what is behind, which can change with the section, the theme and the wallpaper)
	const bool light = lightScreen();
	if (!mStyled || light != mLight)
	{
		mStyled = true;
		mLight = light;
		const unsigned int color = statusColor(light);
		// the font of the clock and the battery is always the same, as in the overlay and the greeter
		sizes();
		auto font = Font::get((int)mFontSize, statusFontPath());
		mBatteryText->setFont(font);
		mBatteryText->setColor(color);
		mClock->setFont(font);
		mClock->setColor(color);
		mMeridiem->setFont(Font::get((int)std::round(mFontSize * MERIDIEM_SCALE), statusFontPath()));
		mMeridiem->setColor(color);
		mBatteryIcon->setMaxSize(std::round(mIconSize * BATTERY_SCALE), std::round(mIconSize * BATTERY_SCALE));
		mNetwork->setColorShift(color);
		mPads->setColorShift(color);
		mPads->setActivityColor(activityColor(light));
		mPads->setHotkeyColor(hotkeyColor(light));
		mElapsed = 1000;
		mLayoutKey = -1;
	}

	// what is at the top: the indicators, nothing or (Android) its bar, transparent
	{
		const int mode = topMode();
#ifdef __ANDROID__
		// the bar of Android is shown (transparent) or hidden to match. Its icons are read over its strip, that only the library
		// has, or over the screen
		if (mode == 2 && mElapsed >= 1000)
			mAndroidDark = AndroidBridge::darkTheme();

		const bool darkIcons = mOverStrip ? !mAndroidDark : light;
		const int key = mode | (darkIcons ? 4 : 0);
		if (key != sAppliedKey && AndroidBridge::statusBar(mode == 2, darkIcons) >= 0) // (not ready yet: it is asked again)
			sAppliedKey = key;
#endif
		if (mode != mMode)
		{
			mMode = mode;
			mLayoutKey = -1;
		}
	}

	mPads->update(deltaTime);
	mBatteryIcon->update(deltaTime);
	mBatteryIcon->setColorShift(batteryColor(light));
	mBatteryText->update(deltaTime);
	mNetwork->update(deltaTime);

	if (mElapsed >= 1000)
	{
		mElapsed = 0;
		time_t now = time(nullptr);
		struct tm local = *localtime(&now);
		char buffer[32];
		const bool twelve = Settings::getInstance()->getBool("ClockMode12");
		const bool seconds = Settings::getInstance()->getBool("ClockSeconds");
		strftime(buffer, sizeof(buffer), twelve ? (seconds ? "%I:%M:%S" : "%I:%M") : (seconds ? "%H:%M:%S" : "%H:%M"), &local);
		mClock->setText(buffer);
		if (twelve)
		{
			strftime(buffer, sizeof(buffer), "%p", &local);
			mMeridiem->setText(buffer);
		}
	}

	// the places only change with what is shown (and the font of the clock): measuring the texts is not for every frame
	const int key = (mBatteryIcon->isVisible() ? 1 : 0) | (mBatteryText->isVisible() ? 2 : 0) | (mNetwork->isVisible() ? 4 : 0) |
		(Settings::getInstance()->getBool("ClockMode12") ? 8 : 0) | (Settings::getInstance()->getBool("DrawClock") ? 16 : 0) |
		(Settings::getInstance()->getBool("ClockSeconds") ? 32 : 0);
	const std::string values = mClock->getValue() + "|" + mMeridiem->getValue() + "|" + mBatteryText->getValue();
	if (key != mLayoutKey || values != mLayoutValues)
	{
		mLayoutKey = key;
		mLayoutValues = values;
		layout();
	}
}

// Laid out as the status line of the overlay's menu, with its sizes (see sizes()): from the right edge, the battery's
// percentage and its icon, the network and the time (so the time is the leftmost); one that is missing takes no room.
// The controllers from the left edge
void StatusBar::layout()
{
	const float W = (float)Renderer::getScreenWidth();
	const float margin = mMargin;
	const float top = mTop;
	const float gap = mIconSize * 0.6f;
	const float boxTop = mCenterY - mRow / 2.0f; // (ES centers the capitals in the box of a text)

	auto textWidth = [](TextComponent* text, const char* fallback)
	{
		const std::string& value = text->getValue();
		return std::ceil(text->getFont()->sizeText(value.empty() ? fallback : value).x()) + 1.0f;
	};

	float x = W - margin;
	bool first = true;
	auto next = [&](float width)
	{
		if (!first)
			x -= gap;
		first = false;
		x -= width;
	};

	if (mBatteryIcon->isVisible())
	{
		if (mBatteryText->isVisible())
		{
			const float textW = textWidth(mBatteryText.get(), "100%");
			next(textW);
			mBatteryText->setVerticalAlignment(ALIGN_CENTER);
			mBatteryText->setHorizontalAlignment(ALIGN_RIGHT);
			mBatteryText->setPosition(x, boxTop);
			mBatteryText->setSize(textW, mRow);
		}

		const float side = std::round(mIconSize * BATTERY_SCALE);
		next(side);
		mBatteryIcon->setPosition(std::round(x), std::round(mCenterY - side / 2.0f)); // (in whole pixels: it is made at its size)
	}

	if (mNetwork->isVisible())
	{
		next(mIconSize);
		mNetwork->setOrigin(0, 0.5f);
		mNetwork->setPosition(std::round(x), std::round(mCenterY));
	}

	// the clock: wide enough for the widest time (when it is shown); the AM/PM smaller, after it, on its baseline
	if (Settings::getInstance()->getBool("DrawClock"))
	{
		if (Settings::getInstance()->getBool("ClockMode12"))
		{
			const float meridiemW = textWidth(mMeridiem.get(), "PM");
			next(meridiemW);
			const float smallSize = mMeridiem->getFont()->getSize() > 0 ? (float)mMeridiem->getFont()->getSize() : mFontSize * MERIDIEM_SCALE;
			const float smallRow = smallSize * LINE_SPACING;
			// the same baseline as the digits: the middle of its capitals is lower by the difference of their halves
			const float middle = mCenterY + HALF_DIGIT * (mFontSize - smallSize);
			mMeridiem->setVerticalAlignment(ALIGN_CENTER);
			mMeridiem->setHorizontalAlignment(ALIGN_RIGHT);
			mMeridiem->setPosition(x, middle - smallRow / 2.0f);
			mMeridiem->setSize(meridiemW, smallRow);

		}

		const float clockWidth = textWidth(mClock.get(), Settings::getInstance()->getBool("ClockSeconds") ? "00:00:00" : "00:00");
		next(clockWidth);
		mClock->setVerticalAlignment(ALIGN_CENTER);
		mClock->setHorizontalAlignment(ALIGN_RIGHT);
		mClock->setPosition(x, boxTop);
		mClock->setSize(clockWidth, mRow);
	}

	if (mMode == 2)
	{
		// under the transparent bar of Android: small, on the right, from the right edge in the natural order (the last player is
		// the one farthest to the right), a little below its icons
		const float height = mHeight * 0.72f;
		const float width = W * 0.4f;
		mPads->setSize(width, height);
		mPads->setSpacing(height * 0.3f);
		mPads->setHorizontalAlignment(ALIGN_RIGHT);
		mPads->setPosition(W - margin - width, Renderer::getTopInset() + height * 0.3f);
	}
	else
	{
		mPads->setSize(W * 0.4f, mHeight);
		mPads->setSpacing(mHeight * 0.3f);
		mPads->setHorizontalAlignment(ALIGN_LEFT);
		mPads->setPosition(margin, top);
	}
}

void StatusBar::renderStrip(const Transform4x4f& parentTrans)
{
	Renderer::setMatrix(parentTrans);
	Renderer::drawRect(0.0f, 0.0f, (float)Renderer::getScreenWidth(), (float)Renderer::getTopInset(), mAndroidDark ? 0x000000FF : 0xF0F0F0FF);
}

void StatusBar::render(const Transform4x4f& parentTrans)
{
	render(parentTrans, true);
}

void StatusBar::render(const Transform4x4f& parentTrans, bool indicators)
{
	// nothing at the top
	if (mMode == 1)
		return;

	Transform4x4f trans = parentTrans * getTransform();
	Renderer::setMatrix(trans);

	mPads->render(trans);

	// (with the bar of Android it is the one that shows the clock, the network and the battery)
	if (!indicators || mMode == 2)
		return;

	if (mBatteryIcon->isVisible()) mBatteryIcon->render(trans);
	if (mBatteryText->isVisible()) mBatteryText->render(trans);
	if (mNetwork->isVisible()) mNetwork->render(trans);
	if (Settings::getInstance()->getBool("DrawClock") && !mClock->getValue().empty())
	{
		mClock->render(trans);
		if (Settings::getInstance()->getBool("ClockMode12"))
			mMeridiem->render(trans);
	}
}
