#pragma once
#ifndef ES_CORE_COMPONENTS_BATTERY_ICONS_H
#define ES_CORE_COMPONENTS_BATTERY_ICONS_H

#include "ThemeData.h"
#include "utils/Platform.h"

#include <string>

// The icons of the battery and which one is for each charge, whoever draws it
struct BatteryIcons
{
	std::string incharge;
	std::string full;
	std::string at75;
	std::string at50;
	std::string at25;
	std::string empty;

	// The ones of the frontend (resources/battery)
	static BatteryIcons defaults();

	// Takes the ones that a theme has
	void applyTheme(const ThemeData::ThemeElement* elem);

	// The next one with less charge stands in for one that is not there
	const std::string& of(const Utils::Platform::BatteryInformation& battery) const;
};

#endif // ES_CORE_COMPONENTS_BATTERY_ICONS_H
