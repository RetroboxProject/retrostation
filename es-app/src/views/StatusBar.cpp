#include "views/StatusBar.h"
#include "views/MainTabs.h"

#include "Settings.h"
#include "ThemeData.h"
#include "Window.h"
#include "renderers/Renderer.h"
#include "resources/Font.h"
#include <ctime>

#include <algorithm>

namespace
{
	// the same whatever the theme: light text on dark menus and dark on light ones
	unsigned int statusColor(bool light) { return light ? 0x2E2E2EFF : 0xF0F0F0FF; }
	unsigned int activityColor(bool light) { return light ? 0x2563D8FF : 0x8DB4FFFF; }
	unsigned int hotkeyColor(bool light) { return light ? 0xC83C3CFF : 0xFF9B9BFF; }
}

StatusBar::StatusBar(Window* window)
	: GuiComponent(window), mElapsed(1000), mHeight(0), mLight(false)
{
	mPads = std::unique_ptr<ControllerActivityComponent>(new ControllerActivityComponent(window));
	mBatteryIcon = std::unique_ptr<BatteryIconComponent>(new BatteryIconComponent(window));
	mBatteryText = std::unique_ptr<BatteryTextComponent>(new BatteryTextComponent(window));
	mNetwork = std::unique_ptr<NetworkIconComponent>(new NetworkIconComponent(window));
	mClock = std::unique_ptr<TextComponent>(new TextComponent(window));
	mNetwork->setIcons(":/network.svg", ":/network.svg");

	mHeight = std::max(22.0f, Renderer::getScreenHeight() * 0.036f);

	mPads->setTextures(":/status/gamepad.svg", ":/status/gun.svg", ":/status/wheel.svg");
	mPads->setSpacing(mHeight * 0.3f);
	mPads->setSize(Renderer::getScreenWidth() * 0.4f, mHeight);

	// everything is as tall as the controllers: the glyphs, the texts and the icons
	mBatteryIcon->setMaxSize(mHeight * 1.7f, mHeight);
	mNetwork->setMaxSize(mHeight, mHeight);

	setSize((float)Renderer::getScreenWidth(), mHeight);
}

bool StatusBar::input(InputConfig* config, Input input)
{
	return mPads->input(config, input);
}

void StatusBar::update(int deltaTime)
{
	GuiComponent::update(deltaTime);

	// (the colors follow the scheme of the menus, which can change with the theme)
	const bool light = lightScheme();
	if (!mStyled || light != mLight)
	{
		mStyled = true;
		mLight = light;
		const unsigned int color = statusColor(light);
		// the font of the clock and the battery is always the same, as in the overlay and the greeter
#ifdef __ANDROID__
		auto font = Font::get((int)(mHeight * 0.8f), FONT_PATH_REGULAR); // (the Nunito that travels with the app)
#else
		auto font = Font::get((int)(mHeight * 0.8f), ":/NunitoSans-Regular.ttf");
#endif
		mBatteryText->setFont(font);
		mBatteryText->setColor(color);
		mClock->setFont(font);
		mClock->setColor(color);
		mBatteryIcon->setColorShift(color);
		mNetwork->setColorShift(color);
		mPads->setColorShift(color);
		mPads->setActivityColor(activityColor(light));
		mPads->setHotkeyColor(hotkeyColor(light));
		mElapsed = 1000;
		mLayoutKey = -1;
	}

	mPads->update(deltaTime);
	mBatteryIcon->update(deltaTime);
	mBatteryText->update(deltaTime);
	mNetwork->update(deltaTime);

	mElapsed += deltaTime;
	if (mElapsed >= 1000)
	{
		mElapsed = 0;
		time_t now = time(nullptr);
		struct tm local = *localtime(&now);
		char buffer[32];
		strftime(buffer, sizeof(buffer), Settings::getInstance()->getBool("ClockMode12") ? "%I:%M %p" : "%H:%M", &local);
		mClock->setText(buffer);
	}

	// the places only change with what is shown (and the font of the clock): measuring the texts is not for every frame
	const int key = (mBatteryIcon->isVisible() ? 1 : 0) | (mBatteryText->isVisible() ? 2 : 0) | (mNetwork->isVisible() ? 4 : 0) |
		(Settings::getInstance()->getBool("ClockMode12") ? 8 : 0);
	if (key != mLayoutKey)
	{
		mLayoutKey = key;
		layout();
	}
}

// Laid out as the status line of the overlay's menu: from the right edge, the battery's percentage and its icon, the
// network and the time (so the time is the leftmost); one that is missing takes no room. The controllers from the
// left edge
void StatusBar::layout()
{
	const float W = (float)Renderer::getScreenWidth();
	const float margin = W * 0.012f;
	const float top = Renderer::getScreenHeight() * 0.012f;
	const float gap = mHeight * 0.6f;

	auto textWidth = [](TextComponent* text, const char* widest)
	{
		return text->getFont()->sizeText(widest).x();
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
			mBatteryText->setPosition(x, top);
			mBatteryText->setSize(textW, mHeight);
			x -= mHeight * 0.25f;
			first = true; // the icon is close to its percentage
		}

		const float iconWidth = mHeight * 1.7f;
		next(iconWidth);
		mBatteryIcon->setOrigin(0, 0.5f);
		mBatteryIcon->setPosition(x, top + mHeight / 2);
	}

	if (mNetwork->isVisible())
	{
		next(mHeight);
		mNetwork->setOrigin(0, 0.5f);
		mNetwork->setPosition(x, top + mHeight / 2);
	}

	// the clock: wide enough for the widest time
	const float clockWidth = textWidth(mClock.get(), Settings::getInstance()->getBool("ClockMode12") ? "00:00 PM" : "00:00");
	next(clockWidth);
	mClock->setVerticalAlignment(ALIGN_CENTER);
	mClock->setHorizontalAlignment(ALIGN_RIGHT);
	mClock->setPosition(x, top);
	mClock->setSize(clockWidth, mHeight);

	mPads->setPosition(margin, top);
}

void StatusBar::render(const Transform4x4f& parentTrans)
{
	render(parentTrans, true);
}

void StatusBar::render(const Transform4x4f& parentTrans, bool indicators)
{
	Transform4x4f trans = parentTrans * getTransform();
	Renderer::setMatrix(trans);

	mPads->render(trans);

	if (!indicators)
		return;

	if (mBatteryIcon->isVisible()) mBatteryIcon->render(trans);
	if (mBatteryText->isVisible()) mBatteryText->render(trans);
	if (mNetwork->isVisible()) mNetwork->render(trans);
	if (!mClock->getValue().empty()) mClock->render(trans);
}
