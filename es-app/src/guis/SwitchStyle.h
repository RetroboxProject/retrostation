#pragma once
#ifndef ES_APP_GUIS_SWITCH_STYLE_H
#define ES_APP_GUIS_SWITCH_STYLE_H

#include "components/ComponentList.h"
#include "components/TextComponent.h"
#include "math/Transform4x4f.h"
#include <memory>
#include <string>

class Window;

// What the pages of the menus like the Switch's have in common: a panel of the menu color of the theme, a title over a separator
// and the list of the page under it, as large as the screen allows (the help of the buttons is the one of EmulationStation).
// Each menu is a page over the whole screen.
class SwitchStyle
{
public:
	explicit SwitchStyle(Window* window);

	// The menus are drawn like this (setting SwitchMenus)
	static bool enabled();

	// The page: the panel, the title and the list under it
	void renderPage(const Transform4x4f& trans, const std::string& title, const std::shared_ptr<ComponentList>& list);

	float margin, headerH, top, bottom, line;

private:
	Window* mWindow;
	std::string mTitleText;
	std::shared_ptr<TextComponent> mTitle;
};

#endif
