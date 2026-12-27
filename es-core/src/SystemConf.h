#ifndef EMULATIONSTATION_ALL_SYSTEMCONF_H
#define EMULATIONSTATION_ALL_SYSTEMCONF_H


#include <string>
#include <map>
#include <mutex>
#include <set>
#include <shared_mutex>
#include <vector>

// The options of the games: the ones of all of them (global.<option>), of a system (psx.<option>) and of a game
// (psx["Game.m3u"].<option>). They are in games.ini, which the launcher reads too. What it is asked for that is not of the games
// (system.language, updates.type...) is in Settings.
class SystemConf
{
public:
	static SystemConf* getInstance();
	
	static bool getIncrementalSaveStates();
	static bool getIncrementalSaveStatesUseCurrentSlot();

    bool saveSystemConf();

    std::string get(const std::string &name);
	// retrobox: the value as stored, without resolving "auto" (system.language)
	std::string getStored(const std::string &name);
	std::vector<std::string> getKeysStartingWith(const std::string &prefix);
    bool set(const std::string &name, const std::string &value);

	// The system has another language now
	void systemLanguageChanged();

	bool getBool(const std::string &name, bool defaultValue = false);
	bool setBool(const std::string &name, bool value);

private:
	SystemConf();
	static SystemConf* sInstance;

	std::string mSystemLanguage; // (it is asked for often, and finding it out takes a moment)

	void takeOldOptions();

	std::map<std::string, std::string> mOptions;
	std::map<std::string, std::string> mDefaults; // without what is chosen in the menus: what the other files say
	std::set<std::string> mChanged; // since the last time that they were saved
	std::shared_mutex mLock; // of all of them, as in Settings
};


#endif //EMULATIONSTATION_ALL_SYSTEMCONF_H
