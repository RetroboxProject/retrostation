#pragma once
#ifndef ES_APP_VIEWS_HOME_VIEW_H
#define ES_APP_VIEWS_HOME_VIEW_H

#include "GuiComponent.h"
#include "components/ImageComponent.h"
#include "components/TextComponent.h"

#include <memory>
#include <string>
#include <vector>

class FileData;

// The Home tab. For now it holds the drawer with every app (the games of the "apps" and "linuxapps"
// systems), as a grid of icons or as a list. It is drawn with the menu style of the theme, so any
// theme gets something that fits.
class HomeView : public GuiComponent
{
public:
	HomeView(Window* window);

	bool input(InputConfig* config, Input input) override;
	void update(int deltaTime) override;
	void render(const Transform4x4f& parentTrans) override;
	void onShow() override;
	void onSizeChanged() override;

	std::vector<HelpPrompt> getHelpPrompts() override;

	bool onMouseClick(int button, bool pressed, int x, int y) override;
	void onMouseMove(int x, int y) override;
	bool onMouseWheel(int delta) override;

	// The systems the apps come from
	static const std::vector<std::string>& appSystems();

private:
	struct Item
	{
		FileData* game;
		std::string name;
		std::unique_ptr<ImageComponent> icon;
		std::unique_ptr<TextComponent> label;
		std::unique_ptr<TextComponent> initial; // stands for the icon when there is none
	};

	void reload();
	void relayout();
	void move(int dx, int dy);
	void launchSelected(int index);
	void ensureVisible();

	Vector2f cellSize() const;
	int columns() const;
	Renderer::Rect viewport() const;
	int itemAt(int x, int y) const;
	float contentHeight() const;
	void clampScroll();

	std::vector<Item> mItems;
	std::unique_ptr<TextComponent> mEmpty;
	int mSelected;
	bool mList;
	float mScroll;

	// touch and mouse: a press that moves is a scroll, one that does not is a tap
	bool mPressed;
	bool mDragging;
	int mPressX, mPressY;
	float mPressScroll;
};

#endif // ES_APP_VIEWS_HOME_VIEW_H
