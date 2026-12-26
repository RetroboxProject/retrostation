#pragma once
#ifndef ES_APP_VIEWS_PAGE_VIEW_H
#define ES_APP_VIEWS_PAGE_VIEW_H

#include "GuiComponent.h"
#include "MultiStateInput.h"
#include "components/PageHeader.h"
#include "views/HeldDirection.h"
#include "views/MainTabs.h"
#include "views/PointerScroll.h"

#include <memory>
#include <string>

// A section that hangs from Home and is a page (the apps, the statistics, the captures): its title, with the button to go back, and
// under it what scrolls, with the pad (a direction that is held repeats), the wheel and the finger. Each one says what a step of
// the pad does, how far its content goes, what is under a point and what is done with it.
class PageView : public GuiComponent, public OptionsView
{
public:
	void onShow() override;
	bool input(InputConfig* config, Input input) override;
	void update(int deltaTime) override;
	bool onMouseClick(int button, bool pressed, int x, int y) override;
	void onMouseMove(int x, int y) override;
	bool onMouseWheel(int delta) override;
	bool flings() const override { return mPointer.dragging; }

protected:
	PageView(Window* window, const std::string& title);

	virtual void move(int dx, int dy) = 0;
	virtual float maxScroll() const = 0;
	virtual float wheelStep() const = 0;

	virtual int itemAt(int x, int y) const { return -1; } // -1: none
	virtual void select(int index) { }
	virtual void open() { }     // the selected one: A, or a tap on it
	virtual void openMenu() { } // the same, held
	virtual void tap(int x, int y);
	virtual void back() { close(); }

	void close(); // to Home
	bool inFront() const;

	// The content goes there, inside its limits: little by little, or at once
	void scrollTo(float position, bool atOnce = false);
	// ...so that what is between these two is seen, in a room of that height
	void scrollToShow(float top, float bottom, float room);

	std::unique_ptr<PageHeader> mPageHeader;
	HeldDirection mHeld;
	float mScroll = 0.0f; // the one that is drawn, on its way to mTarget
	float mTarget = 0.0f;

private:
	MultiStateInput mOKButton;
	PointerScroll mPointer; // a press that travels scrolls, one that does not is a tap
};

#endif // ES_APP_VIEWS_PAGE_VIEW_H
