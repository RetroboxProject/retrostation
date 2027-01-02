#include "RomsFolder.h"

#include "LocaleES.h"
#include "Log.h"
#include "Paths.h"
#include "Settings.h"
#include "SystemPicker.h"
#include "Window.h"
#include "guis/GuiMsgBox.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"
#include "views/ViewController.h"

#include <pugixml.hpp>

#include <vector>

#ifdef __ANDROID__
#include "AndroidApps.h"
#include "AndroidEmulators.h"
#include "platform/android/AndroidBridge.h"
#include "systems/SystemsConfig.h"
#include "systems/SystemsConfigFiles.h"
#else
#include "systems/Catalog.h"
#include "systems/Definitions.h"
#endif

namespace
{
	const char* const SETTING = "RomsFolder";
#ifndef __ANDROID__
	const char* const ROMS_PLACEHOLDER = "%ROMS%"; // in the paths of the catalog
#endif

	std::string withoutTrailingSlash(std::string path)
	{
		while (path.size() > 1 && (path.back() == '/' || path.back() == '\\'))
			path.pop_back();
		return path;
	}

#ifdef __ANDROID__
	// The list of systems of Android: the consoles of SystemsConfigFiles, with who can play them here, the default one first, and
	// the games started by AndroidEmulators
	void addConsoles(pugi::xml_node list, const std::string& roms)
	{
		const SystemsConfig::Config& config = SystemsConfigFiles::config();

		auto text = [](pugi::xml_node parent, const char* name, const std::string& value)
		{
			if (!value.empty())
				parent.append_child(name).text().set(value.c_str());
		};

		for (const SystemsConfig::Console& console : config.consoles)
		{
			pugi::xml_node system = list.append_child("system");

			text(system, "name", console.name);
			text(system, "path", roms + "/" + console.name);
			text(system, "command", AndroidEmulators::command());
			text(system, "fullname", console.fullName);
			text(system, "manufacturer", console.manufacturer);
			text(system, "release", console.release > 0 ? std::to_string(console.release) : "");
			text(system, "hardware", console.type);
			text(system, "extension", Utils::String::join(console.extensions, " "));
			text(system, "platform", console.platform);
			text(system, "theme", console.theme);

			// (what was grouped with a console that is not in the list any more stays by itself)
			if (!console.group.empty() && config.findConsole(console.group) != nullptr)
				text(system, "group", console.group);

			// (the one of the console first: it is the one that is used when nothing was chosen, and the first that
			// remains when the chosen one cannot be started. There is no core: the libretro cores are one emulator each)
			pugi::xml_node emulators = system.append_child("emulators");

			std::vector<std::string> order;
			order.push_back(console.preferred());

			for (const std::string& emulator : console.emulators)
				if (emulator != console.preferred())
					order.push_back(emulator);

			for (const std::string& emulator : order)
				emulators.append_child("emulator").append_attribute("name").set_value(emulator.c_str());
		}
	}

	// The system of the apps that are marked as games: one small file for each (see AndroidApps::mark), started like the
	// games of the emulators (AndroidEmulators::launch knows these). It is not one of the consoles: what it
	// has is what the person marked, and there is nothing to configure about it.
	void addMarkedApps(pugi::xml_node list, const std::string& roms)
	{
		pugi::xml_node system = list.append_child("system");

		auto set = [&system](const char* name, const std::string& value)
		{
			system.append_child(name).text().set(value.c_str());
		};

		set("name", AndroidApps::markedSystemName());
		set("path", roms + "/" + AndroidApps::markedSystemName());
		set("command", AndroidEmulators::command());
		set("fullname", "Android apps");
		set("manufacturer", "Google");
		set("release", "2008");
		set("hardware", "computer");
		set("extension", ".androidapp");
		set("platform", "android"); // (the one of ScreenScraper: 63)
		set("theme", AndroidApps::markedSystemName());

		Utils::FileSystem::createDirectory(roms + "/" + AndroidApps::markedSystemName());
	}
#else
	// A system says what it changes. With a command of its own, that is what plays it, whoever did it before
	void change(pugi::xml_node system, pugi::xml_node changes)
	{
		if (changes.child("command"))
			system.remove_child("emulators");

		for (pugi::xml_node field : changes.children())
		{
			system.remove_child(field.name());
			if (!field.text().empty())
				system.append_copy(field);
		}
	}

	// The one of a desktop: the systems of the catalog that are played on it, and the ones of the user
	void addCatalog(pugi::xml_document& doc, const std::string& roms)
	{
		const std::string text = Catalog::text();
		doc.load_buffer(text.data(), text.size());
		pugi::xml_node list = doc.child("systemList");

		// (the ones that are only of Android have nothing that starts them here, unless the user says it)
		for (pugi::xml_node system : list.children("system"))
			if (!system.child("emulators"))
				system.remove_child("command");

		std::vector<std::string> warnings;
		for (const Definitions::File& file : Definitions::files(Paths::getDataPath() + "/systems"))
		{
			pugi::xml_document own;
			const pugi::xml_node changes = Definitions::read(file, "system", own, warnings);
			if (!changes)
				continue;

			pugi::xml_node system = list.find_child([&file](pugi::xml_node node) { return file.name == node.child("name").text().get(); });
			if (Definitions::isDeleted(changes))
			{
				list.remove_child(system);
				continue;
			}

			if (!system)
			{
				system = list.append_child("system");
				system.append_child("path").text().set((std::string(ROMS_PLACEHOLDER) + "/" + file.name).c_str());
			}

			change(system, changes);
			if (!system.child("command"))
				warnings.push_back(file.path + ": it is left out: it has no command");
		}

		for (const std::string& warning : warnings)
			LOG(LogWarning) << "Systems: " << warning;

		std::vector<pugi::xml_node> others;
		for (pugi::xml_node system : list.children("system"))
		{
			if (!system.child("command"))
				others.push_back(system);

			std::string path = system.child("path").text().get();
			for (const auto& folder : { std::make_pair(ROMS_PLACEHOLDER, roms), std::make_pair("{roms}", roms), std::make_pair("{data}", Paths::getDataPath()) })
				path = Utils::String::replace(path, folder.first, folder.second);
			system.child("path").text().set(path.c_str());
		}

		for (pugi::xml_node system : others)
			list.remove_child(system);
	}
#endif

	// Last step: the folder is the one to use
	void setFolder(const std::string& folder, const std::function<void()>& onChosen)
	{
		Settings::getInstance()->setString(SETTING, withoutTrailingSlash(folder));
		Settings::getInstance()->saveFile();

		onChosen();
	}

	void confirm(Window* window, const std::string& folder)
	{
		const std::string text = _("THE FOLDER OF THE ROMS WILL BE:") + "\n" + folder + "\n\n" +
			_("The games will be loaded again. Continue?");

		window->pushGui(new GuiMsgBox(window, text, _("YES"), [window, folder] { setFolder(folder, [window] { ViewController::reloadAllGames(window); }); }, _("NO"), nullptr));
	}
}

namespace RomsFolder
{
	bool available()
	{
		return !Paths::isRetrobox(); // (Retrobox has its own)
	}

	std::string current()
	{
		return Settings::getInstance()->getString(SETTING);
	}

	void build(pugi::xml_document& doc)
	{
		const std::string roms = current();
#ifdef __ANDROID__
		pugi::xml_node list = doc.append_child("systemList");
		addConsoles(list, roms);
		addMarkedApps(list, roms);
#else
		addCatalog(doc, roms);
#endif
	}

	void choose(Window* window, const std::function<void()>& onChosen)
	{
		SystemPicker::folder(window, _("ROMS FOLDER"), current(), [window, onChosen](const std::string& folder)
		{
			if (onChosen != nullptr)
				setFolder(folder, onChosen);
			else
				confirm(window, folder);
		});
	}
}
