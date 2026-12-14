#include "views/StatusCluster.h"

#include "Settings.h"
#include "ThemeData.h"
#include "Window.h"
#include "renderers/Renderer.h"
#include "resources/Font.h"
#include "utils/TimeUtil.h"
#include <ctime>

#include <algorithm>

StatusCluster::StatusCluster(Window* window)
	: GuiComponent(window), mClockVisible(true), mElapsed(1000), mHeight(0), mPillX(0), mPillW(0)
{
	mBatteryIcon = std::unique_ptr<BatteryIconComponent>(new BatteryIconComponent(window));
	mBatteryText = std::unique_ptr<BatteryTextComponent>(new BatteryTextComponent(window));
	mNetwork = std::unique_ptr<NetworkIconComponent>(new NetworkIconComponent(window));
	mClock = std::unique_ptr<TextComponent>(new TextComponent(window));
	mNetwork->setIcons(":/network.svg", ":/network.svg");

	auto theme = ThemeData::getMenuTheme();
	mHeight = std::max(24.0f, Renderer::getScreenHeight() * 0.045f);

	mBatteryText->setFont(theme->TextSmall.font);
	mBatteryText->setColor(theme->Text.color);
	mClock->setFont(theme->TextSmall.font);
	mClock->setColor(theme->Text.color);
	mBatteryIcon->setColorShift(theme->Text.color);
	mNetwork->setColorShift(theme->Text.color);
	mBatteryIcon->setMaxSize(mHeight * 1.4f, mHeight * 0.7f);
	mNetwork->setMaxSize(mHeight * 0.9f, mHeight * 0.7f);

	setSize((float)Renderer::getScreenWidth(), mHeight);
}

void StatusCluster::update(int deltaTime)
{
	GuiComponent::update(deltaTime);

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

	layout();
}

// From the right edge: the clock, the network, the percentage and the battery, those that show
void StatusCluster::layout()
{
	float W = (float)Renderer::getScreenWidth();
	float gap = mHeight * 0.4f;
	float pad = mHeight * 0.5f;
	float right = W - W * 0.03f - pad;
	float x = right;
	bool any = false;

	auto textWidth = [](TextComponent* text)
	{
		return text->getFont()->sizeText(text->getValue()).x();
	};

	auto place = [&](GuiComponent* item, float width)
	{
		x -= width;
		item->setPosition(x, 0);
		item->setSize(width, mHeight);
		x -= gap;
		any = true;
	};

	if (mClockVisible && !mClock->getValue().empty())
	{
		mClock->setVerticalAlignment(ALIGN_CENTER);
		place(mClock.get(), textWidth(mClock.get()));
	}

	if (mNetwork->isVisible())
	{
		float w = mNetwork->getSize().x() > 1 ? mNetwork->getSize().x() : mHeight * 0.9f;
		mNetwork->setOrigin(0, 0.5f);
		x -= w;
		mNetwork->setPosition(x, mHeight / 2);
		x -= gap;
		any = true;
	}

	if (mBatteryText->isVisible() && !mBatteryText->getValue().empty())
	{
		mBatteryText->setVerticalAlignment(ALIGN_CENTER);
		place(mBatteryText.get(), textWidth(mBatteryText.get()));
	}

	if (mBatteryIcon->isVisible())
	{
		float w = mBatteryIcon->getSize().x() > 1 ? mBatteryIcon->getSize().x() : mHeight * 1.4f;
		mBatteryIcon->setOrigin(0, 0.5f);
		x -= w;
		mBatteryIcon->setPosition(x, mHeight / 2);
		x -= gap;
		any = true;
	}

	mPillW = any ? (right - x - gap) + 2 * pad : 0;
	mPillX = right + pad - mPillW;
}

void StatusCluster::render(const Transform4x4f& parentTrans)
{
	Transform4x4f trans = parentTrans * getTransform();
	if (mPillW <= 0)
		return;

	auto theme = ThemeData::getMenuTheme();
	float y = Renderer::getScreenHeight() * 0.02f;

	Transform4x4f t = trans;
	t.translate(Vector3f(0, y, 0));
	Renderer::setMatrix(t);
	Renderer::drawRect(mPillX, 0, mPillW, mHeight, (theme->Background.color & 0xFFFFFF00) | 0xB0);

	if (mBatteryIcon->isVisible()) mBatteryIcon->render(t);
	if (mBatteryText->isVisible()) mBatteryText->render(t);
	if (mNetwork->isVisible()) mNetwork->render(t);
	if (mClockVisible) mClock->render(t);
}
