#include "components/ScrollbarComponent.h"
#include "ThemeData.h"
#include "Window.h"

#include <algorithm>

namespace
{
	const int HOLD_TIME = 2000; // ms that it stays shown, or thick, after what made it so
	const float CHANGE_TIME = 150.0f; // ms to get there, and back
	const float TOUCH_THICKNESS = 1.6f;

	float approach(float value, bool on, int deltaTime)
	{
		const float step = deltaTime / CHANGE_TIME;
		return on ? std::min(1.0f, value + step) : std::max(0.0f, value - step);
	}
}

ScrollbarComponent::ScrollbarComponent(Window* window) : GuiComponent(window)
{
}

void ScrollbarComponent::setContainerBounds(Vector3f position, Vector2f size, bool vertical)
{
	mVertical = vertical;

	const float thickness = (float)(int)(Renderer::getScreenWidth() * mScrollSize);
	if (!mVertical)
	{
		setPosition(position.x(), position.y() + size.y() - thickness);
		setSize(size.x(), thickness);
		return;
	}

	const float outside = mOuter ? thickness + 2.0f : 0.0f;
	setPosition(mReversed ? position.x() - outside : position.x() + size.x() - thickness + outside, position.y());
	setSize(thickness, size.y());
}

void ScrollbarComponent::setScrollPosition(float position)
{
	if (mPosition == position)
		return;

	mPosition = position;
	mMovedTime = HOLD_TIME;
	if (mWindow->hasMouseCapture())
		mTouchedTime = HOLD_TIME;
}

void ScrollbarComponent::update(int deltaTime)
{
	GuiComponent::update(deltaTime);

	mMovedTime = std::max(0, mMovedTime - deltaTime);
	if (mTouchedTime > 0)
		mTouchedTime = mWindow->hasMouseCapture() ? HOLD_TIME : std::max(0, mTouchedTime - deltaTime);

	mThick = approach(mThick, mTouchedTime > 0, deltaTime);
	mShown = approach(mShown, mMovedTime > 0 || mTouchedTime > 0, deltaTime);
}

float ScrollbarComponent::thumbLength() const
{
	return std::min(length(), std::max(4.0f * thickness(), length() * mPage / mContent));
}

float ScrollbarComponent::scrollAt(float point) const
{
	const float thumb = thumbLength();
	const float part = (point - thumb / 2.0f) / std::max(1.0f, length() - thumb);
	return std::min(std::max(part, 0.0f), 1.0f) * (mContent - mPage);
}

void ScrollbarComponent::render(const Transform4x4f& parentTrans)
{
	if (!isEnabled() || !isShown())
		return;

	Transform4x4f trans = parentTrans * getTransform();
	if (!Renderer::isVisibleOnScreen(Renderer::getScreenRect(trans, mSize)))
		return;

	const float end = mContent - mPage;
	const float thumb = thumbLength();
	const float start = (length() - thumb) * std::min(std::max(mPosition, 0.0f), end) / end;

	// (it grows towards the content, or away from it when it is out of it)
	const float thick = thickness() * (1.0f + (TOUCH_THICKNESS - 1.0f) * mThick);
	const float side = mVertical && mReversed != mOuter ? 0.0f : thickness() - thick;

	const float opacity = getOpacity() / 255.0f * (mAutoHide ? mShown : 1.0f);
	const unsigned int color = (mColor & 0xFFFFFF00) | (unsigned char)((mColor & 0xFF) * opacity);

	Renderer::setMatrix(trans);
	if (mVertical)
		Renderer::drawRoundRect(side, start, thick, thumb, thick * mCornerSize, color);
	else
		Renderer::drawRoundRect(start, side, thumb, thick, thick * mCornerSize, color);
}

void ScrollbarComponent::setAlignment(const std::string& alignment)
{
	const auto has = [&alignment](const char* word) { return alignment.find(word) != std::string::npos; };
	mReversed = has("left") || has("top") || has("reversed");
	mOuter = has("outer");
}

// The bar of a list of the theme is as the one of the menus, but for what the theme says. It has none if it gives no color
void ScrollbarComponent::fromTheme(const std::shared_ptr<ThemeData>& theme, const std::string& view, const std::string& element, const std::string& containerType)
{
	const ThemeData::ThemeElement* elem = theme->getElement(view, element, containerType);
	if (!elem)
		return;

	loadFromMenuTheme();
	mColor = elem->has("scrollbarColor") ? elem->get<unsigned int>("scrollbarColor") : 0;

	if (elem->has("scrollbarSize"))
		mScrollSize = elem->get<float>("scrollbarSize");

	if (elem->has("scrollbarCorner"))
		mCornerSize = elem->get<float>("scrollbarCorner");

	if (elem->has("scrollbarAlignment"))
		setAlignment(elem->get<std::string>("scrollbarAlignment"));
}

void ScrollbarComponent::loadFromMenuTheme()
{
	const auto theme = ThemeData::getMenuTheme();
	if (theme->Background.scrollbarColor <= 1) // None or auto
		mColor = (theme->Text.color & 0xFFFFFF00) | 0x70;
	else
		mColor = theme->Background.scrollbarColor;

	mScrollSize = theme->Background.scrollbarSize;
	mCornerSize = theme->Background.scrollbarCorner;
	setAlignment(theme->Background.scrollbarAlignment);
}
