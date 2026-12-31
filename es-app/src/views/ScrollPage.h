#pragma once
#ifndef ES_APP_VIEWS_SCROLL_PAGE_H
#define ES_APP_VIEWS_SCROLL_PAGE_H

#include "MultiStateInput.h"
#include "components/ScrollbarComponent.h"
#include "views/HeldDirection.h"
#include "views/MainTabs.h"
#include "views/PageView.h"
#include "views/PointerScroll.h"

#include <string>

// A section whose content scrolls (the apps, the statistics, the captures), with the pad (a direction that is held repeats), the
// wheel and the finger, and the same bar as the menus. Each one says what a step of the pad does, how far its content goes, what is
// under a point and what is done with it.
class ScrollPage : public PageView, public OptionsView
{
public:
	void onShow() override;
	void onHide() override;
	bool input(InputConfig* config, Input input) override;
	bool onMouseClick(int button, bool pressed, int x, int y) override;
	void onMouseMove(int x, int y) override;
	bool onMouseWheel(int delta) override;
	bool flings() const override { return mPointer.dragging && !mPointer.atEnd; }

protected:
	ScrollPage(Window* window, const std::string& title);

	void renderBackdrop(const Transform4x4f& trans) override;
	void updatePage(int deltaTime) override;

	virtual void move(int dx, int dy) = 0;
	virtual float wheelStep() const = 0;

	// Where it scrolls, and how tall what it has there is
	virtual float scrollTop() const = 0;
	virtual float scrollRoom() const = 0;
	virtual float contentHeight() const = 0;

	virtual int itemAt(int x, int y) const { return -1; } // -1: none
	virtual void select(int index) { }
	virtual void open() { }     // the selected one: A, or a tap on it
	virtual void openMenu() { } // the same, held
	virtual void tap(int x, int y);

	// The content goes there, inside its limits: little by little, or at once
	void scrollTo(float position, bool atOnce = false);
	void scrollToShow(float top, float bottom); // ...so that what is between these two is seen

	HeldDirection mHeld;
	float mScroll = 0.0f; // the one that is drawn, on its way to mTarget
	float mTarget = 0.0f;

private:
	float maxScroll() const;

	ScrollbarComponent mScrollbar;
	MultiStateInput mOKButton;
	PointerScroll mPointer; // a press that travels scrolls, one that does not is a tap
};

#endif // ES_APP_VIEWS_SCROLL_PAGE_H
