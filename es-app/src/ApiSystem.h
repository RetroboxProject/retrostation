#ifndef API_SYSTEM
#define API_SYSTEM

#include <string>
#include <map>
#include "Window.h"
#include "components/BusyComponent.h"
#include "resources/TextureData.h"
#include "components/IExternalActivity.h"

struct BiosFile 
{
  std::string status;
  std::string md5;
  std::string path;
};

struct BiosSystem 
{
  std::string name;
  std::vector<BiosFile> bios;
};

struct BatoceraBezel
{
	std::string name;
	std::string url;
	std::string folderPath;
	bool isInstalled;
};

struct BatoceraTheme
{
	std::string name; 
	std::string url;  
	std::string author;
	std::string lastUpdate;
	int upToDate;
	int size;
	std::string image;
	
	bool isInstalled;
	bool isRecommended = false; // one of the fixed selection, not of the online catalog
};

struct BrightnessDevice {
  std::string path;
  std::string pathmax;
  int value;
};

struct PacmanPackage
{
	PacmanPackage()
	{
		download_size = 0;
		installed_size = 0;
	}

	std::string name;
	std::string repository;
	std::string available_version;
	std::string description;
	std::string url;

	std::string packager;
	std::string status;
	bool needUpdate = false;

	size_t download_size;
	size_t installed_size;

	std::string preview_url;

	std::string group;
	std::vector<std::string> licenses;	

	std::string arch;

	bool isInstalled() const { return status == "installed"; }
};

struct PadInfo
{
	int id;
	std::string name;
	std::string device;
	std::string status;
	std::string path;
	int battery;
};

struct Service
{
  std::string name;
  bool enabled;
};

struct Hotkey
{
  std::string button;
  std::string action;
  std::string default_action;
};

struct GlobalHotkey
{
  std::string device_fancy_name;
  std::string device_config;
  std::string key;
  std::string action;
};

struct TrackballSpinner
{
  std::string name;
  std::string type;
  std::string source;
  std::string key;
};

struct Keyboardtopad
{
  std::string name;
  std::string config;
  std::string device_path;
};

struct KeyboardtopadKey
{
  std::string name;
  std::string value;
};

struct KeyboardtopadDevice
{
  std::string name;
  std::string type;
  std::vector<KeyboardtopadKey> keys;
};

// Path of one of Retrobox' scripts (RETROBOX_ROOTDIR/bin, /opt/retrobox/bin by default)
std::string retroboxScript(const std::string& name);

class ApiSystem : public IPdfHandler, public IExternalActivity
{
public:
	enum LED_TYPE {
		LED_TYPE_NONE,
		LED_TYPE_UNIFIED,
		LED_TYPE_ADDRESSABLE
	};

	enum ScriptId : unsigned int
	{
		WIFI = 0,
		RETROACHIVEMENTS = 1,
		BLUETOOTH = 2,		
		RESOLUTION = 3,
		BIOSINFORMATION = 4,
		NETPLAY = 5,
		GAMESETTINGS = 7,
		DECORATIONS = 8,
		SHADERS = 9,
		DISKFORMAT = 10,
		OVERCLOCK = 11,
		PDFEXTRACTION = 12,
		BATOCERASTORE = 13,
		EVMAPY = 14,
		THEMESDOWNLOADER = 15,
		THEBEZELPROJECT = 16,
		PADSINFO = 17,
		BATOCERAPREGAMELISTSHOOK = 18,
		TIMEZONES = 19,
		BACKUP = 21,
		INSTALL = 22,
		SUPPORTFILE = 23,
		UPGRADE = 24,
		SUSPEND = 25,
		VERSIONINFO = 26,
		VIDEOFILTERS = 27,
		SERVICES = 28,
		READPLANEMODE = 29,
		WRITEPLANEMODE = 30,
		BACKGLASS = 31,
		NFC = 32,
		UPGRADEVIATORRENT = 33,
	};

	virtual bool isScriptingSupported(ScriptId script);

	// The settings of the emulators that es_features.cfg describes (per game, per system, the players of each controller) are
	// written to the files of the emulators by the launcher of Batocera/Retrobox. On Android there is no such launcher: they would
	// change nothing, so they are not offered.
	static bool hasLauncherSettings();

    static ApiSystem* getInstance();
	virtual void deinit() { };

    virtual unsigned long getFreeSpaceGB(std::string mountpoint);

    virtual std::string getFreeSpaceUserInfo();
    // Where the other disks that are mounted are, each once: "/" (when the games are not in it) and the ones of the user
    static std::vector<std::string> getOtherDisks();
    std::string getFreeSpaceInfo(const std::string mountpoint);

    bool isFreeSpaceLimit();

    virtual std::string getVersion(bool extra = false);
	virtual std::string getApplicationName();

    std::string getRootPassword();

    bool setOverscan(bool enable);

    bool setOverclock(std::string mode);

#ifdef BATOCERA
    bool areCpuMitigationsEnabled();
    bool setCpuMitigationsEnabled(bool enabled);
#endif

    virtual std::pair<std::string, int> updateSystem(const std::function<void(const std::string)>& func = nullptr, bool fromlocalmedia = false);

    std::pair<std::string, int> backupSystem(BusyComponent* ui, std::string device);
    std::pair<std::string, int> installSystem(const std::function<void(const std::string)>& func, std::string device, std::string architecture, std::string options = "");
    std::map<std::string, std::string> getInstallDiskInfo(const std::string& device);
    bool isInstallPowerConnected();
    std::pair<std::string, int> scrape(BusyComponent* ui);

    virtual bool ping();
    virtual bool canUpdate(std::vector<std::string>& output);
    virtual bool canLocalUpdate(); // update from a local media
    virtual bool canArchitectureUpdate(std::string& architecture); // allow to upgrade architectures
	virtual void setReadyFlag(bool ready = true);
	virtual bool isReadyFlagSet();

    virtual bool torrentIsReadyForUpdate();
    virtual std::string torrentStatus();
    virtual std::pair<std::string, int> torrentUpdateSystem(const std::function<void(const std::string)>& func = nullptr);


    // The file manager of the sessions of Retrobox (retrobox-files): F1 opens it over the frontend, in the folder of the user's data
    static bool hasFileManager();
    static void launchFileManager();

    // Gets a list of drives that are safe to unmount.
    // Returns a vector of strings, each formatted as "DisplayName:MountPath"
    std::vector<std::string> getEjectableDrives();

    // Executes the eject command for a given mount path.
    bool ejectDrive(const std::string& mountPath);

	// Merges the specific drive mount path into the ROMs pool
    bool mergeDrive(const std::string& mountPath);

    // Prepares the specific device with partition the given filesystem
    bool prepareDrive(const std::string& device, const std::string& fsType);

	// Ignores a drive from future format requests if used by other OS'
	bool ignoreDevicePermanently(const std::string& deviceId);

#if !WIN32
	bool enableWifi(std::string ssid, std::string key, std::string country);
#else
	bool enableWifi(std::string ssid, std::string key);
#endif
#if !WIN32
	bool configureWifi();
	bool connectWifi(const std::string& ssid);
#endif
    bool disableWifi();

	virtual std::string getIpAddress();

	// BlueTooth methods
	virtual bool enableBluetooth();
	virtual bool disableBluetooth();
	virtual void startBluetoothLiveDevices(const std::function<void(const std::string)>& func);
	virtual void stopBluetoothLiveDevices();
	virtual bool pairBluetoothDevice(const std::string& deviceName);
	virtual bool connectBluetoothDevice(const std::string& deviceName);
	virtual bool disconnectBluetoothDevice(const std::string& deviceName);
	virtual bool removeBluetoothDevice(const std::string& deviceName);
	virtual bool forgetBluetoothControllers();
	virtual std::vector<std::string> getPairedBluetoothDeviceList();	
    virtual bool scanNewBluetooth(const std::function<void(const std::string)>& func = nullptr); // Obsolete

    std::vector<std::string> getAvailableBackupDevices();
    std::vector<std::string> getAvailableInstallDevices();
    std::vector<std::string> getAvailableInstallArchitectures();
    std::vector<std::string> getAvailableOverclocking();
    std::vector<BiosSystem> getBiosInformations(const std::string system = "");
    virtual std::vector<std::string> getVideoModes(const std::string output = "");
#ifdef BATOCERA
    bool isHdrSupported();
    bool isVrrSupported();
    std::vector<std::string> getGpus();
    std::vector<std::string> getBatteryChargeModes();
    void setBatteryChargeMode(const std::string& mode);
#endif
	std::vector<std::string> getCustomRunners();

	virtual std::vector<std::string> getAvailableStorageDevices();
	virtual std::vector<std::string> getSystemInformations();

    bool generateSupportFile();

    std::string getCurrentStorage();

    bool setStorage(std::string basic_string);

	bool setButtonColorGameForce(std::string basic_string);

	bool setPowerLedGameForce(std::string basic_string);    

	bool setButtonColorR36Ultra(const std::string& basic_string);

	bool setPowerLedR36(const std::string& basic_string);

    /* video output */
    std::vector<std::string> getAvailableVideoOutputDevices();

	// Themes
	virtual std::vector<BatoceraTheme> getBatoceraThemesList(); // the recommended ones, then the online catalog
	virtual bool isThemeInstalled(const std::string& themeName, const std::string& url);
	virtual std::pair<std::string,int> installBatoceraTheme(std::string thname, const std::function<void(const std::string)>& func = nullptr);
	virtual std::pair<std::string, int> uninstallBatoceraBezel(std::string bezelsystem, const std::function<void(const std::string)>& func = nullptr);

    virtual std::vector<BatoceraBezel> getBatoceraBezelsList();
	virtual std::pair<std::string,int> installBatoceraBezel(std::string bezelsystem, const std::function<void(const std::string)>& func = nullptr);
	virtual std::pair<std::string,int> uninstallBatoceraTheme(std::string bezelsystem, const std::function<void(const std::string)>& func = nullptr);

	virtual std::string getCRC32(const std::string fileName, bool fromZipContents = true);
	virtual std::string getMD5(const std::string fileName, bool fromZipContents = true);

	virtual bool unzipFile(const std::string fileName, const std::string destFolder = "", const std::function<bool(const std::string)>& shouldExtract = nullptr);

	virtual int getPdfPageCount(const std::string& fileName);
	virtual std::vector<std::string> extractPdfImages(const std::string& fileName, int pageIndex = -1, int pageCount = 1, int quality = 0);

	virtual std::string getRunningArchitecture();
	virtual std::string getRunningBoard();

	std::vector<PacmanPackage> getBatoceraStorePackages(std::vector<std::string>* errors = nullptr);
	std::pair<std::string, int> installBatoceraStorePackage(std::string name, const std::function<void(const std::string)>& func = nullptr);
	std::pair<std::string, int> uninstallBatoceraStorePackage(std::string name, const std::function<void(const std::string)>& func = nullptr);
	void updateBatoceraStorePackageList();
	void refreshBatoceraStorePackageList();

	void callBatoceraPreGameListsHook();

	bool	getBrightness(std::vector<BrightnessDevice>& value);
	void	setBrightness(BrightnessDevice value);

	// LED RGB sliders
	bool getLED(int& red, int& green, int& blue);
	void getLEDColours(int& red, int& green, int& blue);
	void setLEDColours(int red, int green, int blue);

	// LED Enabled?
	bool isLEDEnabled();
	void setLEDEnabled(bool enabled);

	// LED Brightness
	bool getLEDBrightness(int& value);
	void setLEDBrightness(int value);

	bool isLEDMonochrome();

	// LED Mode
	void setLEDMode(const std::string& mode);
	std::vector<std::string> getLEDBatteryProfile();

	std::vector<std::string> getWifiNetworks(bool scan = false);
	std::string getConnectedWifiSsid();

#ifdef __ANDROID__
	// Runs what downloads an app and hands it to Android ("android-update", "android-install"). The code is the one of AndroidBridge::run
	std::pair<std::string, int> installApk(const std::string& command, const std::string& name, const std::function<void(const std::string)>& func);
#endif

	bool downloadFile(const std::string url, const std::string fileName, const std::string label = "", const std::function<void(const std::string)>& func = nullptr);
	
	// Formating
	std::vector<std::string> getFormatDiskList();
	std::vector<std::string> getFormatFileSystems();
	int formatDisk(const std::string disk, const std::string format, const std::function<void(const std::string)>& func = nullptr);


	virtual std::vector<std::string> getRetroachievementsSoundsList();
	virtual std::vector<std::string> getVideoFilterList(const std::string& systemName, const std::string& emulator, const std::string& core);
	virtual std::vector<std::string> getShaderList(const std::string& systemName, const std::string& emulator, const std::string& core);
	virtual std::string getSevenZipCommand();

	virtual std::vector<std::string> getTimezones();
	virtual std::string getCurrentTimezone();

	// retrobox: console mode's time zone and keyboard layout (the system settings program)
	bool hasConsoleSettings();
	std::string getRetroboxSystemCommand();
	// both return the last output line (the reason, when it fails) and the exit status
	std::pair<std::string, int> setSystemTimezone(const std::string& tz);
	std::string getSystemClockMode(); // "auto" (from the internet), "manual", "fixed" (it can only be manual) or nothing if it cannot be set
	std::pair<std::string, int> setSystemClockAutomatic(bool automatic);
	std::pair<std::string, int> setSystemClock(const std::string& date, const std::string& time); // YYYY-MM-DD and HH:MM:SS (or "": the one it has)
	std::pair<std::string, int> setSystemKeyboard(const std::string& layout, const std::string& variant);
	// retrobox: console mode's language (the system's locale): the languages the system
	// has a locale for (es_ES...), the current one (en_US when none) and setting it
	std::vector<std::string> getSystemLanguages();
	std::string getSystemLanguage();
	std::pair<std::string, int> setSystemLanguage(const std::string& language);
	// retrobox: whether it was installed with its installer, which can update it
	bool hasRetroboxInstaller();
	// retrobox: the updates. In console mode they are of all of the machine (see retrobox-update --pending; without refresh it is
	// what it knew today); on a desktop, Retrobox's. What is pending (false if it could not be asked), and the command that updates
	// (none when it cannot)
	bool getPendingPackages(std::vector<std::string>& pending, bool refresh);
	std::vector<std::string> getUpdateCommand();
	// retrobox: whether the updates bring the pre-releases too. On a console the machine knows it (Retrobox's apt repository of the
	// pre-releases is there or not); elsewhere it is a setting
	bool allowsPrereleases();
	std::pair<std::string, int> allowPrereleases(bool allow);
	// retrobox: console mode's main screen and its resolution (the system settings program's
	// "display"): whether the session's outputs can be read and set, putting a choice on it (an
	// output and a mode, "auto" for either) and starting the session over
	bool hasConsoleDisplaySettings();
	std::pair<std::string, int> setSystemDisplay(const std::string& output, const std::string& mode);
	std::pair<std::string, int> restartSession();
	// retrobox: a new main screen or mode is only on trial: what it is ("<output> <mode>", empty
	// when nothing waits for an answer), keeping it, and going back to the one kept before.
	// Without an answer the system settings program does the last by itself after a while
	std::string getPendingSystemDisplay();
	std::pair<std::string, int> confirmSystemDisplay();
	std::pair<std::string, int> revertSystemDisplay();
	// retrobox: XDP's DNS over TLS (a drop-in of systemd-resolved), toggled from the
	// network settings through retrobox-xdp-dns (retrobox-console-settings):
	// 1 on, 0 off, -1 when this machine has no retrobox-xdp-dns
	int getXdpDnsState();
	std::pair<std::string, int> setXdpDns(bool enable);

	virtual std::vector<PadInfo> getPadsInfo();
	virtual std::string getHostsName();
	virtual bool emuKill();
	virtual void suspend();

  	virtual void replugControllers_sindenguns();
	virtual void replugControllers_wiimotes();
	virtual void replugControllers_steamdeckguns();

	virtual bool isPlaneMode();
	virtual bool setPlaneMode(bool enable);
	virtual bool isReadPlaneModeSupported();

	virtual std::vector<Service> getServices();
	virtual bool enableService(std::string name, bool enable);

  	virtual std::vector<Hotkey> getJoysticksHotkeys();
        virtual std::vector<std::string> getJoysticksHotkeysValues();
        virtual void setJoysticksHotkeys(const std::vector<Hotkey>& hotkeys);

      	virtual std::vector<GlobalHotkey> detectGlobalHotkeys();
      	virtual std::vector<std::string> getGlobalHotkeysValues();
    	virtual std::vector<GlobalHotkey> getGlobalHotkeys();
      	virtual void removeGlobalHotkey(const std::string& config, const std::string& key);
    	virtual void setGlobalHotkey(const std::string& config, const std::string& key, const std::string& action);

    	virtual void detectTrackballSpinners(const std::string& type);
    	virtual std::vector<TrackballSpinner> getTrackballSpinners();
    	virtual void removeTrackballSpinners(const std::string& key);

      	virtual std::vector<Keyboardtopad> getKeyboardtopads();
      	virtual std::vector<KeyboardtopadDevice> getKeyboardtopadDevices(std::string config);
      	virtual std::vector<KeyboardtopadKey> getKeyboardtopadKeyValues();
      	virtual std::string detectEvKey(const std::string& device_path);
      	virtual void saveKeyboardtopads(Keyboardtopad ktp, const std::vector<KeyboardtopadDevice>& ktp_devices);

	virtual std::vector<std::string> backglassThemes();
	virtual void restartBackglass();

	virtual bool nfc_is_available();
	virtual bool nfc_write(const std::string& game);

protected:
	ApiSystem();

	virtual bool executeScript(const std::string command);  
	virtual std::pair<std::string, int> executeScript(const std::string command, const std::function<void(const std::string)>& func);
	virtual std::vector<std::string> executeEnumerationScript(const std::string command);
	virtual bool downloadGitRepository(const std::string& url, const std::string& branch, const std::string& fileName, const std::string& label, const std::function<void(const std::string)>& func, int64_t defaultDownloadSize = 0);
	virtual std::string getGitRepositoryDefaultBranch(const std::string& url);
		
	virtual std::string getUpdateUrl();
	virtual std::string getThemesUrl();

    static ApiSystem* instance;

    void launchExternalWindow_before(Window *window);
    void launchExternalWindow_after(Window *window);

private:
	static LED_TYPE mSystemLedType;
};

#endif
