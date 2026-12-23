#include "components/RoundButton.h"

#include "ThemeData.h"
#include "Window.h"
#include "views/MainTabs.h"

RoundButton::RoundButton(Window* window, const std::string& icon, const std::function<void()>& action)
	: GuiComponent(window), mIcon(window), mAction(action)
{
	mIcon.setIsLinear(true);
	mIcon.setImage(icon);
	mIcon.setOrigin(0.5f, 0.5f);
}

RoundButton::~RoundButton()
{
	if (mWindow->hasMouseCapture(this))
		mWindow->releaseMouseCapture();
}

void RoundButton::onSizeChanged()
{
	GuiComponent::onSizeChanged();
	mIcon.setResize(mSize * 0.62f);
	mIcon.setPosition(mSize.x() / 2.0f, mSize.y() / 2.0f);
}

void RoundButton::update(int deltaTime)
{
	GuiComponent::update(deltaTime);
	mLight = buttonLight(mLight, pressed(), mIsMouseOver, deltaTime);
}

void RoundButton::render(const Transform4x4f& parentTrans)
{
	if (!isVisible())
		return;

	const Transform4x4f trans = parentTrans * getTransform();
	drawButton(mWindow, trans, Renderer::Rect(0, 0, (int)mSize.x(), (int)mSize.y()), buttonFill(mLight), pressed(), true);

	mIcon.setColorShift(ThemeData::getMenuTheme()->Title.color); // (it is by the title)
	mIcon.render(trans);
}

bool RoundButton::onMouseClick(int button, bool pressed, int, int)
{
	if (button != 1)
		return false;

	if (pressed)
	{
		mPressed = true;
		mWindow->setMouseCapture(this);
	}
	else if (mPressed)
	{
		mPressed = false;
		mWindow->releaseMouseCapture();

		if (mIsMouseOver)
			mAction(); // (last: it may take this away)
	}

	return true;
}
