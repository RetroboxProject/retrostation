#include "tasks/SystemUpdate.h"

#include "GameSession.h"
#include "Log.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace
{
	// nx-debian's updater, where its polkit action expects it
	const char* const NXD_UPDATE = "/usr/bin/nxd-update";

	std::string environment(const char* name)
	{
		const char* value = getenv(name);
		return value == nullptr ? "" : value;
	}

	// A program of the PATH, or ""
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

	std::vector<std::string> configDirs()
	{
		const std::string system = environment("RETROBOX_SYSCONFDIR");

		std::string user = environment("XDG_CONFIG_HOME");
		if (user.empty() || user[0] != '/')
			user = environment("HOME") + "/.config";

		return { system.empty() ? "/etc/retrobox" : system, user + "/retrobox" };
	}

	// The retrobox.ini files of these directories, lowest priority first: each one's retrobox.ini,
	// then its drop-ins by name
	std::vector<std::string> iniFiles()
	{
		std::vector<std::string> files;
		for (const std::string& dir : configDirs())
		{
			files.push_back(dir + "/retrobox.ini");

			std::vector<std::string> dropins;
			for (const Utils::FileSystem::FileInfo& entry : Utils::FileSystem::getDirectoryFiles(dir + "/retrobox.ini.d"))
				if (!entry.directory && Utils::String::endsWith(entry.path, ".ini"))
					dropins.push_back(entry.path);

			std::sort(dropins.begin(), dropins.end());
			files.insert(files.end(), dropins.begin(), dropins.end());
		}

		return files;
	}

	// `system_settings` of the [core] section of an ini file, or ""
	std::string systemSettingsOf(const std::string& file)
	{
		std::ifstream stream(file);
		std::string line;
		bool core = false;
		std::string found;

		while (std::getline(stream, line))
		{
			line = Utils::String::trim(line);
			if (line.empty() || line[0] == ';' || line[0] == '#')
				continue;

			if (line[0] == '[')
			{
				core = Utils::String::toLower(line) == "[core]";
				continue;
			}

			const size_t equals = line.find('=');
			if (!core || equals == std::string::npos)
				continue;

			if (Utils::String::trim(line.substr(0, equals)) != "system_settings")
				continue;

			std::string value = Utils::String::trim(line.substr(equals + 1));
			if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
				value = value.substr(1, value.size() - 2);

			found = Utils::String::trim(value);
		}

		return found;
	}

	// The system settings program, if there is one
	std::string program()
	{
		std::string configured;
		for (const std::string& file : iniFiles())
		{
			const std::string value = systemSettingsOf(file);
			if (!value.empty())
				configured = value;
		}

		const std::string path = configured.empty() ? inPath("retrobox-system-settings") : configured;
		return !path.empty() && Utils::FileSystem::isRegularFile(path) ? path : "";
	}

	std::string quoted(const std::string& text)
	{
		return "'" + Utils::String::replace(text, "'", "'\\''") + "'";
	}
}

std::vector<std::string> SystemUpdate::command()
{
	// only the system sessions of Retrobox have an updater of their own
	if (!GameSession::isSupportedSession())
		return {};

	if (Utils::FileSystem::isRegularFile(NXD_UPDATE))
	{
		if (inPath("pkexec").empty())
		{
			LOG(LogInfo) << "SystemUpdate: nxd-update without pkexec: no system update";
			return {};
		}

		return { "pkexec", "--disable-internal-agent", NXD_UPDATE };
	}

	const std::string settings = program();
	if (settings.empty())
		return {};

	// the program says whether it can update here
	const std::string probe = quoted(settings) + " update available >/dev/null 2>&1 </dev/null";
	if (system(probe.c_str()) != 0)
	{
		LOG(LogInfo) << "SystemUpdate: " << settings << ": no system update here";
		return {};
	}

	return { settings, "update", "run" };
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
