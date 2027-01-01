#pragma once
#ifndef ES_APP_VIEWS_PAGE_VIEW_H
#define ES_APP_VIEWS_PAGE_VIEW_H

#include "GuiComponent.h"
#include "components/PageHeader.h"

#include <memory>
#include <string>

// What every screen that is a page is made of (the sections that hang from Home, the settings, the welcome, the ones of the
// controllers, the achievements...): the background and the title, with the button to go back, and what they do. Over another one it
// slides in, and out again when it is left; meanwhile it takes nothing.
class PageView : public GuiComponent
{
public:
	~PageView() override;

	bool input(InputConfig* config, Input input) override;
	void update(int deltaTime) override;
	void render(const Transform4x4f& parentTrans) override;
	void topWindow(bool isTop) override;
	bool hitTest(int x, int y, Transform4x4f& parentTransform, std::vector<GuiComponent*>* pResult = nullptr) override;
	bool isPage() const override { return mKind != Kind::WINDOW; }
	bool coversScreen() const override { return mKind == Kind::PAGE && mSlide == 0.0f; }

protected:
	enum class Kind
	{
		SECTION, // one of the views of the main screen (see ViewController)
		PAGE,    // over what opened it
		WINDOW   // a menu that does not take the whole screen: it has nothing of a page
	};

	PageView(Window* window, const std::string& title, Kind kind = Kind::PAGE);

	// B, and the arrow by the title
	virtual void back() { leave(); }

	// What is under the page and its header (a header that is over it lets it be seen)
	virtual void renderBackdrop(const Transform4x4f& trans) { }

	// What the page has, over its background, and what it does with time (not when it is leaving)
	virtual void renderPage(const Transform4x4f& trans) { }
	virtual void updatePage(int deltaTime) { }

	// Goes away: a section to Home, and the others to what opened them
	void leave();
	bool isLeaving() const { return mLeaving; }
	bool isMoving() const { return mSlide != 0.0f; }
	bool inFront() const;

	std::unique_ptr<PageHeader> mPageHeader; // (null in a window)

private:
	const Kind mKind;
	const std::string mTitle;
	bool mLeaving = false;
	int mSlideTime = 0;
	float mSlide = 0.0f; // how much of it is out of the screen
};

#endif // ES_APP_VIEWS_PAGE_VIEW_H
