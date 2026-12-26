#pragma once

#include "GuiSettings.h"
#include <vector>

class Window;

class GuiControllersSettings : public GuiSettings
{
public:
	static void openControllersSettings(Window* wnd, int autoSel = 0);
	static void openBluetoothSettings(Window* window);
	
	GuiControllersSettings(Window* wnd, int autosel = 0);

private:
	void openControllersSpecificSettings_sindengun();
	void openControllersSpecificSettings_wiigun();
	void openControllersSpecificSettings_steamdeckgun();
	void addGunSettings();
	void addBluetoothSettings();
	void addButtonSettings();
	void addFrontendSettings();
	void addDisplaySettings(int autoSel);
	void reopen(int autoSel);
#ifdef BATOCERA
	void addBehaviorSettings();
	void addLedSettings(int autoSel);
#endif

	void openControllersHotkeys();
  	void openGlobalHotkeys();
  	void openKeyboardtopads();
    	void openTrackballSpinners();
  	void openLEDBatteryLevels();
  	void initializeGlobalHotkeys(Window* window, GuiSettings* s);
  	void declareGlobalHotkey(Window* window, GuiSettings* s);
  	void initializeTrackballSpinners(Window* window, GuiSettings* s);
  	void declareTrackballSpinners(Window* window, GuiSettings* s, const std::string& type);
};
