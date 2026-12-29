#pragma once
#ifndef ES_APP_GUIS_GUI_CONSOLES_AND_EMULATORS_H
#define ES_APP_GUIS_GUI_CONSOLES_AND_EMULATORS_H

#include "guis/GuiSettings.h"
#include "systems/SystemsConfig.h"

// The consoles and the emulators, as the files of the configuration say them, to add, change and take out.
//
// It is a page (the width of the menus of the settings), with two tabs: the consoles and the emulators. What
// is changed is written in a drop-in of the folder of the configuration (see SystemsConfigFiles), which is
// what makes it count over the ones of the app: nothing of stock is touched, and what is taken out is left
// saying that it is (so it can be brought back).
//
// Only Android: elsewhere the systems are the ones of retrobox-core.
class GuiConsolesAndEmulators : public GuiSettings
{
public:
	GuiConsolesAndEmulators(Window* window);

	// What the menu of the games calls. It needs the consoles and the emulators that are read (SystemsConfigFiles),
	// and it is only there when the app is the one that makes them
	static void show(Window* window);

	bool input(InputConfig* config, Input input) override;
	std::vector<HelpPrompt> getHelpPrompts() override;

protected:
	void back() override;

private:
	void loadList();

	void addEntry();
	void editConsole(const SystemsConfig::Console& console);
	void editEmulator(const SystemsConfig::Emulator& emulator);

	// (it asks first: it is what the X of the gamepad does)
	void takeOut(const std::string& name, bool console);

	// What is added, changed or taken out is saved here: it is written in the folder of the configuration, and
	// the files are read again
	void save(const SystemsConfig::Console& console);
	void save(const SystemsConfig::Emulator& emulator);

	int mTab = 0;          // 0: the consoles, 1: the emulators
	bool mChanged = false;
};

#endif // ES_APP_GUIS_GUI_CONSOLES_AND_EMULATORS_H
