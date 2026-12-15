#pragma once
#ifndef ES_APP_GUIS_GUI_SIDE_MENU_H
#define ES_APP_GUIS_GUI_SIDE_MENU_H

#include <functional>
#include <string>

#include "GuiComponent.h"
#include "components/MenuComponent.h"

// A short menu that comes in from the right edge, as the options of a game do: a title and some entries.
// Choosing an entry closes the menu and then runs what it does; back closes it.
class GuiSideMenu : public GuiComponent
{
public:
	GuiSideMenu(Window* window, const std::string& title);

	void addEntry(const std::string& label, const std::function<void()>& action);

	// lays it out and puts it on the screen (after the entries are in)
	void open();

	bool input(InputConfig* config, Input input) override;
	std::vector<HelpPrompt> getHelpPrompts() override;
	bool hitTest(int x, int y, Transform4x4f& parentTransform, std::vector<GuiComponent*>* pResult = nullptr) override;
	bool onMouseClick(int button, bool pressed, int x, int y) override;

private:
	MenuComponent mMenu;
};

#endif // ES_APP_GUIS_GUI_SIDE_MENU_H
