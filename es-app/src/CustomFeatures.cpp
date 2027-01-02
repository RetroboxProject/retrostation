#include "CustomFeatures.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"
#include "watchers/BatteryLevelWatcher.h"
#include "Log.h"
#include "Paths.h"
#include "SystemConf.h"

#include <pugixml.hpp>

bool CustomFeatures::FeaturesLoaded = false;

CustomFeatures CustomFeatures::GlobalFeatures;
CustomFeatures CustomFeatures::SharedFeatures;
std::map<std::string, EmulatorData> CustomFeatures::EmulatorFeatures;

EmulatorFeatures::Features operator|(EmulatorFeatures::Features a, EmulatorFeatures::Features b)
{
	return static_cast<EmulatorFeatures::Features>(static_cast<int>(a) | static_cast<int>(b));
}

EmulatorFeatures::Features operator&(EmulatorFeatures::Features a, EmulatorFeatures::Features b)
{
	return static_cast<EmulatorFeatures::Features>(static_cast<int>(a) & static_cast<int>(b));
}

EmulatorFeatures::Features EmulatorFeatures::parseFeatures(const std::string& features)
{
	struct Known
	{
		const char* name;
		Features feature;
		bool canBeShared = true; // a shared feature with the same name takes its place
	};

	static const Known KNOWN[] = {
		{ "autosave", autosave, false },
		{ "netplay", netplay, false },
		{ "cheevos", cheevos, false },
		{ "padtokeyboard", padTokeyboard, false },
		{ "joystick2pad", padTokeyboard, false },
		{ "ratio", ratio },
		{ "rewind", rewind },
		{ "smooth", smooth },
		{ "shaders", shaders },
		{ "videofilters", videofilters },
		{ "pixel_perfect", pixel_perfect },
		{ "decoration", decoration },
		{ "latency_reduction", latency_reduction },
		{ "game_translation", game_translation },
		{ "fullboot", fullboot },
		{ "emulated_wiimotes", emulated_wiimotes },
		{ "screen_layout", screen_layout },
		{ "internal_resolution", internal_resolution },
		{ "videomode", videomode },
		{ "colorization", colorization },
		{ "autocontrollers", autocontrollers },
	};

	Features found = none;
	for (const std::string& text : Utils::String::split(features, ','))
	{
		const std::string name = Utils::String::trim(text);
		for (const Known& known : KNOWN)
			if (name == known.name && !(known.canBeShared && CustomFeatures::SharedFeatures.hasFeature(name)))
				found = found | known.feature;
	}

	return found;
}

namespace
{
	// The entries of a list, which can be in a node of its own (<cores><core/></cores>) or not
	pugi::xml_node listOf(pugi::xml_node node, const char* name)
	{
		const pugi::xml_node list = node.child(name);
		return list ? list : node;
	}

	void readText(pugi::xml_node node, const char* name, std::string& value)
	{
		if (const pugi::xml_attribute attribute = node.attribute(name))
			value = attribute.value();
	}

	// Where an option is in the menu and what it needs: of its own, or to change the one of a shared feature
	void readPlace(pugi::xml_node node, CustomFeature& feature)
	{
		readText(node, "submenu", feature.submenu);
		readText(node, "preset", feature.preset);
		readText(node, "preset-parameters", feature.preset_parameters);
		readText(node, "group", feature.group);
		readText(node, "requires", feature.requiredSetting);
		feature.order = node.attribute("order").as_int(feature.order);
	}

	// The value of an option or of a choice: its name, if it does not say another
	std::string valueOf(pugi::xml_node node)
	{
		const pugi::xml_attribute value = node.attribute("value");
		return value ? value.value() : Utils::String::replace(node.attribute("name").value(), " ", "_");
	}

	const CustomFeature* findShared(pugi::xml_node node)
	{
		for (const char* key : { "name", "value" })
			if (const pugi::xml_attribute wanted = node.attribute(key))
				for (const CustomFeature& shared : CustomFeatures::SharedFeatures)
					if ((key == std::string("name") ? shared.name : shared.value) == wanted.value())
						return &shared;

		return nullptr;
	}

	CustomFeatures readOptions(pugi::xml_node node)
	{
		CustomFeatures options;
		for (const std::string& name : Utils::String::split(node.attribute("features").value(), ','))
			for (const CustomFeature& shared : CustomFeatures::SharedFeatures)
				if (shared.value == Utils::String::trim(name))
				{
					options.push_back(shared);
					break;
				}

		for (pugi::xml_node child : listOf(node, "features"))
		{
			const std::string tag = child.name();
			CustomFeature option;
			if (tag == "sharedFeature")
			{
				const CustomFeature* shared = findShared(child);
				if (shared == nullptr)
					continue;

				option = *shared;
			}
			else if (tag == "feature" && child.attribute("name"))
			{
				option.name = child.attribute("name").value();
				option.value = valueOf(child);
				option.description = child.attribute("description").value();
				for (pugi::xml_node choice : child.children("choice"))
					if (choice.attribute("name"))
						option.choices.push_back({ choice.attribute("name").value(), valueOf(choice) });
			}
			else
				continue;

			readPlace(child, option);
			if (tag == "sharedFeature" || !option.choices.empty() || !option.preset.empty())
				options.push_back(option);
		}

		return options;
	}

	// What an emulator, a core or a system in one of them has, added to what it had
	template<typename T>
	void readFeatures(pugi::xml_node node, T& data)
	{
		const CustomFeatures options = readOptions(node);
		data.features = data.features | EmulatorFeatures::parseFeatures(node.attribute("features").value());
		if (options.hasFeature("autosave"))
			data.features = data.features | EmulatorFeatures::autosave;

		data.customFeatures.insert(data.customFeatures.end(), options.cbegin(), options.cend());
	}

	// The one with that name, which is added if it is not there
	template<typename T>
	T& named(std::vector<T>& list, const std::string& name)
	{
		const auto found = std::find_if(list.begin(), list.end(), [&name](const T& item) { return item.name == name; });
		if (found != list.end())
			return *found;

		list.emplace_back();
		list.back().name = name;
		return list.back();
	}

	void readSystems(pugi::xml_node node, std::vector<SystemFeature>& systems)
	{
		for (pugi::xml_node system : listOf(node, "systems").children("system"))
			if (system.attribute("name"))
				readFeatures(system, named(systems, system.attribute("name").value()));
	}
}

bool CustomFeatures::loadEsFeaturesFile()
{
	EmulatorFeatures.clear();
	GlobalFeatures.clear();
	SharedFeatures.clear();
	FeaturesLoaded = false;

	std::string path = Paths::getUserEmulationStationPath() + "/es_features.cfg";
	if (!Utils::FileSystem::exists(path))
		path = Paths::getEmulationStationPath() + "/es_features.cfg";

	if (!Utils::FileSystem::exists(path))
		return false;

	pugi::xml_document doc;
	const pugi::xml_parse_result res = doc.load_file(WINSTRINGW(path).c_str());
	const pugi::xml_node root = doc.child("features");
	if (!res || !root)
	{
		LOG(LogError) << "The options of the emulators cannot be read (" << path << "): " << (res ? "there is no <features>" : res.description());
		return false;
	}

	// (these go first: the rest name them)
	SharedFeatures = readOptions(root.child("sharedFeatures"));
	GlobalFeatures = readOptions(root.child("globalFeatures"));
	GlobalFeatures.sort();

	for (pugi::xml_node node : root.children("emulator"))
	{
		if (!node.attribute("name"))
			continue;

		EmulatorData& emulator = EmulatorFeatures[node.attribute("name").value()];
		emulator.name = node.attribute("name").value();
		readFeatures(node, emulator);
		readSystems(node, emulator.systemFeatures);

		for (pugi::xml_node coreNode : listOf(node, "cores").children("core"))
			if (coreNode.attribute("name"))
			{
				CoreData& core = named(emulator.cores, coreNode.attribute("name").value());
				readFeatures(coreNode, core);
				readSystems(coreNode, core.systemFeatures);
			}
	}

	FeaturesLoaded = true;
	return true;
}

static const std::string REQUIRES_BATTERY = "battery";

bool CustomFeature::isAvailable() const
{
	if (requiredSetting == REQUIRES_BATTERY)
		return BatteryLevelWatcher::current().hasBattery;

	return requiredSetting.empty() || !SystemConf::getInstance()->get(requiredSetting).empty();
}

// with a required setting, only the choices it lists are offered
std::vector<CustomFeatureChoice> CustomFeature::availableChoices() const
{
	if (requiredSetting.empty() || requiredSetting == REQUIRES_BATTERY)
		return choices;

	auto supported = Utils::String::split(SystemConf::getInstance()->get(requiredSetting), ' ', true);

	std::vector<CustomFeatureChoice> ret;
	for (auto choice : choices)
		if (std::find(supported.cbegin(), supported.cend(), choice.value) != supported.cend())
			ret.push_back(choice);

	return ret;
}

void CustomFeatures::sort()
{
	// std::sort is not always keeping the original sequence, when elements equals. Use stable_sort
	std::stable_sort(begin(), end(), [](auto feat1, auto feat2) { return feat1.order < feat2.order; });
}

bool CustomFeatures::hasFeature(const std::string& name) const
{
	return any([name](auto x) { return x.value == name; });
}

bool CustomFeatures::hasGlobalFeature(const std::string& name) const
{
	return any([name](auto x) { return x.value == name || x.value == "global." + name; });
}
