#include "tasks/SystemUpdate.h"

#include "GameSession.h"
#include "Log.h"
#include "utils/FileSystemUtil.h"

#include <cstdlib>
#include <sstream>

namespace
{
	const char* const NXD_UPDATE = "/usr/bin/nxd-update";

	std::string environment(const char* name)
	{
		const char* value = getenv(name);
		return value == nullptr ? "" : value;
	}

	std::string inPath(const std::string& name)
	{
		std::stringstream paths(environment("PATH"));
		std::string dir;
		while (std::getline(paths, dir, ':'))
		{
			if (dir.empty())
				continue;

			const std::string candidate = dir + "/" + name;
			if (Utils::FileSystem::isRegularFile(candidate))
				return candidate;
		}
		return "";
	}
}

std::vector<std::string> SystemUpdate::command(bool allowPrereleases)
{
	// The updater is only offered in Retrobox's system sessions, never on an ordinary Linux desktop.
	if (!GameSession::isSupportedSession())
		return {};

	std::vector<std::string> result;
	if (Utils::FileSystem::isRegularFile(NXD_UPDATE))
	{
		if (inPath("pkexec").empty())
		{
			LOG(LogInfo) << "SystemUpdate: nxd-update without pkexec: no system update";
			return {};
		}
		result = { "pkexec", "--disable-internal-agent", NXD_UPDATE };
	}
	else
	{
		const std::string updater = inPath("retrobox-update");
		if (updater.empty())
			return {};
		result = { updater };
	}

	if (allowPrereleases)
		result.push_back("--allow-prereleases");
	return result;
}

std::string SystemUpdate::logFile()
{
	std::string state = environment("RETROBOX_STATEDIR");
	if (state.empty())
	{
		std::string base = environment("XDG_STATE_HOME");
		if (base.empty())
			base = environment("HOME") + "/.local/state";
		state = base + "/retrobox";
	}
	return state + "/logs/update.log";
}
