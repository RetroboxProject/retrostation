#pragma once
#ifndef ES_CORE_GUIS_GUI_TEXT_EDIT_POPUP_H
#define ES_CORE_GUIS_GUI_TEXT_EDIT_POPUP_H

#include "guis/GuiTextEditPopupBase.h"

class GuiTextEditPopup : public GuiTextEditPopupBase
{
public:
	GuiTextEditPopup(Window* window, const std::string& title, const std::string& initValue, 
		const std::function<void(const std::string&)>& okCallback, bool multiLine, const char* acceptBtnText = "OK");

	bool input(InputConfig* config, Input input);
	void onSizeChanged();
	std::vector<HelpPrompt> getHelpPrompts() override;

private:
	std::shared_ptr<ComponentGrid> mButtonGrid;
};

#endif // ES_CORE_GUIS_GUI_TEXT_EDIT_POPUP_H
