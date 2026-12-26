#include "views/PageView.h"

#include "InputConfig.h"
#include "Window.h"
#include "renderers/Renderer.h"
#include "views/ViewController.h"

#include <algorithm>
#include <cmath>

PageView::PageView(Window* window, const std::string& title)
	: GuiComponent(window), mPageHeader(new PageHeader(window, title, [this] { close(); })), mOKButton("OK")
{
	addChild(mPageHeader.get());
	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());
}

void PageView::close()
{
	mHeld.release();
	ViewController::get()->goToTab(TAB_HOME);
}

bool PageView::inFront() const
{
	return mWindow->peekGui() == ViewController::get();
}

void PageView::onShow()
{
	GuiComponent::onShow();
	mHeld.release(); // (a direction that was held when it went away has no release to end it)
}

void PageView::scrollTo(float position, bool atOnce)
{
	const float end = maxScroll();
	mTarget = std::max(0.0f, std::min(position, end));
	mScroll = atOnce ? mTarget : std::max(0.0f, std::min(mScroll, end));
}

void PageView::scrollToShow(float top, float bottom, float room)
{
	scrollTo(top < mTarget ? top : std::max(mTarget, bottom - room));
}

bool PageView::input(InputConfig* config, Input input)
{
	if (mOKButton.isShortPressed(config, input))
	{
		open();
		return true;
	}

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

	if (input.value == 0)
		return GuiComponent::input(config, input);

	mHeld.release();

	if (config->isMappedTo(BUTTON_BACK, input))
	{
		back();
		return true;
	}

	return GuiComponent::input(config, input);
}

void PageView::update(int deltaTime)
{
	GuiComponent::update(deltaTime);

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
}

void PageView::tap(int x, int y)
{
	const int index = itemAt(x, y);
	if (index < 0)
		return;

	select(index);
	open();
}

bool PageView::onMouseClick(int button, bool pressed, int x, int y)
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

void PageView::onMouseMove(int x, int y)
{
	float position = mScroll;
	if (mPointer.drag(x, y, false, position))
		scrollTo(position, true); // (it goes with the finger)
}

bool PageView::onMouseWheel(int delta)
{
	scrollTo(mTarget - delta * wheelStep());
	return true;
}
