#pragma once
#ifndef ES_CORE_GUIS_GUI_TEXT_EDIT_POPUP_H
#define ES_CORE_GUIS_GUI_TEXT_EDIT_POPUP_H

#include "guis/GuiTextEditPopupBase.h"

class GuiTextEditPopup : public GuiTextEditPopupBase
{
public:
	// Asks for a text with the on-screen keyboard, or with this window when it is off (see UseOSK)
	static void open(Window* window, const std::string& title, const std::string& initValue,
		const std::function<void(const std::string&)>& okCallback, bool multiLine = false, const char* acceptBtnText = "OK");

	GuiTextEditPopup(Window* window, const std::string& title, const std::string& initValue, 
		const std::function<void(const std::string&)>& okCallback, bool multiLine, const char* acceptBtnText = "OK");

	bool input(InputConfig* config, Input input);
	void onSizeChanged();
	void update(int deltaTime) override;
	bool hitTest(int x, int y, Transform4x4f& parentTransform, std::vector<GuiComponent*>* pResult = nullptr) override;
	bool onMouseClick(int button, bool pressed, int x, int y) override;
	std::vector<HelpPrompt> getHelpPrompts() override;

private:
	float titleHeight() const;
	std::shared_ptr<ComponentGrid> mButtonGrid;
};

#endif // ES_CORE_GUIS_GUI_TEXT_EDIT_POPUP_H
