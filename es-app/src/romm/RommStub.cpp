// Stand-in for the RomM integration, built with -DNO_ROMM=ON (Android).
//
// It is never active: no game comes from a server, and there is nothing to synchronize, download or ask.

#include "guis/GuiRommDownload.h"
#include "guis/GuiRommSaves.h"
#include "romm/RommBios.h"
#include "romm/RommCatalog.h"
#include "romm/RommDownloader.h"
#include "romm/RommMediaCache.h"
#include "romm/RommPlaySessions.h"
#include "romm/RommSaves.h"
#include "romm/RommSync.h"
#include "romm/RommWork.h"

namespace Romm
{
	bool RommCatalog::sActive = false;
	void RommCatalog::prepare(pugi::xml_node&) {}
	bool RommCatalog::hasGamesFor(const std::string&) { return false; }
	void RommCatalog::inject(SystemData*, std::unordered_map<std::string, FileData*>&, bool) {}

	void RommSync::start(Window*) {}
	void RommSync::stop() {}

	void RommPlaySessions::record(const std::string&, time_t, time_t) {}
	void RommPlaySessions::stop() {}

	bool RommSaves::prepare(FileData*, SaveJob&) { return false; }
	bool RommSaves::isHardcoreSession(FileData*) { return false; }
	void RommSaves::recoverAsync(Window*) {}
	void RommSaves::markChecked(const std::string&) {}
	bool RommSaves::consumeChecked(const std::string&) { return false; }

	bool shouldCheckBiosAtLaunch(FileData*) { return false; }
	void setGameRunning(bool) {}
	void onGameShown(FileData*) {}
	void stopOnDemand() {}
	void onGameDeleting(FileData*) {}
	bool onGameDeleted(FileData*) { return false; }
}

void GuiRommDownload::downloadThenRun(Window*, FileData*, const std::function<void()>&) {}
void GuiRommDownload::checkBiosThenRun(Window*, FileData*, const std::function<void()>&) {}

void GuiRommSaves::checkThenRun(Window*, FileData*, const std::function<void()>&) {}
bool GuiRommSaves::syncBeforeChoice(Window*, FileData*, const std::function<void()>&) { return false; }
void GuiRommSaves::afterGame(Window*, FileData*, bool) {}
bool GuiRommSaves::confirmHardcore(Window*, FileData*, const std::function<void()>&) { return false; }
