#pragma once
#ifndef ES_APP_GUIS_GUI_DETECT_DEVICE_H
#define ES_APP_GUIS_GUI_DETECT_DEVICE_H

#include "components/PageMessage.h"
#include "views/PageView.h"

// Asks for the controller to be mapped (see GuiInputConfig): the one that has a button held. B goes back, if it is not held, and
// so do Esc and the hotkey
class GuiDetectDevice : public PageView
{
public:
	GuiDetectDevice(Window* window, const std::function<void()>& doneCallback = nullptr);

	bool input(InputConfig* config, Input input) override;
	std::vector<HelpPrompt> getHelpPrompts() override;

protected:
	void updatePage(int deltaTime) override;
	void renderPage(const Transform4x4f& trans) override;

private:
	void hold(InputConfig* config);

	PageMessage mMessage;
	std::string mHint; // while nothing is held

	InputConfig* mHoldingConfig = nullptr;
	int mHoldingDevice = 0; // (the configurations are made again when something is connected)
	int mHeldTime = 0;

	const std::function<void()> mDoneCallback;
};

#endif // ES_APP_GUIS_GUI_DETECT_DEVICE_H
