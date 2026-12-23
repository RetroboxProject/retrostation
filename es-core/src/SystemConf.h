#ifndef EMULATIONSTATION_ALL_SYSTEMCONF_H
#define EMULATIONSTATION_ALL_SYSTEMCONF_H


#include <string>
#include <map>
#include <mutex>
#include <set>
#include <shared_mutex>
#include <vector>

class SystemConf 
{
public:
	static SystemConf* getInstance();
	
	static bool getIncrementalSaveStates();
	static bool getIncrementalSaveStatesUseCurrentSlot();

    bool loadSystemConf();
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

	std::map<std::string, std::string> confMap;
	std::shared_mutex mLock; // of confMap, as in Settings
	std::set<std::string> changedConf;


	std::string mSystemConfFile;
	std::string mSystemConfFileTmp;
};


#endif //EMULATIONSTATION_ALL_SYSTEMCONF_H
