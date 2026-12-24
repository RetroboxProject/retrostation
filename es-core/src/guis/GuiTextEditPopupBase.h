#pragma once
#ifndef ES_CORE_GUIS_GUI_TEXT_EDIT_POPUP_BASE_H
#define ES_CORE_GUIS_GUI_TEXT_EDIT_POPUP_BASE_H

#include "components/ComponentGrid.h"
#include "components/NinePatchComponent.h"
#include "components/TextComponent.h"
#include "components/TextEditComponent.h"
#include "GuiComponent.h"

// Common frame of the text edit popups: themed background, title and text field
class GuiTextEditPopupBase : public GuiComponent
{
public:
	bool onMouseClick(int button, bool pressed, int x, int y) override;

protected:
	GuiTextEditPopupBase(Window* window, const std::string& title, const std::string& initValue, bool multiLine, int gridRows, bool ownKeyboard);

	NinePatchComponent mBackground;
	ComponentGrid mGrid;

	std::shared_ptr<TextComponent> mTitle;
	std::shared_ptr<TextEditComponent> mText;

	bool mMultiLine;
};

#endif // ES_CORE_GUIS_GUI_TEXT_EDIT_POPUP_BASE_H
