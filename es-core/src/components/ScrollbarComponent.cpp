#include "components/ScrollbarComponent.h"
#include "ThemeData.h"
#include "Window.h"

#include <SDL_timer.h>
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

// (as it is drawn: what is behind a menu is not updated, and it would stay half way)
void ScrollbarComponent::animate()
{
	const unsigned int now = SDL_GetTicks();
	const int deltaTime = (int)(now - mDrawnAt);
	mDrawnAt = now;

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

bool ScrollbarComponent::touches(int x, int y) const
{
	// (generous across: it is touched with a finger)
	const float slack = Renderer::getScreenHeight() * 0.02f;
	const float across = mVertical ? slack : 0.0f, along = mVertical ? 0.0f : slack;
	const Vector3f place = getPosition();
	return isShown() && x >= place.x() - across && x < place.x() + mSize.x() + across && y >= place.y() - along && y < place.y() + mSize.y() + along;
}

void ScrollbarComponent::render(const Transform4x4f& parentTrans)
{
	animate();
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
	const auto draw = [&](float around, unsigned int rgba)
	{
		const float x = (mVertical ? side : start) - around, y = (mVertical ? start : side) - around;
		const float w = (mVertical ? thick : thumb) + 2.0f * around, h = (mVertical ? thumb : thick) + 2.0f * around;
		Renderer::drawRoundRect(x, y, w, h, (thick + 2.0f * around) * mCornerSize, (rgba & 0xFFFFFF00) | (unsigned char)((rgba & 0xFF) * opacity));
	};

	Renderer::setMatrix(trans);
	if (mShadow)
	{
		const float pixel = std::max(1.0f, Renderer::getScreenWidth() / 1280.0f);
		draw(2.0f * pixel, 0x00000020);
		draw(pixel, 0x00000030);
	}
	draw(0.0f, mColor);
}

void ScrollbarComponent::setAlignment(const std::string& alignment)
{
	const auto has = [&alignment](const char* word) { return alignment.find(word) != std::string::npos; };
	mReversed = has("left") || has("top") || has("reversed");
	mOuter = has("outer");
}

// The lists of a theme have the bar that it says, or none if it gives no color
void ScrollbarComponent::fromTheme(const std::shared_ptr<ThemeData>& theme, const std::string& view, const std::string& element, const std::string& containerType)
{
	mShadow = false;
	mColor = 0;

	const ThemeData::ThemeElement* elem = theme->getElement(view, element, containerType);
	if (!elem)
		return;

	if (elem->has("scrollbarColor"))
		mColor = elem->get<unsigned int>("scrollbarColor");

	if (elem->has("scrollbarSize"))
		mScrollSize = elem->get<float>("scrollbarSize");

	if (elem->has("scrollbarCorner"))
		mCornerSize = elem->get<float>("scrollbarCorner");

	if (elem->has("scrollbarAlignment"))
		setAlignment(elem->get<std::string>("scrollbarAlignment"));
}
