#pragma once

#include "components/BusyComponent.h"
#include "guis/GuiSettings.h"
#include <memory>
#include <unordered_set>
#include <vector>
#include <thread>
#include <atomic>

class HttpReq;
class FileData;

// from RetroArch network/netplay
#define NETPLAY_NICK_LEN         32
#define NETPLAY_HOST_STR_LEN     32
#define NETPLAY_HOST_LONGSTR_LEN 256
#define DISCOVERY_QUERY_MAGIC    0x52414E51 /* RANQ */
#define DISCOVERY_RESPONSE_MAGIC 0x52414E53 /* RANS */

struct ad_packet
{
	uint32_t header;
	int32_t  content_crc;
	int32_t  port;
	uint32_t has_password;
	char     nick[NETPLAY_NICK_LEN];
	char     frontend[NETPLAY_HOST_STR_LEN];
	char     core[NETPLAY_HOST_STR_LEN];
	char     core_version[NETPLAY_HOST_STR_LEN];
	char     retroarch_version[NETPLAY_HOST_STR_LEN];
	char     content[NETPLAY_HOST_LONGSTR_LEN];
	char     subsystem_name[NETPLAY_HOST_LONGSTR_LEN];
};

struct LobbyAppEntry
{
	FileData*   fileData;
	std::string username;
	std::string game_crc;
	std::string mitm_ip;
	std::string subsystem_name;
	std::string frontend;
	std::string created;
	std::string core_version;
	std::string ip;
	std::string updated;
	std::string country;
	int         host_method;
	bool		has_password;
	std::string game_name;
	bool		has_spectate_password;
	std::string core_name;
	int         mitm_port;
	std::string mitm_session;
	bool		fixed;
	std::string retroarch_version;
	int         port;

	bool		isCrcValid;
	bool		coreExists;
};


class GuiNetPlay : public GuiSettings
{
public:
	GuiNetPlay(Window* window);
	~GuiNetPlay();

	void update(int deltaTime) override;
	void render(const Transform4x4f &parentTrans) override;
	std::vector<HelpPrompt> getHelpPrompts() override;

private:
	void startRequest();
	void updateLobby(int deltaTime);
	
	bool populateFromJson(const std::string json);
	bool populateFromLan();

	bool populateList();

	void launchGame(LobbyAppEntry entry);
	void lanLobbyRequest();

	FileData* getFileData(const std::string& gameInfo, bool crc = true, const std::string& coreName = "");
	bool coreExists(FileData* file, std::string core_name);

	int								mLanLobbySocket;
	int								mLanLobbySocketTimeout;

	BusyComponent					mBusyAnim;

	std::unique_ptr<HttpReq>		mLobbyRequest;

	std::vector<LobbyAppEntry>		mLanEntries;
	std::vector<LobbyAppEntry>		mLobbyEntries;

	std::thread*					mPopulateThread;
	std::atomic<bool>				mThreadFinished;
};
