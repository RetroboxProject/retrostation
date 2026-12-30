#pragma once
#ifndef ES_CORE_COMPONENTS_HELP_COMPONENT_H
#define ES_CORE_COMPONENTS_HELP_COMPONENT_H

#include "GuiComponent.h"
#include "HelpStyle.h"

class ButtonGlyph;
class ComponentGrid;
class TextComponent;

class HelpComponent : public GuiComponent
{
public:
	HelpComponent(Window* window);

	void clearPrompts();
	void setPrompts(const std::vector<HelpPrompt>& prompts);

	void render(const Transform4x4f& parent) override;
	void setOpacity(unsigned char opacity) override;

	void setStyle(const HelpStyle& style);

	virtual bool hitTest(int x, int y, Transform4x4f& parentTransform, std::vector<GuiComponent*>* pResult = nullptr) override;
	virtual bool onMouseClick(int button, bool pressed, int x, int y);

	// The click is over: lets go the button that it pressed. False if there is none
	bool release();

private:
	std::string getHotButton() const;
	void renderSeparators(const Transform4x4f& trans);

	std::shared_ptr<ComponentGrid> mGrid;
	void updateGrid();
	bool mChanged = false; // the grid is made when it is drawn: a change of screen sets the prompts several times

	std::vector<HelpPrompt> mPrompts;
	HelpStyle mStyle;

	struct Item
	{
		HelpPrompt prompt;
		std::shared_ptr<ButtonGlyph> icon;
		std::shared_ptr<TextComponent> label;
	};
	std::vector<Item> mItems; // what the grid has, from left to right

	// what the pointer is over, and where from the middle of its icon
	int mHotItem;
	Vector2f mHotPoint;

	std::string mPressed; // the button that a click holds
};

#endif // ES_CORE_COMPONENTS_HELP_COMPONENT_H
