#include "components/RoundButton.h"

#include "ThemeData.h"
#include "Window.h"
#include "views/MainTabs.h"

RoundButton::RoundButton(Window* window, const std::string& icon, const std::function<void()>& action)
	: GuiComponent(window), mIcon(window), mAction(action)
{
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

	// (over light menus it is lighter than what is around it, and not darker as their other buttons)
	const auto theme = ThemeData::getMenuTheme();
	const unsigned int fill = theme->isLight() ? lighter(theme->getPageColor() | 0xFF, 0.5f + 0.5f * mLight) : buttonFill(mLight);

	const Transform4x4f trans = parentTrans * getTransform();
	drawButton(mWindow, trans, Renderer::Rect(0, 0, (int)mSize.x(), (int)mSize.y()), fill, pressed(), true);

	mIcon.setColorShift(theme->Title.color); // (it is by the title)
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
