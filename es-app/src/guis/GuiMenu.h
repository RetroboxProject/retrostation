#pragma once
#ifndef ES_APP_GUIS_GUI_MENU_H
#define ES_APP_GUIS_GUI_MENU_H

#include "components/MenuComponent.h"
#include "GuiComponent.h"
#include "guis/GuiSettings.h"
#include "components/OptionListComponent.h"
#include <SystemData.h>
#include "KeyboardMapping.h"
#include "guis/GuiSwitchLayout.h"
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

class GuiMenu : public GuiComponent
{
public:
        // hosted: the menu is the view of the main screen (MenuView), not a window over the views
        GuiMenu(Window* window, bool animate = true, bool hosted = false);
        ~GuiMenu();

        bool input(InputConfig* config, Input input) override;

        // The menu goes away: its settings that are open keep what was changed
        void suspend();

        // The menu is made again (what it offers changed): the same menu, new
        static void reopen(GuiMenu* menu, Window* window, bool animate = true);

        void render(const Transform4x4f& parentTrans) override;        
        std::vector<HelpPrompt> getHelpPrompts() override;      
        static void openQuitMenu_static(Window *window, bool quickAccessMenu = false, bool animate = true, bool withQuit = true);

        // The entries of the quick access menu, to add to another menu of Select
        static void addQuickAccessEntries(GuiSettings* s, Window* window, const std::function<void()>& reopen);

        static void popSystemConfigurationGui(Window* mWindow, SystemData *systemData);
        static void popGameConfigurationGui(Window* mWindow, FileData* fileData);

        static void openThemeConfiguration(Window* mWindow, GuiComponent* s, std::shared_ptr<OptionListComponent<std::string>> theme_set, const std::string systemTheme = "");

        static void updateGameLists(Window* window, bool confirm = true);
        static void editKeyboardMappings(Window *window, IKeyboardMapContainer* mapping, bool editable);

private:
        void addEntry(const std::string& name, bool add_arrow, const std::function<void()>& func, const std::string iconName = "");
        void addVersionInfo();
        void openCollectionSystemSettings();
        void openConfigInput(); 
        void openScraperSettings();
        void openScreensaverOptions();  
        void openSoundSettings();
	static void openMusicServiceSettings(Window* window, MusicService* service);
        void openUISettings();
        void openUpdatesSettings(bool selectTorrentService = false);
        
        void openSystemSettings();
        void addLanguageSettings(GuiSettings* s);
        void addKeyboardSettings(GuiSettings* s);
        void addTimezoneSettings(GuiSettings* s);
        void addGeneralSettings(GuiSettings* s);
        void addKodiAndRommSettings(GuiSettings* s);
        void addMobileConfigSettings(GuiSettings* s);
        void addBrightnessSettings(GuiSettings* s);
        void addDisplaySettings(GuiSettings* s);
        void addAudioSettings(GuiSettings* s);
        void addBootAndBiosSettings(GuiSettings* s);
        void addDeviceSettings(GuiSettings* s);
        void addStorageAndAdvancedSettings(GuiSettings* s);
        void openGamesSettings();       
        void openNetworkSettings(bool selectWifiEnable = false);        
#if !WIN32
        void openWifiNetworks(int cursorIndex = 0);
        void openWifiNetwork(const std::string& slot, const std::function<void()>& onClose);
#endif
        void openQuitMenu();
        void openSystemInformations();
        void openServicesSettings();
        void openMultiScreensSettings();
        void openDmdSettings();
        void openDeveloperSettings();
        void addDeveloperVideoSettings(GuiSettings* s);
        void addDeveloperToolSettings(GuiSettings* s);
        void addDeveloperDisplaySettings(GuiSettings* s);
        void addDeveloperDataSettings(GuiSettings* s);
        void addDeveloperInterfaceSettings(GuiSettings* s);
        void addDeveloperOptimizationSettings(GuiSettings* s);
        void openNetplaySettings(); 
        void openRetroachievementsSettings();
        void openMissingBiosSettings();
        void openFormatDriveSettings();
        void exitKidMode();

#ifdef BATOCERA
        void openUnmountDriveSettings();
#endif

        // windows
        void openEmulatorSettings();
        void openSystemEmulatorSettings(SystemData* system);

        static void openWifiSettings(Window* win, std::string title, std::string data, const std::function<void(std::string)>& onsave);

        MenuComponent mMenu;
        std::shared_ptr<TextComponent> mVersion;
        bool mHosted;
        void closeMenu(); // (the menu is closed: it goes away, or gives the main screen back)
        std::unique_ptr<SwitchLayout> mLayout; // (the menu like the one of the Switch, when it is on)

public:
        void update(int deltaTime) override;

private:

        static std::shared_ptr<OptionListComponent<std::string>> createRatioOptionList(Window *window, std::string configname);
        static std::shared_ptr<OptionListComponent<std::string>> createVideoResolutionModeOptionList(Window *window, std::string configname, std::string configoptname = "videomode", const std::string output = "");
	static void popSpecificConfigurationGui(Window* mWindow, std::string title, std::string configName, SystemData *systemData, FileData* fileData, bool selectCoreLine = false);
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
