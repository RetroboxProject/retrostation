#pragma once
#ifndef ES_APP_COMPONENTS_PAGE_HEADER_H
#define ES_APP_COMPONENTS_PAGE_HEADER_H

#include "GuiComponent.h"
#include "components/TextComponent.h"

#include <functional>
#include <memory>
#include <string>

class RoundButton;

// The background of a page (see PageView), with its title and the button to go back in their places (see UiMetrics)
class PageHeader : public GuiComponent
{
public:
	PageHeader(Window* window, const std::string& title, const std::function<void()>& back = nullptr);
	~PageHeader();

	void setTitle(const std::string& title);

	// What the arrow before the title does (nullptr: there is nowhere to go back to, and no arrow)
	void setBack(const std::function<void()>& back);

	// The band of the title can be taller, with more of the page under it
	void setBand(float height) { mBand = height; }

	// What the page is about, smaller and after the title
	void setDetail(const std::string& detail);

	// A button at the right end of the row of the title, for the mouse and the touch: what the screen does with a button of the
	// controller (a search)
	void setAction(const std::string& icon, const std::function<void()>& action);

	// Only its bands are drawn, and what is behind them is seen a little (the screen has a background of its own)
	void setOverPicture(bool over) { mOverPicture = over; }

	// Where what goes in the row of the title can begin
	float right() const;

	void render(const Transform4x4f& parentTrans) override;

	// The lines between its bands and the page, once what is in the page is drawn: they are the same whatever is next to them
	void renderEdges(const Transform4x4f& parentTrans);

private:
	void layoutTitle();
	std::unique_ptr<RoundButton> makeButton(const std::string& icon, const std::function<void()>& action, float x);
	float end() const; // where the row of the title ends

	TextComponent mTitle;
	TextComponent mDetail;
	std::unique_ptr<RoundButton> mBack;
	std::unique_ptr<RoundButton> mAction;
	float mBand;
	bool mOverPicture = false;
};

#endif // ES_APP_COMPONENTS_PAGE_HEADER_H
