#pragma once
#ifndef ES_CORE_HELP_PROMPT_H
#define ES_CORE_HELP_PROMPT_H

#include <string>

// What a button does on the screen in front. It is only what is shown: a click on it presses the button (see HelpComponent)
struct HelpPrompt
{
	HelpPrompt() { }
	HelpPrompt(const std::string& button, const std::string& label, bool held = false) : first(button), second(label), hold(held) { }

	std::string first;  // the button
	std::string second; // what it does
	bool hold = false;  // it does it when it is held: a click is enough for it, then
};

#endif // ES_CORE_HELP_PROMPT_H
