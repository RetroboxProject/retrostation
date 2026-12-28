#pragma once
#ifndef ES_CORE_INPUT_MANAGER_H
#define ES_CORE_INPUT_MANAGER_H

#include <SDL_joystick.h>
#include <map>
#include <pugixml.hpp>
#include <utils/Delegate.h>

#include "GunManager.h"

class InputConfig;
class Window;
class GunManager;

union SDL_Event;

struct PlayerDeviceInfo
{
	int index;
	int batteryLevel;
	bool isWheel;
};

class IJoystickChangedEvent
{
public:
	virtual void onJoystickChanged() = 0;
};

//you should only ever instantiate one of these, by the way
class InputManager
{
public:
	static InputManager* getInstance();

	virtual ~InputManager();

	void writeDeviceConfig(InputConfig* config);
	void doOnFinish();
	static std::string getConfigPath();

	void init();
	void deinit();

	int getNumJoysticks();

	// There is a keyboard to write with: not one that a program makes, nor whatever has a few keys (a power button, a remote).
	// True as well when it cannot be known
	static bool hasKeyboard();

	int getNumConfiguredDevices();

	std::vector<InputConfig*> getInputConfigs();

	bool parseEvent(const SDL_Event& ev, Window* window);

	void updateGuns(Window* window);
	std::vector<Gun*>& getGuns() { return mGunManager->getGuns(); }

	// this list helps to convert mice to guns
	std::vector<std::string> getMice();

	std::string configureEmulators();

	// information about last association players/pads 
	std::map<int, PlayerDeviceInfo>& lastKnownPlayersDeviceIndexes() { return m_lastKnownPlayersDeviceIndexes; }
	void computeLastKnownPlayersDeviceIndexes();
	void assignPlayers(const std::vector<InputConfig*>& players); // the controller of each player, from the first one: it is saved

	void updateBatteryLevel(int id, const std::string& device, const std::string& devicePath, int level);

	static Delegate<IJoystickChangedEvent> joystickChanged;

	GunManager* getGunManager() { return mGunManager; }

	InputConfig* getInputConfigByDevice(int deviceId);
	void restoreDeviceConfig(InputConfig* config); // what it was the last time that it was saved

	// L1 and R1 of one controller (ES's pageup and pagedown), or Ctrl and Shift, held right now or at the
	// last press (a game of a list starts when A is let go, and they can be let go with it): what asks for
	// an emulator to be updated instead of launching it (see EmulatorUpdate)
	bool isReinstallChordHeld() { return mReinstallChord || isReinstallChordDown(); }
	void onPress() { mReinstallChord = isReinstallChordDown(); }

	// One controller that has everything that is mapped to these names down right now
	bool isHeld(const std::vector<const char*>& names);

private:
	InputManager();

	bool isReinstallChordDown();
	bool mReinstallChord = false;

	GunManager* mGunManager;

	static InputManager* mInstance;
	static const int DEADZONE = 23000;
	static std::string getTemporaryConfigPath();

  	void loadDefaultGunConfig();

	std::map<std::string, int> mJoysticksInitialValues;
	std::map<SDL_JoystickID, SDL_Joystick*> mJoysticks;
	std::map<SDL_JoystickID, InputConfig*> mInputConfigs;

	InputConfig* mMouseButtonsInputConfig;
	InputConfig* mKeyboardInputConfig;
  	InputConfig* mGunInputConfig;
	InputConfig* mCECInputConfig;

	std::map<SDL_JoystickID, std::vector<int>> mPrevAxisValues;
	std::map<int, PlayerDeviceInfo> m_lastKnownPlayersDeviceIndexes;
	std::map<int, InputConfig*> computePlayersConfigs();

	bool initialized() const;
	bool loadInputConfig(InputConfig* config); // returns true if successfully loaded, false if not (or didn't exist)
	bool loadFromSdlMapping(InputConfig* config, const std::string& mapping);

	bool tryLoadInputConfig(std::string path, InputConfig* config, bool allowApproximate = true);

	void clearJoysticks();
	void rebuildAllJoysticks(bool deinit = true);
};

#endif // ES_CORE_INPUT_MANAGER_H
