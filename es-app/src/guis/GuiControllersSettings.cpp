#include "GuiControllersSettings.h"

#include "components/SwitchComponent.h"
#include "components/OptionListComponent.h"
#include "components/SliderComponent.h"
#include "views/ViewController.h"

#include "guis/GuiDetectDevice.h"
#include "guis/GuiBluetoothPair.h"
#include "ThreadedBluetooth.h"
#include "guis/GuiBluetoothDevices.h"
#include "guis/GuiKeyboardtopads.h"
#include "GameSession.h"

#include "guis/GuiMsgBox.h"
#include "GuiLoading.h"
#include "InputManager.h"
#include "SystemConf.h"
#include "ApiSystem.h"
#include "math/Misc.h"
#include "renderers/Renderer.h"
#include "resources/Font.h"
#include "utils/StringUtil.h"

#if defined(HAVE_BLUEZ)
#include "BluezBluetooth.h"
#endif

#include <sstream>
#include <algorithm>

#define gettext_controllers_settings				_("CONTROLLER SETTINGS")
#define gettext_controllers_and_bluetooth_settings  _("CONTROLLER & BLUETOOTH SETTINGS")

#define gettext_controllers_priority _("CONTROLLERS PRIORITY")
#define gettext_controllers_player_assigments _("PLAYER ASSIGNMENTS")

#define gettext_controllerid _("CONTROLLER #%i")
#define gettext_playerid _("P%i'S CONTROLLER")

// Windows and Android do not have bluetooth support here, so affect the label for them
#if WIN32 || defined(__ANDROID__)
#define controllers_settings_label		gettext_controllers_settings
#define controllers_group_label		gettext_controllers_priority
#else
#define controllers_settings_label		gettext_controllers_and_bluetooth_settings
#define controllers_group_label		gettext_controllers_player_assigments
#endif

struct hotkeyInputDefinition
{
	std::string code;
	std::string name;
};
struct hotkeyTargetDefinition
{
	std::string code;
	std::string name;
};

// battery led mode levels (level=color lines from the led daemon), drawn as a 0-100 % bar
class BatteryLedBar : public GuiComponent
{
public:
	BatteryLedBar(Window* window, const std::vector<std::string>& profile) : GuiComponent(window), mTime(0)
	{
		auto font = ThemeData::getMenuTheme()->Text.font;
		setSize(Renderer::getScreenWidth() * (Renderer::isSmallScreen() ? 0.25f : 0.15f), font->getLetterHeight());

		int red, green, blue;
		ApiSystem::getInstance()->getLEDColours(red, green, blue);

		for (auto line : profile)
		{
			auto pair = Utils::String::split(line, '=');
			if (pair.size() != 2 || pair[0].empty() || !isdigit(pair[0][0]))
				continue;

			// PULSE_RRGGBB and BLINK_RRGGBB blink on the bar, PULSE alone uses the EmulationStation colour
			std::string colour = pair[1];
			bool blink = Utils::String::startsWith(colour, "PULSE") || Utils::String::startsWith(colour, "BLINK");
			if (blink)
				colour = colour.size() > 6 ? colour.substr(6) : "ESCOLOR";

			unsigned int rgba = 0x404040FF;
			if (colour == "ESCOLOR")
				rgba = (red << 24) | (green << 16) | (blue << 8) | 0xFF;
			else if (colour.size() == 6)
				rgba = ((unsigned int)strtoul(colour.c_str(), nullptr, 16) << 8) | 0xFF;

			mLevels.push_back({ Utils::String::toInteger(pair[0]), rgba, blink });
		}
	}

	void update(int deltaTime) override
	{
		mTime = (mTime + deltaTime) % 1000;
		GuiComponent::update(deltaTime);
	}

	void render(const Transform4x4f& parentTrans) override
	{
		Transform4x4f trans = parentTrans * getTransform();
		Renderer::setMatrix(trans);
		Renderer::drawRect(0.0f, 0.0f, mSize.x(), mSize.y(), 0x404040FF);

		for (size_t i = 0; i < mLevels.size(); i++)
		{
			int to = i + 1 < mLevels.size() ? mLevels[i + 1].level : 100;
			unsigned int colour = mLevels[i].blink && mTime >= 500 ? (mLevels[i].colour & 0xFFFFFF00) | 0x40 : mLevels[i].colour;
			Renderer::drawRect(mSize.x() * mLevels[i].level / 100.0f, 0.0f, mSize.x() * (to - mLevels[i].level) / 100.0f, mSize.y(), colour);
		}
	}

private:
	struct Level
	{
		int level;
		unsigned int colour;
		bool blink;
	};

	std::vector<Level> mLevels;
	int mTime;
};

// colour presets of the led menus, as RRGGBB
static std::vector<std::pair<std::string, std::string>> ledColourPresets()
{
	return {
		{ _("RED"), "FF0000" },
		{ _("ORANGE"), "FF5000" },
		{ _("YELLOW"), "FFC800" },
		{ _("GREEN"), "00FF00" },
		{ _("CYAN"), "00FFFF" },
		{ _("BLUE"), "0000FF" },
		{ _("PURPLE"), "8000FF" },
		{ _("PINK"), "FF00A5" },
		{ _("WHITE"), "FFFFFF" }
	};
}

static std::vector<hotkeyTargetDefinition> hotkeyTargetLabels()
{
	return
	{
		{ "bezels",           _("OVERLAYS") },
		{ "brightness-cycle", _("BRIGHTNESS CYCLE") },
		{ "controlcenter",    _("CONTROL CENTER") },
		{ "exit",             _("EXIT") },
		{ "pause",            _("PAUSE") },
		{ "menu",             _("MENU") },
		{ "files",            _("FILES") },
		{ "coin",             _("COIN") },
		{ "fastforward",      _("FAST FORWARD") },
		{ "next_disk",        _("NEXT DISK") },
		{ "next_slot",        _("NEXT SLOT") },
		{ "previous_slot",    _("PREVIOUS SLOT") },
		{ "reset",            _("RESET") },
		{ "save_state",       _("SAVE STATE") },
		{ "restore_state",    _("RESTORE STATE") },
		{ "rewind",           _("REWIND") },
		{ "screen_layout",    _("SCREEN LAYOUT") },
		{ "screenshot",       _("SCREENSHOT") },
		{ "swap_screen",      _("SWAP SCREEN") },
		{ "translation",      _("TRANSLATION") },
		{ "volumedown",       _("VOLUME DOWN") },
		{ "volumeup",         _("VOLUME UP") },
		{ "volumemute",       _("VOLUME MUTE") },
		{ "recording-start",  _("START RECORDING") },
		{ "recording-stop",   _("STOP RECORDING") },
		{ "onscreen-keyboard",_("KEYBOARD TOGGLE") },
	};
}

// Display name of a hotkey target; falls back to the code itself when it is unknown
static std::string hotkeyTargetName(const std::vector<hotkeyTargetDefinition>& targets, const std::string& code)
{
	for (const auto& target : targets)
		if (target.code == code)
			return target.name;

	return code;
}

std::string GuiControllersSettings::getControllersSettingsLabel()
{
	return controllers_settings_label;
}

void GuiControllersSettings::openControllersSettings(Window* wnd, int autoSel)
{
	wnd->pushGui(new GuiControllersSettings(wnd, autoSel));
}

void GuiControllersSettings::addGunSettings()
{
	bool sindenguns_menu = false;
	bool wiiguns_menu = false;
	bool steamdeckguns_menu = false;

	for (auto gun : InputManager::getInstance()->getGuns())
	{
		sindenguns_menu |= gun->needBorders();
		wiiguns_menu |= gun->name() == "Wii Gun calibrated";
		steamdeckguns_menu |= gun->name() == "Steam Gun";
	}

	for (auto joy : InputManager::getInstance()->getInputConfigs())
		wiiguns_menu |= joy->getDeviceName() == "Nintendo Wii Remote";

	for (auto mouse : InputManager::getInstance()->getMice()) // the Steam Mouse can be converted to a Steam Gun via options
		steamdeckguns_menu |= mouse == "Steam Mouse";

	if (sindenguns_menu)
		addEntry(_("SINDEN GUN SETTINGS"), true, [this] { openControllersSpecificSettings_sindengun(); });

	if (wiiguns_menu)
		addEntry(_("WIIMOTE GUN SETTINGS"), true, [this] { openControllersSpecificSettings_wiigun(); });

	if (steamdeckguns_menu)
		addEntry(_("STEAMDECK MOUSE/GUN SETTINGS"), true, [this] { openControllersSpecificSettings_steamdeckgun(); });
}

void GuiControllersSettings::addBluetoothSettings(int autoSel)
{
	Window* window = mWindow;

	if (ApiSystem::getInstance()->isScriptingSupported(ApiSystem::BLUETOOTH))
	{
		addGroup(_("BLUETOOTH"));

#if defined(HAVE_BLUEZ) && !defined(BATOCERA)
		// Bluetooth enable: the switch is the power state of the adapter itself, as BlueZ reports it
		bool btPowered = Bluez::isPowered();
		auto enable_bt = std::make_shared<SwitchComponent>(mWindow);
		enable_bt->setState(btPowered);
		addWithLabel(_("ENABLE BLUETOOTH"), enable_bt, autoSel == 2);
		enable_bt->setOnChangedCallback([this, window, enable_bt, btPowered]
		{
			bool btEnabled = enable_bt->getState();
			if (btEnabled != btPowered)
			{
				if (btEnabled)
					ApiSystem::getInstance()->enableBluetooth();
				else
					ApiSystem::getInstance()->disableBluetooth();

				reopen(2);
			}
		});
#endif

#if defined(BATOCERA)
		// Bluetooth enable
		bool baseBtEnabled = SystemConf::getInstance()->getBool("controllers.bluetooth.enabled");
		auto enable_bt = std::make_shared<SwitchComponent>(mWindow);
		enable_bt->setState(baseBtEnabled);
		addWithLabel(_("ENABLE BLUETOOTH"), enable_bt, autoSel == 2);
		enable_bt->setOnChangedCallback([this, window, enable_bt, baseBtEnabled]
		{
			bool btEnabled = enable_bt->getState();
			if (btEnabled != baseBtEnabled)
			{
				SystemConf::getInstance()->setBool("controllers.bluetooth.enabled", btEnabled);
				SystemConf::getInstance()->saveSystemConf();
				if (btEnabled)
					ApiSystem::getInstance()->enableBluetooth();
				else
					ApiSystem::getInstance()->disableBluetooth();

				reopen(2);
			}
		});

		addSaveFunc([enable_bt]
		{
			bool btEnabled = enable_bt->getState();
			if (btEnabled != SystemConf::getInstance()->getBool("controllers.bluetooth.enabled"))
			{
				SystemConf::getInstance()->setBool("controllers.bluetooth.enabled", btEnabled);
				SystemConf::getInstance()->saveSystemConf();
				if (btEnabled)
					ApiSystem::getInstance()->enableBluetooth();
				else
					ApiSystem::getInstance()->disableBluetooth();
			}
		});

		if (baseBtEnabled)
		{
#endif

		// PAIR A BLUETOOTH CONTROLLER
		addEntry(_("PAIR BLUETOOTH PADS AUTOMATICALLY"), false, [window] { ThreadedBluetooth::start(window); });

#if defined(BATOCERA) || defined(WIN32) || defined(HAVE_BLUEZ)
		// PAIR A BLUETOOTH CONTROLLER OR BT AUDIO DEVICE
		addEntry(_("PAIR A BLUETOOTH DEVICE MANUALLY"), false, [window]
		{
			if (ThreadedBluetooth::isRunning())
				window->pushGui(new GuiMsgBox(window, _("BLUETOOTH SCAN IS ALREADY RUNNING.")));
			else
				window->pushGui(new GuiBluetoothPair(window));
		});
#endif
		// FORGET BLUETOOTH CONTROLLERS OR BT AUDIO DEVICES
		addEntry(_("BLUETOOTH DEVICE LIST"), false, [window] { window->pushGui(new GuiBluetoothDevices(window)); });

#if defined(BATOCERA)
		}
#endif
	}
}

// The menu again, with what a switch shows or hides; what was changed in it is kept
void GuiControllersSettings::reopen(int autoSel)
{
	Window* window = mWindow;
	close();
	openControllersSettings(window, autoSel);
}

// How the controllers move around the frontend itself
void GuiControllersSettings::addNavigationSettings()
{
	addGroup(_("NAVIGATION"));

	const auto buttonsChanged = [this]
	{
		InputConfig::AssignActionButtons();
		setVariable("reloadAll", true);
	};
	addSwitch(_("SWITCH CONFIRM & CANCEL BUTTONS IN EMULATIONSTATION"), _("Switches the South and East buttons in the frontend only: the games keep theirs."), "InvertButtons", true, buttonsChanged);
	addSwitch(_("OPEN THE MAIN MENU WITH SELECT"), _("Start opens the options of the screen. When this is off, it is the other way around, as in Batocera."), "SelectOpensMenu", true, buttonsChanged);
	addSwitch(_("ACCESS GAME OPTIONS WITH NORTH BUTTON"), _("Switches to short-press North for Savestates & long-press South button for Game Options"), "GameOptionsAtNorth", true, [this] { setVariable("reloadAll", true); });
	addSwitch(_("CONTROL EMULATIONSTATION WITH FIRST JOYSTICK ONLY"), "FirstJoystickOnly", true);

#ifndef __ANDROID__ // (there the volume is of the system, and there are no guns)
	addSwitch(_("RIGHT ANALOG STICK CHANGES VOLUME"), _("Move the right stick up/down to raise or lower the audio volume."), "RightStickVolume", true, nullptr);

	auto gunTolerance = std::make_shared<SliderComponent>(mWindow, 0.f, 10.f, 0.1f, "%");
	gunTolerance->setValue(Settings::getInstance()->getFloat("GunMoveTolerence"));
	addWithLabel(_("GUN MOVE TOLERENCE"), gunTolerance);
	addSaveFunc([gunTolerance] { Settings::getInstance()->setFloat("GunMoveTolerence", gunTolerance->getValue()); });
#endif
}

void GuiControllersSettings::addDisplaySettings(int autoSel)
{
	Window* window = mWindow;

	addGroup(_("DISPLAY OPTIONS"));

	addSwitch(_("ASK FOR A CONTROLLER WHEN THERE IS NONE"), _("Turn it off to use a keyboard, a mouse or the touch screen instead"), "AskForController", true, nullptr);

	// CONTROLLER NOTIFICATION
	addSwitch(_("SHOW CONTROLLER NOTIFICATIONS"), "ShowControllerNotifications", true);

	// CONTROLLER ACTIVITY
	auto activity = std::make_shared<SwitchComponent>(mWindow);
	activity->setState(Settings::getInstance()->getBool("ShowControllerActivity"));
	addWithLabel(_("SHOW CONTROLLER ACTIVITY"), activity, autoSel == 1);
	activity->setOnChangedCallback([this, window, activity]
	{
		if (Settings::getInstance()->setBool("ShowControllerActivity", activity->getState()))
		{
			reopen(1);
		}
	});

	if (Settings::getInstance()->getBool("ShowControllerActivity"))
		addSwitch(_("SHOW CONTROLLER BATTERY LEVEL"), "ShowControllerBattery", true);

#ifndef __ANDROID__
	addSwitch(_("SHOW GUN NOTIFICATIONS"), "ShowGunsNotifications", true);
	addSwitch(_("DRAW GUN CROSSHAIR"), "DrawGunCrosshair", true);
#endif
}

#ifdef BATOCERA
void GuiControllersSettings::addBehaviorSettings()
{
	Window* window = mWindow;

	addGroup(_("BEHAVIOR"));

	addEntry(_("JOYSTICKS HOTKEYS"), true, [this] { openControllersHotkeys(); });

	auto restrictHotkeys = std::make_shared<SwitchComponent>(window);
	restrictHotkeys->setState(SystemConf::getInstance()->getBool("global.exithotkeyonly"));
	addWithLabel(_("RESTRICT JOYSTICKS HOTKEYS TO EXIT"), restrictHotkeys);
	addSaveFunc([restrictHotkeys] { SystemConf::getInstance()->setBool("global.exithotkeyonly", restrictHotkeys->getState()); });

	addEntry(_("GLOBAL HOTKEYS"), true, [this] { openGlobalHotkeys(); });
	addEntry(_("KEYBOARDTOPADS"), true, [this] { openKeyboardtopads(); });
	addEntry(_("TRACKBALLS AND SPINNERS"), true, [this] { openTrackballSpinners(); });
}
#endif

#ifdef BATOCERA
void GuiControllersSettings::addLedSettings(int autoSel)
{
	Window* window = mWindow;

	// controller LEDs
	int red, green, blue;
	bool ledSupported = ApiSystem::getInstance()->getLED(red, green, blue);

	if (ledSupported) {
		addGroup(_("LED HARDWARE"));

		auto led_enabled_switch = std::make_shared<SwitchComponent>(mWindow);
		bool isEnabled = ApiSystem::getInstance()->isLEDEnabled();
		led_enabled_switch->setState(isEnabled);
		addWithLabel(_("ENABLE LED"), led_enabled_switch);
		led_enabled_switch->setOnChangedCallback([led_enabled_switch]
		{
			// apply at once like LED MODE, the led daemon reads batocera.conf
			ApiSystem::getInstance()->setLEDEnabled(led_enabled_switch->getState());
			SystemConf::getInstance()->saveSystemConf();
		});
		
		// Only display RGB color sliders and modes if the hardware is NOT monochrome
		if (!ApiSystem::getInstance()->isLEDMonochrome()) {
			// LED MODE Dropdown Component
			std::string currentMode = SystemConf::getInstance()->get("led.mode");
			if (currentMode.empty())
				currentMode = "static";

			auto ledMode = std::make_shared<OptionListComponent<std::string>>(mWindow, _("LED MODE"), false);
			ledMode->addRange({
				{ _("STATIC"), "static" },
				{ _("RAINBOW"), "rainbow" },
				{ _("CHROMA"), "chroma" },
				{ _("PULSE"), "pulse" },
				{ _("BATTERY"), "battery" }
			}, currentMode);
			addWithLabel(_("LED MODE"), ledMode, autoSel == 3);

			// Track if sliders were adjusted so we can revert mode back to static
			auto sliderChanged = std::make_shared<bool>(false);

			// the battery mode shows its levels instead of the colour, reopen the menu to switch
			ledMode->setSelectedChangedCallback([this, window, currentMode, sliderChanged](const std::string& mode)
			{
				if ((mode == "battery") == (currentMode == "battery"))
					return;

				*sliderChanged = false;
				window->postToUiThread([this, window]
				{
					save();
					delete this;
					openControllersSettings(window, 3);
				});
			});

			if (currentMode == "battery")
			{
				addWithLabel(_("BATTERY LEVELS"), std::make_shared<BatteryLedBar>(mWindow, ApiSystem::getInstance()->getLEDBatteryProfile()), false, [this] { openLEDBatteryLevels(); });
				addEntry(_("EDIT BATTERY LEVELS"), true, [this] { openLEDBatteryLevels(); });
			}
			else
			{
				// RGB Configuration Colors
				std::string colourString = SystemConf::getInstance()->get("led.colour");
				if (colourString.empty())
					colourString = "255 0 165";

				std::stringstream ss(colourString);
				ss >> red >> green >> blue; 

				auto redLEDComponent = std::make_shared<SliderComponent>(mWindow, 0.f, 255.f, 1.f);
				auto greenLEDComponent = std::make_shared<SliderComponent>(mWindow, 0.f, 255.f, 1.f);
				auto blueLEDComponent = std::make_shared<SliderComponent>(mWindow, 0.f, 255.f, 1.f);

				// presets on top of the sliders, which still give any colour
				auto ledPreset = std::make_shared<OptionListComponent<std::string>>(mWindow, _("COLOR PRESET"), false);
				ledPreset->add(_("CUSTOM"), "custom", false);
				for (auto preset : ledColourPresets())
				{
					unsigned int rgb = strtoul(preset.second.c_str(), nullptr, 16);
					std::string value = std::to_string(rgb >> 16) + " " + std::to_string((rgb >> 8) & 0xFF) + " " + std::to_string(rgb & 0xFF);
					ledPreset->add(preset.first, value, value == colourString);
				}
				if (!ledPreset->hasSelection())
					ledPreset->selectFirstItem();
				ledPreset->setSelectedChangedCallback([redLEDComponent, greenLEDComponent, blueLEDComponent](const std::string& colour)
				{
					int r, g, b;
					std::stringstream ss(colour);
					if (ss >> r >> g >> b)
					{
						redLEDComponent->setValue(r);
						greenLEDComponent->setValue(g);
						blueLEDComponent->setValue(b);
					}
				});
				addWithLabel(_("COLOR PRESET"), ledPreset);

				redLEDComponent->setValue(red);
				redLEDComponent->setOnValueChanged([greenLEDComponent, blueLEDComponent, sliderChanged](const float &newVal) {
					int redInt = static_cast<int>(newVal);
					int greenInt = static_cast<int>(greenLEDComponent->getValue());
					int blueInt = static_cast<int>(blueLEDComponent->getValue());
					*sliderChanged = true;
					ApiSystem::getInstance()->setLEDColours(redInt, greenInt, blueInt);
					std::string colourString = std::to_string(redInt) + " " + std::to_string(greenInt) + " " + std::to_string(blueInt);
					SystemConf::getInstance()->set("led.colour", colourString);
				});
				addWithLabel(_("RED"), redLEDComponent);

				greenLEDComponent->setValue(green);
				greenLEDComponent->setOnValueChanged([redLEDComponent, blueLEDComponent, sliderChanged](const float &newVal) {
					int redInt = static_cast<int>(redLEDComponent->getValue());
					int greenInt = static_cast<int>(newVal);
					int blueInt = static_cast<int>(blueLEDComponent->getValue());
					*sliderChanged = true;
					ApiSystem::getInstance()->setLEDColours(redInt, greenInt, blueInt);
					std::string colourString = std::to_string(redInt) + " " + std::to_string(greenInt) + " " + std::to_string(blueInt);
					SystemConf::getInstance()->set("led.colour", colourString);
				});
				addWithLabel(_("GREEN"), greenLEDComponent);

				blueLEDComponent->setValue(blue);
				blueLEDComponent->setOnValueChanged([redLEDComponent, greenLEDComponent, sliderChanged](const float &newVal) {
					int redInt = static_cast<int>(redLEDComponent->getValue());
					int greenInt = static_cast<int>(greenLEDComponent->getValue());
					int blueInt = static_cast<int>(newVal);
					*sliderChanged = true;
					ApiSystem::getInstance()->setLEDColours(redInt, greenInt, blueInt);
					std::string colourString = std::to_string(redInt) + " " + std::to_string(greenInt) + " " + std::to_string(blueInt);
					SystemConf::getInstance()->set("led.colour", colourString);
				});
				addWithLabel(_("BLUE"), blueLEDComponent);
			}

			addSaveFunc([led_enabled_switch, ledMode, sliderChanged] {
				bool state = led_enabled_switch->getState();
				if (state != (SystemConf::getInstance()->get("led.enabled") != "0")) {
					ApiSystem::getInstance()->setLEDEnabled(state);
				}

				std::string newMode = ledMode->getSelected();
				if (*sliderChanged) {
					newMode = "static";
				}
				if (newMode != SystemConf::getInstance()->get("led.mode")) {
					ApiSystem::getInstance()->setLEDMode(newMode);
				}
			});
		} else {
			addSaveFunc([led_enabled_switch] {
				bool state = led_enabled_switch->getState();
				if (state != (SystemConf::getInstance()->get("led.enabled") != "0")) {
					ApiSystem::getInstance()->setLEDEnabled(state);
				}
			});
		}
	}
	
	// LED brightness - Only display if the hardware is NOT monochrome
	int ledBrightness;
	if (!ApiSystem::getInstance()->isLEDMonochrome() && ApiSystem::getInstance()->getLEDBrightness(ledBrightness)) {
		auto ledBrightnessComponent = std::make_shared<SliderComponent>(mWindow, 0.f, 100.f, 1.f, "%");
		ledBrightnessComponent->setValue(ledBrightness);
		ledBrightnessComponent->setOnValueChanged([](const float &newVal)
		{
			ApiSystem::getInstance()->setLEDBrightness((int)Math::round(newVal));
			SystemConf::getInstance()->set("led.brightness", std::to_string((int)Math::round(newVal)));
		});

		addWithLabel(_("LED BRIGHTNESS"), ledBrightnessComponent);
	}
}
#endif

void GuiControllersSettings::addPlayerSettings()
{
	Window* window = mWindow;

	// Here we go; for each player
	std::list<int> alreadyTaken = std::list<int>();

	// clear the current loaded inputs
	clearLoadedInput();

	std::vector<std::shared_ptr<OptionListComponent<InputConfigInfo*>>> options;

	auto configList = InputManager::getInstance()->getInputConfigs();

#if WIN32
	for (int player = 0; player < MAX_PLAYERS; player++)
	{
		std::string label = Utils::String::format(gettext_controllerid.c_str(), player + 1);

		auto inputOptionList = std::make_shared<OptionListComponent<InputConfigInfo*> >(mWindow, label, false);
		inputOptionList->add(_("default"), nullptr, false);
		options.push_back(inputOptionList);

		// Checking if a setting has been saved, else setting to default
		std::string configuratedName = Settings::getInstance()->getString(Utils::String::format("INPUT P%iNAME", player + 1));
		std::string configuratedGuid = Settings::getInstance()->getString(Utils::String::format("INPUT P%iGUID", player + 1));
		std::string configuratedPath = Settings::getInstance()->getString(Utils::String::format("INPUT P%iPATH", player + 1));

		bool found = false;

		// Add configurated controller even if it's disconnected
		InputConfigInfo* defaultInputConfig = nullptr;

		if (!configuratedPath.empty())
		{
			InputConfigInfo* newInputConfig = new InputConfigInfo(configuratedName, configuratedGuid, configuratedPath);
			mLoadedInput.push_back(newInputConfig);

			auto it = std::find_if(configList.cbegin(), configList.cend(), [&configuratedPath, &alreadyTaken](InputConfig* x)
			{
				return x->getSortDevicePath() == configuratedPath
					&& std::find(alreadyTaken.begin(), alreadyTaken.end(), x->getDeviceId()) == alreadyTaken.end();
			});
			
			if (it != configList.cend())
			{
				inputOptionList->addEx(configuratedName, configuratedPath, newInputConfig, true, false, false);
				alreadyTaken.push_back((*it)->getDeviceId());
				defaultInputConfig = newInputConfig;
			}
			else if (std::find_if(configList.cbegin(), configList.cend(), [&configuratedPath](InputConfig* x) { return x->getSortDevicePath() == configuratedPath; }) == configList.cend())
			{
				inputOptionList->addEx(configuratedName + " (" + _("NOT CONNECTED") + ")", configuratedPath, newInputConfig, true, false, false);
			}

			found = true;
		}

		// for each available and configured input
		for (auto config : configList)
		{
			if (defaultInputConfig != nullptr && defaultInputConfig->name == config->getDeviceName() && defaultInputConfig->guid == config->getDeviceGUIDString() && defaultInputConfig->path == config->getSortDevicePath())
				continue;

			// Prefix with the device index, like the non Windows branch does: two boards of the
			// same model, or the two halves of a 2-players arcade encoder, are otherwise shown
			// as two strictly identical lines and cannot be told apart.
			std::string displayName = "#" + std::to_string(config->getDeviceIndex()) + " " + config->getDeviceName();

			bool foundFromConfig = !configuratedPath.empty() ? config->getSortDevicePath() == configuratedPath : configuratedName == config->getDeviceName() && configuratedGuid == config->getDeviceGUIDString();
			int deviceID = config->getDeviceId();

			InputConfigInfo* newInputConfig = new InputConfigInfo(config->getDeviceName(), config->getDeviceGUIDString(), config->getSortDevicePath());
			mLoadedInput.push_back(newInputConfig);

			if (foundFromConfig && std::find(alreadyTaken.begin(), alreadyTaken.end(), deviceID) == alreadyTaken.end() && !found)
			{
				found = true;
				alreadyTaken.push_back(deviceID);

				LOG(LogWarning) << "adding entry for player" << player << " (selected): " << config->getDeviceName() << "  " << config->getDeviceGUIDString() << "  " << config->getDevicePath();
				inputOptionList->addEx(displayName, config->getDevicePath(), newInputConfig, true, false, false);
			}
			else
			{
				LOG(LogInfo) << "adding entry for player" << player << " (not selected): " << config->getDeviceName() << "  " << config->getDeviceGUIDString() << "  " << config->getDevicePath();
				inputOptionList->addEx(displayName, config->getDevicePath(), newInputConfig, false, false, false);
			}
		}

		if (!inputOptionList->hasSelection())
			inputOptionList->selectFirstItem();

		// Populate controllers list
		addWithLabel(label, inputOptionList);
	}
#else
	for (int player = 0; player < MAX_PLAYERS; player++)
	{
		std::string confName = Utils::String::format("INPUT P%iNAME", player + 1);
		std::string confGuid = Utils::String::format("INPUT P%iGUID", player + 1);
		std::string confPath = Utils::String::format("INPUT P%iPATH", player + 1);

		std::string label = Utils::String::format(gettext_playerid.c_str(), player + 1);

		auto inputOptionList = std::make_shared<OptionListComponent<InputConfigInfo*> >(mWindow, label, false);
		inputOptionList->add(_("default"), nullptr, false);
		options.push_back(inputOptionList);

		// Checking if a setting has been saved, else setting to default
		std::string configuratedName = Settings::getInstance()->getString(confName);
		std::string configuratedGuid = Settings::getInstance()->getString(confGuid);
		std::string configuratedPath = Settings::getInstance()->getString(confPath);

		bool found = false;

		// For each available and configured input
		for (auto config : configList)
		{
			std::string displayName = "#" + std::to_string(config->getDeviceIndex()) + " " + config->getDeviceName();
			bool foundFromConfig = !configuratedPath.empty() ? config->getSortDevicePath() == configuratedPath : configuratedName == config->getDeviceName() && configuratedGuid == config->getDeviceGUIDString();

			int deviceID = config->getDeviceId();

			InputConfigInfo* newInputConfig = new InputConfigInfo(config->getDeviceName(), config->getDeviceGUIDString(), config->getSortDevicePath());
			mLoadedInput.push_back(newInputConfig);

			if (foundFromConfig && std::find(alreadyTaken.begin(), alreadyTaken.end(), deviceID) == alreadyTaken.end() && !found)
			{
				found = true;
				alreadyTaken.push_back(deviceID);

				LOG(LogWarning) << "adding entry for player" << player << " (selected): " << config->getDeviceName() << "  " << config->getDeviceGUIDString() << "  " << config->getDevicePath();
				inputOptionList->add(displayName, newInputConfig, true);
			}
			else
			{
				LOG(LogInfo) << "adding entry for player" << player << " (not selected): " << config->getDeviceName() << "  " << config->getDeviceGUIDString() << "  " << config->getDevicePath();
				inputOptionList->add(displayName, newInputConfig, false);
			}
		}

		if (!inputOptionList->hasSelection())
			inputOptionList->selectFirstItem();

		// Populate controllers list
		addWithLabel(label, inputOptionList);
	}
#endif

	addSaveFunc([this, options, window]
	{
		bool changed = false;

		for (int player = 0; player < MAX_PLAYERS; player++)
		{
			std::string confName = Utils::String::format("INPUT P%iNAME", player + 1);
			std::string confGuid = Utils::String::format("INPUT P%iGUID", player + 1);
			std::string confPath = Utils::String::format("INPUT P%iPATH", player + 1);

			auto input = options.at(player);

			InputConfigInfo* selected = input->getSelected();
			if (selected == nullptr)
			{
				changed |= Settings::getInstance()->setString(confName, "DEFAULT");
				changed |= Settings::getInstance()->setString(confGuid, "");
				changed |= Settings::getInstance()->setString(confPath, "");
			}
			else if (input->changed())
			{
				LOG(LogInfo) << "Found the selected controller : " << input->getSelectedName() << ", " << selected->guid << ", " << selected->path;

				changed |= Settings::getInstance()->setString(confName, selected->name);
				changed |= Settings::getInstance()->setString(confGuid, selected->guid);
				changed |= Settings::getInstance()->setString(confPath, selected->path);
			}
		}

		if (changed)
			Settings::getInstance()->saveFile();

		// this is dependant of this configuration, thus update it
		InputManager::getInstance()->computeLastKnownPlayersDeviceIndexes();
	});
}

GuiControllersSettings::GuiControllersSettings(Window* wnd, int autoSel) : GuiSettings(wnd, controllers_settings_label.c_str())
{
	Window* window = mWindow;

	addGroup(_("SETTINGS"));

	// CONTROLLER CONFIGURATION
	addEntry(_("CONTROLLER MAPPING"), false, [window, this]
	{
		window->pushGui(new GuiMsgBox(window,
			_("YOU ARE GOING TO MAP A CONTROLLER. MAP BASED ON THE BUTTON'S POSITION, "
				"NOT ITS PHYSICAL LABEL. IF YOU DO NOT HAVE A SPECIAL BUTTON FOR HOTKEY, "
				"USE THE SELECT BUTTON. SKIP ALL BUTTONS/STICKS YOU DO NOT HAVE BY "
				"HOLDING ANY BUTTON. PRESS THE SOUTH BUTTON TO CONFIRM WHEN DONE."),
			_("OK"), [window, this] { window->pushGui(new GuiDetectDevice(window, false, [window, this] { Window* parent = window; setSave(false); delete this; openControllersSettings(parent); })); },
			_("CANCEL"), nullptr,
			GuiMsgBoxIcon::ICON_INFORMATION));
	});

	addGunSettings();

	addBluetoothSettings(autoSel);

	addNavigationSettings();

	addDisplaySettings(autoSel);

	onFinalize([this, window]
	{
		if (getVariable("reloadAll"))
		{
			ViewController::get()->reloadAll(window);
			window->closeSplashScreen();
		}
	});

#ifdef BATOCERA
	addBehaviorSettings();
	addLedSettings(autoSel);
#endif

	// (which controller is of each player is for the launcher to tell the emulators)
	if (!ApiSystem::hasLauncherSettings())
		return;

	addGroup(controllers_group_label);

	// The running game keeps the order it was launched with (Home mode), so it cannot be changed
	// until it is over. This has to stay the last group: nothing after it would be added.
	if (GameSession::isActive())
	{
		addEntry(_("NOT AVAILABLE WHILE A GAME IS RUNNING"));
		return;
	}

	addPlayerSettings();
}
// battery led mode levels: how many, from which battery level, colour and effect of each, and while charging
void GuiControllersSettings::openLEDBatteryLevels()
{
	struct Level
	{
		int from;
		std::string colour;
		std::string effect;
	};

	Window* window = mWindow;
	auto levels = std::make_shared<std::vector<Level>>();
	auto charging = std::make_shared<std::string>("PULSE");
	auto full = std::make_shared<std::string>("BLINK_00FF00");

	for (auto line : ApiSystem::getInstance()->getLEDBatteryProfile())
	{
		auto pair = Utils::String::split(line, '=');
		if (pair.size() != 2)
			continue;

		if (pair[0] == "charging")
			*charging = pair[1];
		else if (pair[0] == "full")
			*full = pair[1];
		else if (!pair[0].empty() && isdigit(pair[0][0]))
		{
			std::string colour = pair[1];
			std::string effect;
			if (Utils::String::startsWith(colour, "BLINK_") || Utils::String::startsWith(colour, "PULSE_"))
			{
				effect = colour.substr(0, 5);
				colour = colour.substr(6);
			}
			levels->push_back({ Utils::String::toInteger(pair[0]), colour, effect });
		}
	}

	if (levels->empty())
		levels->push_back({ 0, "00FF00", "" });

	// written to batocera.conf, which the led daemon reads every few seconds
	auto saveLevels = [levels, charging, full]
	{
		auto sorted = *levels;
		std::stable_sort(sorted.begin(), sorted.end(), [](const Level& a, const Level& b) { return a.from < b.from; });

		std::string value;
		for (auto level : sorted)
			value += (value.empty() ? "" : ",") + std::to_string(level.from) + ":" + (level.effect.empty() ? "" : level.effect + "_") + level.colour;

		SystemConf::getInstance()->set("led.battery.levels", value);
		SystemConf::getInstance()->set("led.battery.charging", *charging);
		SystemConf::getInstance()->set("led.battery.full", *full);
		SystemConf::getInstance()->saveSystemConf();
	};

	auto s = new GuiSettings(window, _("BATTERY LEVELS"));

	auto count = std::make_shared<OptionListComponent<int>>(window, _("NUMBER OF LEVELS"), false);
	for (int i = 1; i <= 8; i++)
		count->add(std::to_string(i), i, i == (int)levels->size());
	if (!count->hasSelection())
		count->selectFirstItem();
	s->addWithLabel(_("NUMBER OF LEVELS"), count);

	// the menu is rebuilt with the new number of levels
	count->setSelectedChangedCallback([this, window, s, levels, saveLevels](const int& n)
	{
		while ((int)levels->size() < n)
			levels->push_back({ std::min(levels->back().from + 10, 100), "00FF00", "" });
		levels->resize(n);
		saveLevels();

		window->postToUiThread([this, s]
		{
			s->setSave(false);
			delete s;
			openLEDBatteryLevels();
		});
	});

	for (size_t i = 0; i < levels->size(); i++)
	{
		auto& level = levels->at(i);
		s->addGroup(Utils::String::format(_("LEVEL %i").c_str(), (int)i + 1));

		if (i == 0)
			level.from = 0;
		else
		{
			auto from = std::make_shared<SliderComponent>(window, 1.f, 100.f, 1.f, "%");
			from->setValue(level.from);
			from->setOnValueChanged([levels, i](const float& value) { levels->at(i).from = (int)value; });
			s->addWithLabel(_("FROM BATTERY LEVEL"), from);
		}

		auto colour = std::make_shared<OptionListComponent<std::string>>(window, _("COLOR"), false);
		for (auto preset : ledColourPresets())
			colour->add(preset.first, preset.second, preset.second == level.colour);
		if (!colour->hasSelection())
			colour->add("#" + level.colour, level.colour, true);
		colour->setSelectedChangedCallback([levels, i](const std::string& value) { levels->at(i).colour = value; });
		s->addWithLabel(_("COLOR"), colour);

		auto effect = std::make_shared<OptionListComponent<std::string>>(window, _("EFFECT"), false);
		effect->addRange({ { _("FIXED"), "" }, { _("BLINK"), "BLINK" }, { _("PULSE"), "PULSE" } }, level.effect);
		effect->setSelectedChangedCallback([levels, i](const std::string& value) { levels->at(i).effect = value; });
		s->addWithLabel(_("EFFECT"), effect);
	}

	s->addGroup(_("CHARGER PLUGGED IN"));

	std::vector<std::pair<std::string, std::string>> plugged = {
		{ _("PULSE LEVEL COLOR"), "PULSE" },
		{ _("LEVEL COLOR"), "LEVEL" },
		{ _("GREEN"), "00FF00" },
		{ _("BLINKING GREEN"), "BLINK_00FF00" },
		{ _("PULSING GREEN"), "PULSE_00FF00" }
	};

	auto addPlugged = [s, window, plugged](const std::string& label, std::shared_ptr<std::string> value)
	{
		auto list = std::make_shared<OptionListComponent<std::string>>(window, label, false);
		for (auto option : plugged)
			list->add(option.first, option.second, option.second == *value);
		if (!list->hasSelection())
			list->add(*value, *value, true);
		list->setSelectedChangedCallback([value](const std::string& selected) { *value = selected; });
		s->addWithLabel(label, list);
	};
	addPlugged(_("WHILE CHARGING"), charging);
	addPlugged(_("WHEN FULL"), full);

	s->addEntry(_("RESET TO DEFAULT"), false, [this, window, s]
	{
		SystemConf::getInstance()->set("led.battery.levels", "");
		SystemConf::getInstance()->set("led.battery.charging", "");
		SystemConf::getInstance()->set("led.battery.full", "");
		SystemConf::getInstance()->saveSystemConf();

		window->postToUiThread([this, s]
		{
			s->setSave(false);
			delete s;
			openLEDBatteryLevels();
		});
	});

	s->addSaveFunc(saveLevels);

	// back in the led menu, redraw the bar
	s->onFinalize([this, window]
	{
		window->postToUiThread([this, window]
		{
			save();
			delete this;
			openControllersSettings(window, 3);
		});
	});

	window->pushGui(s);
}

void GuiControllersSettings::openControllersHotkeys()
{
	GuiSettings* s = new GuiSettings(mWindow, _("JOYSTICKS HOTKEYS"));

	std::vector<hotkeyInputDefinition> keys_labels = 
	{
	  { "b",        _("SOUTH") },
	  { "a",        _("EAST") },
	  { "x",        _("NORTH") },
	  { "y",        _("WEST") },
	  { "start",    _("START") },
	  { "select",   _("SELECT") },
	  { "up",       _("D-PAD UP") },
	  { "down",     _("D-PAD DOWN") },
	  { "left",     _("D-PAD LEFT") },
	  { "right",    _("D-PAD RIGHT") },
	  { "pageup",   _("LEFT SHOULDER") },
	  { "pagedown", _("RIGHT SHOULDER") },
	  { "l2",       _("LEFT TRIGGER") },
	  { "r2",       _("RIGHT TRIGGER") },
	  { "l3",       _("LEFT STICK PRESS") },
	  { "r3",       _("RIGHT STICK PRESS") }
	};

	const auto targets_labels = hotkeyTargetLabels();


	std::vector<Hotkey> hotkeys = ApiSystem::getInstance()->getJoysticksHotkeys();
	std::vector<std::string> hotkeys_values = ApiSystem::getInstance()->getJoysticksHotkeysValues();
	std::vector<std::shared_ptr<OptionListComponent<std::string>>> btns_elts;

	for (unsigned int i = 0; i < hotkeys.size(); i++) 
	{
		// find the label
		std::string label = _("HOTKEY") + " + " + hotkeys[i].button;
		for (unsigned int x = 0; x < keys_labels.size(); x++) 
		{
			if (keys_labels[x].code == hotkeys[i].button) 
			{
				label = _("HOTKEY") + " + " + keys_labels[x].name;
				break;
			}
		}

		auto btn = std::make_shared< OptionListComponent<std::string> >(mWindow, label, false);

		// build the default label
		std::string default_label = hotkeyTargetName(targets_labels, hotkeys[i].default_action);

		if (hotkeys[i].default_action == "")
			default_label = _("NONE");
		
		btn->add(_("DEFAULT") + " (" + default_label + ")", "default", hotkeys[i].default_action == hotkeys[i].action);
		btn->add(_("NONE"), "none", hotkeys[i].default_action != "" && hotkeys[i].action == "");

		// add known hotkeys
		for (unsigned int v = 0; v < hotkeys_values.size(); v++) 
		{
			// find the label
			const std::string xlabel = hotkeyTargetName(targets_labels, hotkeys_values[v]);
			btn->add(xlabel, hotkeys_values[v], hotkeys[i].action != "" && hotkeys[i].default_action != hotkeys[i].action && hotkeys[i].action == hotkeys_values[v]);
		}

		s->addWithLabel(label, btn);
		btns_elts.push_back(btn);
	}

	s->addSaveFunc([hotkeys, btns_elts] 
		{
		std::vector<Hotkey> vals;
		for (unsigned int h = 0; h < hotkeys.size(); h++) 
		{
			Hotkey k;
			k.button = hotkeys[h].button;
			k.action = btns_elts[h]->getSelected();
			vals.push_back(k);
		}
		ApiSystem::getInstance()->setJoysticksHotkeys(vals);

#ifdef BATOCERA
		// change the control center key for es too
		for (unsigned int h = 0; h < hotkeys.size(); h++) {
			if (btns_elts[h]->getSelected() == "controlcenter") {
				Settings::getInstance()->setString("HOTKEY_CONTROLCENTER", hotkeys[h].button);
				Settings::getInstance()->saveFile();
				break;
			}
		}
		//
#endif
		});

	mWindow->pushGui(s);
}

void GuiControllersSettings::openGlobalHotkeys()
{
	GuiSettings* s = new GuiSettings(mWindow, _("GLOBAL HOTKEYS"));
	initializeGlobalHotkeys(mWindow, s);

	mWindow->pushGui(s);
}

void GuiControllersSettings::openTrackballSpinners()
{
	GuiSettings* s = new GuiSettings(mWindow, _("TRACKBALLS AND SPINNERS"));
	initializeTrackballSpinners(mWindow, s);

	mWindow->pushGui(s);
}

void GuiControllersSettings::openKeyboardtopads()
{
	GuiSettings* s = new GuiSettings(mWindow, _("KEYBOARDTOPADS"), true);
	Window* window = mWindow;

	std::vector<Keyboardtopad> keyboardtopads = ApiSystem::getInstance()->getKeyboardtopads();

	if (keyboardtopads.size() == 0)
		s->addEntry(_("NO DEVICE FOUND (JAMMASD, IPAC...)"), false);
	else
	{
		for (unsigned int i = 0; i < keyboardtopads.size(); i++)
			s->addEntry(keyboardtopads[i].name, false, [this, keyboardtopads, i] { mWindow->pushGui(new GuiKeyboardtopads(mWindow, keyboardtopads[i])); });		
	}

	mWindow->pushGui(s);
}

void GuiControllersSettings::initializeGlobalHotkeys(Window* window, GuiSettings* s)
{
	std::vector<std::shared_ptr<OptionListComponent<std::string>>> elts;

	const auto targets_labels = hotkeyTargetLabels();

	s->save(); // save the current step to avoid loosing information, will do nothing the first time while there is no save function
	s->clear();
	s->addEntry(_("DECLARE A NEW GLOBAL HOTKEY"), false, [this, window, s] { declareGlobalHotkey(window, s); });

	std::vector<GlobalHotkey> hotkeys = ApiSystem::getInstance()->getGlobalHotkeys();
	std::vector<std::string> global_hotkeys_values = ApiSystem::getInstance()->getGlobalHotkeysValues();
	std::string current_device = "";

	for (unsigned int i = 0; i < hotkeys.size(); i++) 
	{
		if (current_device != hotkeys[i].device_fancy_name) 
		{
			current_device = hotkeys[i].device_fancy_name;
			s->addGroup(current_device);
		}

		auto elt = std::make_shared< OptionListComponent<std::string> >(mWindow, hotkeys[i].key, false);
		s->addWithLabel(hotkeys[i].key, elt);
		elts.push_back(elt);

		elt->add(_("NONE"), "none", hotkeys[i].action == "");

		// add known hotkeys
		for (unsigned int v = 0; v < global_hotkeys_values.size(); v++) 
		{
			// find the label
			const std::string xlabel = hotkeyTargetName(targets_labels, global_hotkeys_values[v]);
			elt->add(xlabel, global_hotkeys_values[v], hotkeys[i].action == global_hotkeys_values[v]);
		}
	}

	// reset the save function
	s->clearSaveFuncs();
	s->addSaveFunc([hotkeys, elts]
		{
			for (unsigned int h = 0; h < hotkeys.size(); h++)
			{
				if (elts[h]->getSelected() == "none") // save save time, we do cleaning of none values
					ApiSystem::getInstance()->removeGlobalHotkey(hotkeys[h].device_config, hotkeys[h].key);
				else if (elts[h]->changed())
					ApiSystem::getInstance()->setGlobalHotkey(hotkeys[h].device_config, hotkeys[h].key, elts[h]->getSelected());
			}
		});
}

void GuiControllersSettings::declareGlobalHotkey(Window* window, GuiSettings* s)
{
	window->pushGui(new GuiLoading<int>(window, _("YOU'VE 4 SECONDS TO PRESS EXACTLY 2 TIMES THE GLOBAL HOTKEY"), [this, window](auto gui)
		{
			std::vector<GlobalHotkey> res = ApiSystem::getInstance()->detectGlobalHotkeys();
			if (res.size() == 1)
				ApiSystem::getInstance()->setGlobalHotkey(res[0].device_config, res[0].key, "none");
			
			return res.size();
		}, [this, window, s](int ret)
		{
			if (ret == 1)
				initializeGlobalHotkeys(window, s);			
			else 
			{
				if (ret == 0)
					window->pushGui(new GuiMsgBox(window, _("NO GLOBAL HOTKEY DETECTED")));								
				else if (ret > 1)
					window->pushGui(new GuiMsgBox(window, _("MORE THAN ONE GLOBAL HOTKEY DETECTED")));				
			}
		}));
}

void GuiControllersSettings::initializeTrackballSpinners(Window* window, GuiSettings* s)
{
	std::vector<TrackballSpinner> trackballspinners = ApiSystem::getInstance()->getTrackballSpinners();

	s->clear();
	s->addEntry(_("DECLARE A NEW TRACKBALL"), false, [this, window, s] { declareTrackballSpinners(window, s, "trackball"); });
	s->addEntry(_("DECLARE A NEW SPINNER"), false, [this, window, s] { declareTrackballSpinners(window, s, "spinner"); });

	// trackballs
	bool group_trackball_set = false;
	for (unsigned int i = 0; i < trackballspinners.size(); i++) 
	{
	  if(trackballspinners[i].type == "trackball") {
	    if(group_trackball_set == false) {
	      group_trackball_set = true;
	      s->addGroup(_("TRACKBALLS"));
	    }
	    std::string key = trackballspinners[i].key;
	    std::string name;

	    if(trackballspinners[i].source == "user") {
	      name = trackballspinners[i].name + " - " + _("USER DEFINED");
	      s->addEntry(name, false, [this, window, s, key] { window->pushGui(new GuiMsgBox(window,
											      _("DO YOU WANT TO REMOVE THIS TRACKBALL"),
											      _("NO"), []{},
											      _("YES"), [this, window, s, key] {
												ApiSystem::getInstance()->removeTrackballSpinners(key);
												initializeTrackballSpinners(window, s);
											      })); });
	    } else {
	      name = trackballspinners[i].name;
	      s->addEntry(name, false);
	    }
	  }
	}

	// spinners
	bool group_spinner_set = false;
	for (unsigned int i = 0; i < trackballspinners.size(); i++) 
	{
	  if(trackballspinners[i].type == "spinner") {
	    if(group_spinner_set == false) {
	      group_spinner_set = true;
	      s->addGroup(_("SPINNERS"));
	    }
	    std::string key = trackballspinners[i].key;
	    std::string name;

	    if(trackballspinners[i].source == "user") {
	      name = trackballspinners[i].name + " - " + _("USER DEFINED");
	      s->addEntry(name, false, [this, window, s, key] { window->pushGui(new GuiMsgBox(window,
											      _("DO YOU WANT TO REMOVE THIS SPINNER"),
											      _("NO"), []{},
											      _("YES"), [this, window, s, key] {
												ApiSystem::getInstance()->removeTrackballSpinners(key);
												initializeTrackballSpinners(window, s);
											      })); });
	    } else {
	      name = trackballspinners[i].name;
	      s->addEntry(name, false);
	    }
	  }
	}
}

void GuiControllersSettings::declareTrackballSpinners(Window* window, GuiSettings* s, const std::string& type)
{
  window->pushGui(new GuiLoading<bool>(window, _("YOU'VE 8 SECONDS TO MOVE THE DEVICE AS MUCH AS POSSIBLE"), [this, window, type, s](auto gui)
		{
		  ApiSystem::getInstance()->detectTrackballSpinners(type);
		  initializeTrackballSpinners(window, s);
		  return true;
		}));
}

void GuiControllersSettings::openControllersSpecificSettings_sindengun()
{
	GuiSettings* s = new GuiSettings(mWindow, controllers_settings_label.c_str());

	std::string selectedBordersSize = SystemConf::getInstance()->get("controllers.guns.borderssize");
	auto borderssize_set = std::make_shared<OptionListComponent<std::string> >(mWindow, _("BORDER SIZE"), false);
	borderssize_set->add(_("AUTO"), "", "" == selectedBordersSize);
	borderssize_set->add(_("THIN"), "THIN", "THIN" == selectedBordersSize);
	borderssize_set->add(_("MEDIUM"), "MEDIUM", "MEDIUM" == selectedBordersSize);
	borderssize_set->add(_("BIG"), "BIG", "BIG" == selectedBordersSize);
	s->addOptionList(_("BORDER SIZE"), { { _("AUTO"), "auto" },{ _("THIN") , "thin" },{ _("MEDIUM"), "medium" },{ _("BIG"), "big" } }, "controllers.guns.borderssize", false);

	std::string selectedBordersMode = SystemConf::getInstance()->get("controllers.guns.bordersmode");
	auto bordersmode_set = std::make_shared<OptionListComponent<std::string> >(mWindow, _("BORDER MODE"), false);
	bordersmode_set->add(_("AUTO"), "", "" == selectedBordersMode);
	bordersmode_set->add(_("NORMAL"), "NORMAL", "NORMAL" == selectedBordersMode);
	bordersmode_set->add(_("IN GAME ONLY"), "INGAMEONLY", "INGAMEONLY" == selectedBordersMode);
	bordersmode_set->add(_("HIDDEN"), "HIDDEN", "HIDDEN" == selectedBordersMode);
	s->addOptionList(_("BORDER MODE"), { { _("AUTO"), "auto" },{ _("NORMAL") , "normal" },{ _("IN GAME ONLY"), "gameonly" },{ _("HIDDEN"), "hidden" } }, "controllers.guns.bordersmode", false);

	std::string selectedBordersColor = SystemConf::getInstance()->get("controllers.guns.borderscolor");
	auto borderscolor_set = std::make_shared<OptionListComponent<std::string> >(mWindow, _("BORDER COLOR"), false);
	borderscolor_set->add(_("AUTO"), "", "" == selectedBordersColor);
	borderscolor_set->add(_("WHITE"), "WHITE", "white" == selectedBordersColor);
	borderscolor_set->add(_("RED"), "RED", "red" == selectedBordersColor);
	borderscolor_set->add(_("GREEN"), "GREEN", "green" == selectedBordersColor);
	borderscolor_set->add(_("BLUE"), "BLUE", "blue" == selectedBordersColor);
	s->addOptionList(_("BORDER COLOR"), { { _("AUTO"), "auto" },{ _("WHITE") , "white" },{ _("RED") , "red" },{ _("GREEN"), "green" },{ _("BLUE"), "blue" } }, "controllers.guns.borderscolor", false);

#if BATOCERA
	std::string selectedBordersRatio = SystemConf::getInstance()->get("controllers.guns.bordersratio");
	auto bordersratio_set = std::make_shared<OptionListComponent<std::string> >(mWindow, _("BORDER RATIO"), false);
	bordersratio_set->add(_("AUTO"), "", "" == selectedBordersRatio);
	bordersratio_set->add("4:3", "4:3", "4:3" == selectedBordersRatio);
	s->addWithLabel(_("BORDER RATIO"), bordersratio_set);

	std::string selectedCameraContrast = SystemConf::getInstance()->get("controllers.guns.sinden.contrast");
	auto cameracontrast_set = std::make_shared<OptionListComponent<std::string> >(mWindow, _("CAMERA CONTRAST"), false);
	cameracontrast_set->add(_("AUTO"), "", "" == selectedCameraContrast);
	cameracontrast_set->add(_("Daytime/Bright Sunlight (40)"), "40", "40" == selectedCameraContrast);
	cameracontrast_set->add(_("Default (50)"), "50", "50" == selectedCameraContrast);
	cameracontrast_set->add(_("Dim Display/Evening (60)"), "60", "60" == selectedCameraContrast);
	s->addWithLabel(_("CAMERA CONTRAST"), cameracontrast_set);

	std::string selectedCameraBrightness = SystemConf::getInstance()->get("controllers.guns.sinden.brightness");
	auto camerabrightness_set = std::make_shared<OptionListComponent<std::string> >(mWindow, _("CAMERA BRIGHTNESS"), false);
	camerabrightness_set->add(_("AUTO"), "", "" == selectedCameraBrightness);
	camerabrightness_set->add(_("Daytime/Bright Sunlight (80)"), "80", "80" == selectedCameraBrightness);
	camerabrightness_set->add(_("Default (100)"), "100", "100" == selectedCameraBrightness);
	camerabrightness_set->add(_("Dim Display/Evening (120)"), "120", "120" == selectedCameraBrightness);
	s->addWithLabel(_("CAMERA BRIGHTNESS"), camerabrightness_set);

	std::string selectedCameraExposure = SystemConf::getInstance()->get("controllers.guns.sinden.exposure");
	auto cameraexposure_set = std::make_shared<OptionListComponent<std::string> >(mWindow, _("CAMERA EXPOSURE"), false);
	cameraexposure_set->add(_("AUTO"), "", "" == selectedCameraExposure);
	cameraexposure_set->add(_("Projector/CRT (-5)"), "-5", "-5" == selectedCameraExposure);
	cameraexposure_set->add(_("Projector/CRT (-6)"), "-6", "-6" == selectedCameraExposure);
	cameraexposure_set->add(_("Default (-7)"), "-7", "-7" == selectedCameraExposure);
	cameraexposure_set->add(_("Other (-8)"), "-8", "-8" == selectedCameraExposure);
	cameraexposure_set->add(_("Other (-9)"), "-9", "-9" == selectedCameraExposure);
	s->addWithLabel(_("CAMERA EXPOSURE"), cameraexposure_set);

	std::string baseMode = SystemConf::getInstance()->get("controllers.guns.recoil");
	auto sindenmode_choices = std::make_shared<OptionListComponent<std::string> >(mWindow, _("RECOIL"), false);
	sindenmode_choices->add(_("AUTO"), "auto", baseMode.empty() || baseMode == "auto");
	sindenmode_choices->add(_("DISABLED"), "disabled", baseMode == "disabled");
	sindenmode_choices->add(_("GUN"), "gun", baseMode == "gun");
	sindenmode_choices->add(_("MACHINE GUN"), "machinegun", baseMode == "machinegun");
	sindenmode_choices->add(_("QUIET GUN"), "gun-quiet", baseMode == "gun-quiet");
	sindenmode_choices->add(_("QUIET MACHINE GUN"), "machinegun-quiet", baseMode == "machinegun-quiet");
	s->addWithLabel(_("RECOIL"), sindenmode_choices);

	s->addSaveFunc([sindenmode_choices, bordersratio_set, cameracontrast_set, camerabrightness_set, cameraexposure_set] {
		if (sindenmode_choices->getSelected() != SystemConf::getInstance()->get("controllers.guns.recoil") ||
		        bordersratio_set->getSelected() != SystemConf::getInstance()->get("controllers.guns.bordersratio") ||
			cameracontrast_set->getSelected() != SystemConf::getInstance()->get("controllers.guns.sinden.contrast") ||
			camerabrightness_set->getSelected() != SystemConf::getInstance()->get("controllers.guns.sinden.brightness") ||
			cameraexposure_set->getSelected() != SystemConf::getInstance()->get("controllers.guns.sinden.exposure")
			) {
			SystemConf::getInstance()->set("controllers.guns.recoil", sindenmode_choices->getSelected());
			SystemConf::getInstance()->set("controllers.guns.bordersratio", bordersratio_set->getSelected());
			SystemConf::getInstance()->set("controllers.guns.sinden.contrast", cameracontrast_set->getSelected());
			SystemConf::getInstance()->set("controllers.guns.sinden.brightness", camerabrightness_set->getSelected());
			SystemConf::getInstance()->set("controllers.guns.sinden.exposure", cameraexposure_set->getSelected());
			SystemConf::getInstance()->saveSystemConf();
			ApiSystem::getInstance()->replugControllers_sindenguns();
		}
	});
#endif

	mWindow->pushGui(s);
}

void GuiControllersSettings::openControllersSpecificSettings_wiigun()
{
	GuiSettings* s = new GuiSettings(mWindow, controllers_settings_label.c_str());

	std::string baseMode = SystemConf::getInstance()->get("controllers.wiimote.mode");
	auto wiimode_choices = std::make_shared<OptionListComponent<std::string> >(mWindow, _("MODE"), false);
	wiimode_choices->add(_("AUTO"), "auto", baseMode.empty() || baseMode == "auto");
	wiimode_choices->add(_("GUN"), "gun", baseMode == "gun");
	wiimode_choices->add(_("JOYSTICK"), "joystick", baseMode == "joystick");
	s->addWithLabel(_("MODE"), wiimode_choices);
	s->addSaveFunc([wiimode_choices] {
		if (wiimode_choices->getSelected() != SystemConf::getInstance()->get("controllers.wiimote.mode")) {
			SystemConf::getInstance()->set("controllers.wiimote.mode", wiimode_choices->getSelected());
			SystemConf::getInstance()->saveSystemConf();
			ApiSystem::getInstance()->replugControllers_wiimotes();
		}
	});
	mWindow->pushGui(s);
}

void GuiControllersSettings::openControllersSpecificSettings_steamdeckgun()
{
	GuiSettings* s = new GuiSettings(mWindow, controllers_settings_label.c_str());

	std::string baseMode = SystemConf::getInstance()->get("controllers.steamdeckmouse.gun");
	auto mode_choices = std::make_shared<OptionListComponent<std::string> >(mWindow, _("MODE"), false);
	mode_choices->add(_("AUTO"), "auto", baseMode.empty() || baseMode == "auto");
	mode_choices->add(_("MOUSE ONLY"), "0", baseMode == "0");
	mode_choices->add(_("GUN"), "1", baseMode == "1");
	s->addWithLabel(_("MODE"), mode_choices);
	s->addSaveFunc([mode_choices] {
		if (mode_choices->getSelected() != SystemConf::getInstance()->get("controllers.steamdeckmouse.gun")) {
			SystemConf::getInstance()->set("controllers.steamdeckmouse.gun", mode_choices->getSelected());
			SystemConf::getInstance()->saveSystemConf();
			ApiSystem::getInstance()->replugControllers_steamdeckguns();
		}
	});

	std::string baseHand = SystemConf::getInstance()->get("controllers.steamdeckmouse.hand");
	auto hand_choices = std::make_shared<OptionListComponent<std::string> >(mWindow, _("HAND"), false);
	hand_choices->add(_("AUTO"), "auto", baseHand.empty() || baseHand == "auto");
	hand_choices->add(_("LEFT"), "left", baseHand == "left");
	hand_choices->add(_("RIGHT"), "right", baseHand == "right");
	s->addWithLabel(_("HAND"), hand_choices);
	s->addSaveFunc([hand_choices] {
		if (hand_choices->getSelected() != SystemConf::getInstance()->get("controllers.steamdeckmouse.hand")) {
			SystemConf::getInstance()->set("controllers.steamdeckmouse.hand", hand_choices->getSelected());
			SystemConf::getInstance()->saveSystemConf();
			ApiSystem::getInstance()->replugControllers_steamdeckguns();
		}
	});

	mWindow->pushGui(s);
}

void GuiControllersSettings::clearLoadedInput() 
{
	for (int i = 0; i < mLoadedInput.size(); i++) 
		delete mLoadedInput[i];

	mLoadedInput.clear();
}

GuiControllersSettings::~GuiControllersSettings() 
{
	clearLoadedInput();
}
