#include "views/ScrollPage.h"

#include "InputConfig.h"
#include "ThemeData.h"
#include "Window.h"
#include "renderers/Renderer.h"
#include "views/Palette.h"

#include <algorithm>
#include <cmath>

ScrollPage::ScrollPage(Window* window, const std::string& title) : PageView(window, title, Kind::SECTION), mScrollbar(window), mOKButton("OK")
{
	addChild(&mScrollbar);
	mPageHeader->setOverPicture(true);
}

// As behind a menu in a window: the theme's fade, over the color that contrasts with its text
void ScrollPage::renderBackdrop(const Transform4x4f& trans)
{
	Renderer::setMatrix(trans);
	Renderer::drawRect(0.0f, 0.0f, mSize.x(), mSize.y(), Palette::BACKGROUND.of(lightScheme()));

	// (the default fade would only turn a light color gray)
	if (!lightScheme() || ThemeData::getMenuTheme()->Background.fadePath != MenuBackground::DEFAULT_FADE)
		mWindow->renderMenuFade(trans);
}

void ScrollPage::onShow()
{
	GuiComponent::onShow();
	mHeld.release(); // (a direction that was held when it went away has no release to end it)
}

float ScrollPage::maxScroll() const
{
	return std::max(0.0f, contentHeight() - scrollRoom());
}

void ScrollPage::scrollTo(float position, bool atOnce)
{
	const float end = maxScroll();
	mTarget = std::max(0.0f, std::min(position, end));
	mScroll = atOnce ? mTarget : std::max(0.0f, std::min(mScroll, end));
}

void ScrollPage::scrollToShow(float top, float bottom)
{
	scrollTo(top < mTarget ? top : std::max(mTarget, bottom - scrollRoom()));
}

bool ScrollPage::input(InputConfig* config, Input input)
{
	if (mOKButton.isShortPressed(config, input))
	{
		open();
		return true;
	}

	if (config->isMappedTo(BUTTON_OK, input)) // (what is in the page would take the press before it is known how long it is)
		return true;

	const int dx = config->isMappedLike("right", input) ? 1 : config->isMappedLike("left", input) ? -1 : 0;
	const int dy = config->isMappedLike("down", input) ? 1 : config->isMappedLike("up", input) ? -1 : 0;
	if (dx != 0 || dy != 0)
	{
		if (input.value != 0)
		{
			mHeld.press(dx, dy);
			move(dx, dy);
		}
		else
			mHeld.release(); // (the release of a hat or an axis matches all of its directions)

		return true;
	}

	if (input.value != 0)
		mHeld.release();

	return PageView::input(config, input);
}

void ScrollPage::updatePage(int deltaTime)
{
	if (mOKButton.isLongPressed(deltaTime) && inFront())
		openMenu();

	if (mPointer.longPress(deltaTime))
	{
		const int index = itemAt(mPointer.pressX, mPointer.pressY);
		if (index >= 0)
		{
			mPointer.cancel();
			mWindow->releaseMouseCapture();
			select(index);
			openMenu();
		}
	}

	mHeld.update(deltaTime, inFront(), [this](int dx, int dy) { move(dx, dy); });

	// (the same at any frame rate)
	if (std::fabs(mTarget - mScroll) < 0.5f)
		mScroll = mTarget;
	else
		mScroll += (mTarget - mScroll) * (1.0f - std::exp(-(float)deltaTime / 70.0f));

	mScrollbar.setContainerBounds(Vector3f(0, scrollTop(), 0), Vector2f(mSize.x(), scrollRoom()));
	mScrollbar.setRange(contentHeight(), scrollRoom());
	mScrollbar.setScrollPosition(mScroll);
}

void ScrollPage::tap(int x, int y)
{
	const int index = itemAt(x, y);
	if (index < 0)
		return;

	select(index);
	open();
}

bool ScrollPage::onMouseClick(int button, bool pressed, int x, int y)
{
	if (button != 1)
		return false;

	if (pressed)
	{
		mPointer.press(x, y);
		mWindow->setMouseCapture(this);
		return true;
	}

	if (!mPointer.pressed)
		return false;

	mWindow->releaseMouseCapture();
	if (mPointer.release())
		tap(x, y);

	return true;
}

void ScrollPage::onMouseMove(int x, int y)
{
	float position = mScroll;
	if (mPointer.drag(x, y, false, position, maxScroll()))
		scrollTo(position, true); // (it goes with the finger)
}

bool ScrollPage::onMouseWheel(int delta)
{
	scrollTo(mTarget - delta * wheelStep());
	return true;
}

void ScrollPage::onHide()
{
	PageView::onHide();
	mHeld.release();
	mPointer.cancel();
	if (mWindow->hasMouseCapture(this))
		mWindow->releaseMouseCapture();
}
