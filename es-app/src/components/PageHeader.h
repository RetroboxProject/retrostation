#pragma once
#ifndef ES_APP_COMPONENTS_PAGE_HEADER_H
#define ES_APP_COMPONENTS_PAGE_HEADER_H

#include "GuiComponent.h"
#include "components/TextComponent.h"

#include <functional>
#include <memory>
#include <string>

class RoundButton;

// What every screen has that is a page and not a menu (the apps, the statistics, the captures, a task): the background of the
// pages of the menus, with their title and their button to go back in the same places (see UiMetrics and MenuComponent)
class PageHeader : public GuiComponent
{
public:
	PageHeader(Window* window, const std::string& title, const std::function<void()>& back = nullptr);
	~PageHeader();

	// What the page is about, smaller and after the title
	void setDetail(const std::string& detail);

	// A button at the right end of the row of the title, for the mouse and the touch: what the screen does with a button of the
	// controller (a search)
	void setAction(const std::string& icon, const std::function<void()>& action);

	// Only its band is drawn, and what is behind it is seen a little (the screen has a picture)
	void setOverPicture(bool over) { mOverPicture = over; }

	// Where what goes in the row of the title can begin
	float right() const;

	void render(const Transform4x4f& parentTrans) override;

private:
	std::unique_ptr<RoundButton> makeButton(const std::string& icon, const std::function<void()>& action, float x);
	float end() const; // where the row of the title ends

	TextComponent mTitle;
	TextComponent mDetail;
	std::unique_ptr<RoundButton> mBack;
	std::unique_ptr<RoundButton> mAction;
	bool mOverPicture = false;
};

#endif // ES_APP_COMPONENTS_PAGE_HEADER_H
