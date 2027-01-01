#include "views/PageView.h"

#include "InputConfig.h"
#include "Sound.h"
#include "Window.h"
#include "renderers/Renderer.h"
#include "views/ViewController.h"

#include <algorithm>
#include <cmath>

static const int SLIDE_TIME = 220; // ms that a page takes to come in
static const int SLIDE_STEP = 33;  // ms of it that a frame counts at most: a slow one does not skip it

// The page deleted in this frame without sliding out: one made now with its title is the same one, rebuilt
static std::string sRebuilt;

PageView::PageView(Window* window, const std::string& title, Kind kind) : GuiComponent(window), mKind(kind), mTitle(title)
{
	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());
	if (kind == Kind::WINDOW)
		return;

	mPageHeader.reset(new PageHeader(window, title, [this]
	{
		if (mKind == Kind::PAGE) // (between the sections, ViewController does it)
			Sound::navigation(Sound::Nav::Back);
		back();
	}));
	addChild(mPageHeader.get());

	// (the first screens have nothing under them, and a rebuilt one was already there)
	if (kind == Kind::PAGE && ViewController::hasInstance() && sectionTransitionStyle() != "instant" && title != sRebuilt)
		mSlide = 1.0f;
}

PageView::~PageView()
{
	if (mKind != Kind::PAGE || mLeaving)
		return;

	sRebuilt = mTitle;
	mWindow->postToUiThread([] { sRebuilt.clear(); }); // (on the next frame)
}

bool PageView::inFront() const
{
	return mWindow->peekGui() == (mKind == Kind::SECTION ? ViewController::get() : (const GuiComponent*)this);
}

void PageView::leave()
{
	if (mKind == Kind::SECTION)
		ViewController::get()->goToTab(TAB_HOME);
	else if (mKind == Kind::WINDOW)
		delete this;
	else if (!mLeaving)
	{
		mLeaving = true;
		mSlideTime = 0;
	}
}

bool PageView::input(InputConfig* config, Input input)
{
	if (mLeaving)
		return true;

	if (config->isMappedTo(BUTTON_BACK, input) && input.value != 0)
	{
		back();
		return true;
	}

	return GuiComponent::input(config, input);
}

void PageView::update(int deltaTime)
{
	mSlideTime += std::min(deltaTime, SLIDE_STEP);
	if (mLeaving)
	{
		// (gone as soon as it is out: drawn once more it would be back in its place)
		if (mSlideTime >= SLIDE_TIME || sectionTransitionStyle() == "instant")
		{
			delete this;
			return;
		}
		mSlide = 1.0f - std::pow(1.0f - (float)mSlideTime / SLIDE_TIME, 3.0f);
		return;
	}

	if (mSlide > 0.0f)
		mSlide = std::pow(std::max(0.0f, 1.0f - (float)mSlideTime / SLIDE_TIME), 3.0f);

	GuiComponent::update(deltaTime);
	updatePage(deltaTime);
}

// (a page that something is put over does not wait half way for it to go)
void PageView::topWindow(bool isTop)
{
	if (!isTop && !mLeaving)
		mSlide = 0.0f;

	GuiComponent::topWindow(isTop);
}

bool PageView::hitTest(int x, int y, Transform4x4f& parentTransform, std::vector<GuiComponent*>* pResult)
{
	return mLeaving || GuiComponent::hitTest(x, y, parentTransform, pResult);
}

void PageView::render(const Transform4x4f& parentTrans)
{
	Transform4x4f trans = parentTrans;
	if (mSlide > 0.0f)
		trans.translate(Vector3f(std::round(mSlide * mSize.x()), 0, 0));

	renderBackdrop(trans * getTransform());
	GuiComponent::render(trans);

	trans = trans * getTransform();
	Renderer::setMatrix(trans);
	renderPage(trans);

	if (mPageHeader != nullptr)
		mPageHeader->renderEdges(trans);
}
