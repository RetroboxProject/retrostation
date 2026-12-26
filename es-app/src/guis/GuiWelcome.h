#pragma once
#ifndef ES_APP_GUIS_GUI_WELCOME_H
#define ES_APP_GUIS_GUI_WELCOME_H

#include "guis/GuiSettings.h"

#include <string>

// A page of settings that can be the first screen of a first start, before anything is loaded: there is nothing to go back to
// then, and it is left with its button.
class GuiWelcome : public GuiSettings
{
public:
	bool input(InputConfig* config, Input input) override;
	std::vector<HelpPrompt> getHelpPrompts() override;
	bool isFirstScreen() const override { return mAtStart; }

protected:
	// (`title` is the one of the page in the menu)
	GuiWelcome(Window* window, bool atStart, const std::string& title = "");

	// What it needs to be the first screen, before it is made
	static void prepareStart(Window* window);

	// Its button
	virtual void confirm() = 0;

	const bool mAtStart;
};

#endif // ES_APP_GUIS_GUI_WELCOME_H
