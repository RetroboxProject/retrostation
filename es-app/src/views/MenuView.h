#pragma once
#ifndef ES_APP_VIEWS_MENU_VIEW_H
#define ES_APP_VIEWS_MENU_VIEW_H

#include "GuiComponent.h"
#include <memory>

class GuiMenu;

// The main menu as a section of the main screen, as Home or the library are: it is not over them but one more view, that
// comes in like the others do. It holds the menu of the sections and the settings (GuiMenu), which is made new each time
// it is shown, as what it offers depends on where it was opened from.
class MenuView : public GuiComponent
{
public:
	explicit MenuView(Window* window);
	~MenuView();

	void onShow() override;
	void onHide() override;
	void update(int deltaTime) override;
	void render(const Transform4x4f& parentTrans) override;
	bool input(InputConfig* config, Input input) override;
	bool hitTest(int x, int y, Transform4x4f& parentTransform, std::vector<GuiComponent*>* pResult = nullptr) override;
	std::vector<HelpPrompt> getHelpPrompts() override;

	// The menu is made again with the next frame (what it offers changed)
	void rebuild() { mRebuild = true; }

	GuiMenu* menu() const { return mMenu.get(); }

private:
	void build();
	void releaseMenu();

	std::unique_ptr<GuiMenu> mMenu;
	bool mRebuild;
};

#endif
