#pragma once
#ifndef ES_APP_GUIS_GUI_SYSTEM_SETUP_H
#define ES_APP_GUIS_GUI_SYSTEM_SETUP_H

#include "guis/GuiWelcome.h"

// The first screen of the first start where the frontend is all that there is to set the machine with (see
// ApiSystem::hasConsoleSettings): its language, its time and its network. Each one is set as soon as it is chosen, and the
// session starts over after it, for all of it to have them.
//
// Setting: SystemSetup (whether it was done).
class GuiSystemSetup : public GuiWelcome
{
public:
	// At the start, before anything is loaded
	static void openIfNeeded(Window* window);

	void update(int deltaTime) override;

private:
	GuiSystemSetup(Window* window);

	void showValues();
	void setLanguage(const std::string& language);
	void confirm() override;

	std::shared_ptr<TextComponent> mDate;
	std::shared_ptr<TextComponent> mNetwork;
	int mSinceCheck = 0;
};

#endif // ES_APP_GUIS_GUI_SYSTEM_SETUP_H
