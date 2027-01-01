#pragma once
#ifndef ES_APP_GUIS_GUI_SIDE_MENU_H
#define ES_APP_GUIS_GUI_SIDE_MENU_H

#include <functional>
#include <string>

#include "GuiComponent.h"
#include "components/MenuComponent.h"

// A menu that comes in from the right edge (or fills the screen with full screen menus): a title and its
// entries. Choosing an entry through addEntry() closes the menu and then runs what it does; back or
// select close it. The options of a game are built on it.
class GuiSideMenu : public GuiComponent
{
public:
	GuiSideMenu(Window* window, const std::string& title);
	~GuiSideMenu();

	// It is where the indicators of the system are: they are not drawn while there is one, even under a question
	static bool isOpen() { return sOpen > 0; }

	void addEntry(const std::string& label, const std::function<void()>& action, const std::string& iconName);

	// lays it out and puts it on the screen (after the entries are in)
	void open();
	void close();

	// (it follows the entrance of the menu, and with it the notifications that make way)
	float getRightPanelWidth() const override;

	bool input(InputConfig* config, Input input) override;
	std::vector<HelpPrompt> getHelpPrompts() override;
	bool hitTest(int x, int y, Transform4x4f& parentTransform, std::vector<GuiComponent*>* pResult = nullptr) override;
	bool onMouseClick(int button, bool pressed, int x, int y) override;

protected:
	// sizes the menu and starts its entrance; for the ones that are put on the screen by someone else
	void layout();

	MenuComponent mMenu;

private:
	static int sOpen;
	bool mClosing = false;
};

#endif // ES_APP_GUIS_GUI_SIDE_MENU_H
