#include "components/BatteryIcons.h"

#include "resources/ResourceManager.h"

BatteryIcons BatteryIcons::defaults()
{
	return { ":/icons/retrobox-battery-charging.svg", ":/icons/retrobox-battery-full.svg", ":/icons/retrobox-battery-75.svg", ":/icons/retrobox-battery-50.svg", ":/icons/retrobox-battery-25.svg", ":/icons/retrobox-battery-empty.svg" };
}

void BatteryIcons::applyTheme(const ThemeData::ThemeElement* elem)
{
	const std::pair<const char*, std::string*> icons[] =
	{
		{ "incharge", &incharge }, { "full", &full }, { "at75", &at75 }, { "at50", &at50 }, { "at25", &at25 }, { "empty", &empty }
	};

	for (const auto& icon : icons)
		if (elem->has(icon.first) && ResourceManager::getInstance()->fileExists(elem->get<std::string>(icon.first)))
			*icon.second = elem->get<std::string>(icon.first);
}

const std::string& BatteryIcons::of(const Utils::Platform::BatteryInformation& battery) const
{
	if (battery.isCharging && !incharge.empty())
		return incharge;
	// each step ends halfway between what two icons draw: their bars fill 0, 20, 50, 70 and 100 %
	if (battery.level > 85 && !full.empty())
		return full;
	if (battery.level > 60 && !at75.empty())
		return at75;
	if (battery.level > 35 && !at50.empty())
		return at50;
	if (battery.level > 10 && !at25.empty())
		return at25;

	return empty;
}
