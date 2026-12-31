#pragma once
#ifndef ES_APP_GUIS_GUI_MENU_H
#define ES_APP_GUIS_GUI_MENU_H

#include "components/MenuComponent.h"
#include "GuiComponent.h"
#include "guis/GuiSettings.h"
#include "components/OptionListComponent.h"
#include <SystemData.h>
#include "KeyboardMapping.h"
#include "utils/VectorEx.h"

class MusicService;

struct DecorationSetInfo
{
        DecorationSetInfo() {}
        DecorationSetInfo(const std::string _name, const std::string _path, const std::string _imageUrl)
        {
                name = _name; path = _path; imageUrl = _imageUrl;
        }

        std::string name;
        std::string path;
        std::string imageUrl;
};

class GuiMenu : public PageView
{
public:
        GuiMenu(Window* window, bool animate = true, bool hosted = false);
        void suspend();
        // Makes the main menu again: `menu`, or the page that ViewController has when it is null
        static void reopen(GuiMenu* menu, Window* window);
        ~GuiMenu();

        bool input(InputConfig* config, Input input) override;

        std::vector<HelpPrompt> getHelpPrompts() override;      
        // Turning the machine off, and leaving the program: each has its entry. On a console (the sessions of
        // retrobox-console-settings) there is only the first one, and on a desktop only the second
        static bool offersPower();
        static void openPowerMenu(Window* window); // (where it is not offered, it asks whether to quit)
        static void confirmQuit(Window* window);

        // The way to Home from the options of the other screens: the last of them, apart from the rest
        static void addHomeEntry(MenuComponent& menu, Window* window);

        // The quick access: the song that plays and the screensaver, in the options of the first screen
        static void addQuickAccessEntries(GuiSettings* s, Window* window, const std::function<void()>& reopen);

        static void popSystemConfigurationGui(Window* mWindow, SystemData *systemData, const std::function<void()>& onEmulatorChanged = nullptr);
        static void popGameConfigurationGui(Window* mWindow, FileData* fileData);

        static void openThemeConfiguration(Window* mWindow, GuiComponent* s, std::shared_ptr<OptionListComponent<std::string>> theme_set, SystemData* system = nullptr);

        static void updateGameLists(Window* window, bool confirm = true);

        // The date and the time of the machine, and its time zone
        static void openDateSettings(Window* window, bool withTimezone = true, int cursor = 0);

        // The rows of the lists of what the machine can be set to (null: there is nothing to choose, and no row)
        static std::shared_ptr<OptionListComponent<std::string>> addSystemLanguages(Window* window, GuiSettings* s, const std::string& current);
        static std::shared_ptr<OptionListComponent<std::string>> addTimezones(Window* window, GuiSettings* s, const std::string& icon = "", bool setCursorHere = false);

        // The language of the machine, for the sessions that start from then on: `done` is not called when it could not be set
        static void setSystemLanguage(Window* window, const std::string& language, const std::function<void()>& done);
        // The session starts over. When it cannot, it calls `failed` and says why
        static void restartSession(Window* window, const std::function<void()>& failed = nullptr);

        static void editKeyboardMappings(Window *window, IKeyboardMapContainer* mapping, bool editable);

private:
        void addEntry(const std::string& name, bool add_arrow, const std::function<void()>& func, const std::string iconName = "");
        void addVersionInfo();
        void openCollectionSystemSettings();
        static void openAccountsSettings(Window* window, bool onRomm = false);
        void openGamesMaintenance();
        void openIconsSettings(GuiSettings* parent);
        void openScraperSettings();
        void openSoundSettings();
	static void openMusicServiceSettings(Window* window, MusicService* service);
        void openUISettings();
        void addMenuSettings(GuiSettings* s);
        void addIndicatorSettings(GuiSettings* s);
        void addHomeSettings(GuiSettings* s);
        void addLibrarySettings(GuiSettings* s);
        void openUpdatesSettings(bool selectTorrentService = false);
        
        void openGeneralSettings();
        void openSystemSettings();
        void addLanguageSettings(GuiSettings* s);
        void addSystemLanguageSettings(GuiSettings* s);
        static void openKeyboardSettings(Window* window);
        static void askForReboot(Window* window);
        void addGeneralSettings(GuiSettings* s);
        void addKodiSettings(GuiSettings* s);
        void addBrightnessSettings(GuiSettings* s);
        void addDisplaySettings(GuiSettings* s);
        void addSystemSoundSettings(GuiSettings* s, bool icons);
        void addBootAndBiosSettings(GuiSettings* s);
        void addDeviceSettings(GuiSettings* s);
        void addStorageAndAdvancedSettings(GuiSettings* s);
        void openGamesSettings();
        void openEmulatorsSettings();
        void openNetworkSettings(bool selectWifiEnable = false);        
#if !WIN32
        void openWifiNetworks(int cursorIndex = 0);
        void openWifiNetwork(const std::string& slot, const std::function<void()>& onClose);
#endif
        void openSystemInformations();
        void openServicesSettings();
        void openMultiScreensSettings();
        void openDmdSettings();
        void openDeveloperSettings();
        void addDeveloperVideoSettings(GuiSettings* s);
        void addDeveloperToolSettings(GuiSettings* s);
        void addDeveloperDataSettings(GuiSettings* s);
        void addDeveloperInterfaceSettings(GuiSettings* s);
        void addDeveloperOptimizationSettings(GuiSettings* s);
        void openMissingBiosSettings();
        void openFormatDriveSettings();
        void exitKidMode();

#ifdef BATOCERA
        void openUnmountDriveSettings();
#endif

        // windows

        static void openWifiSettings(Window* win, std::string title, std::string data, const std::function<void(std::string)>& onsave);

        MenuComponent mMenu;
        bool mHosted;
        void back() override { closeMenu(); }
        void closeMenu();
        GuiMenu* ownMenu() { return mHosted ? nullptr : this; } // (see reopen: the page goes away with its view)
        std::shared_ptr<TextComponent> mVersion;

        static std::shared_ptr<OptionListComponent<std::string>> createRatioOptionList(Window *window, std::string configname);
        static std::shared_ptr<OptionListComponent<std::string>> createVideoResolutionModeOptionList(Window *window, std::string configname, std::string configoptname = "videomode", const std::string output = "");
	static void popSpecificConfigurationGui(Window* mWindow, std::string title, std::string configName, SystemData *systemData, FileData* fileData, const std::function<void()>& onEmulatorChanged = nullptr);
	static void addEmulatorVideoOptions(Window* mWindow, GuiSettings* systemConfiguration, const std::string& configName, SystemData* systemData, const std::string& currentEmulator, const std::string& currentCore, const CustomFeatures& customFeatures);
	static void addEmulatorDecorationOptions(Window* mWindow, GuiSettings* systemConfiguration, const std::string& configName, SystemData* systemData, const std::string& currentEmulator, const std::string& currentCore);
	static void addEmulatorColorOptions(Window* mWindow, GuiSettings* systemConfiguration, const std::string& configName, SystemData* systemData, const std::string& currentEmulator, const std::string& currentCore);
	static void addEmulatorSystemOptions(Window* mWindow, GuiSettings* systemConfiguration, const std::string& configName, SystemData* systemData, const std::string& currentEmulator, const std::string& currentCore);
	static void addEmulatorControlOptions(Window* mWindow, GuiSettings* systemConfiguration, const std::string& configName, SystemData* systemData, FileData* fileData, const std::string& currentEmulator, const std::string& currentCore, const CustomFeatures& customFeatures);

	static void openLatencyReductionConfiguration(Window* mWindow, std::string configName);

	static void addDecorationSetOptionListComponent(Window* window, GuiSettings* parentWindow, const std::vector<DecorationSetInfo>& sets, const std::string& configName = "global");
	static void createDecorationItemTemplate(Window* window, std::vector<DecorationSetInfo> sets, std::string data, ComponentListRow& row);

	static void addFeatureItem(Window* window, GuiSettings* settings, const CustomFeature& feat, const std::string& configName, const std::string& system, const std::string& emulator, const std::string& core);
	static void addFeatures(const VectorEx<CustomFeature>& features, Window* window, GuiSettings* settings, const std::string& configName, const std::string& system, const std::string& emulator, const std::string& core, const std::string& defaultGroupName = "", bool addDefaultGroupOnlyIfNotFirst = false);

	bool checkNetwork();

	static void saveSubsetSettings();
	static void loadSubsetSettings(const std::string themeName);

public:
	static std::vector<DecorationSetInfo> getDecorationsSets(SystemData* system = nullptr);

	virtual bool hitTest(int x, int y, Transform4x4f& parentTransform, std::vector<GuiComponent*>* pResult = nullptr) override;
	virtual bool onMouseClick(int button, bool pressed, int x, int y);
};

#endif // ES_APP_GUIS_GUI_MENU_H
