#pragma once
#ifndef ES_APP_GUIS_GUI_DETECT_DEVICE_H
#define ES_APP_GUIS_GUI_DETECT_DEVICE_H

#include "GuiComponent.h"
#include "components/PageHeader.h"
#include "components/PageMessage.h"

// Asks for the controller to be mapped (see GuiInputConfig): the one that has a button held. B goes back, if it is not held, and
// so do Esc and the hotkey
class GuiDetectDevice : public GuiComponent
{
public:
	GuiDetectDevice(Window* window, const std::function<void()>& doneCallback = nullptr);

	bool input(InputConfig* config, Input input) override;
	void update(int deltaTime) override;
	void render(const Transform4x4f& parentTrans) override;
	std::vector<HelpPrompt> getHelpPrompts() override;
	bool isPage() const override { return true; }

private:
	void hold(InputConfig* config);

	PageHeader mHeader;
	PageMessage mMessage;
	std::string mHint; // while nothing is held

	InputConfig* mHoldingConfig = nullptr;
	int mHoldingDevice = 0; // (the configurations are made again when something is connected)
	int mHeldTime = 0;

	const std::function<void()> mDoneCallback;
};

#endif // ES_APP_GUIS_GUI_DETECT_DEVICE_H
