#pragma once

#ifndef ES_CUSTOMFEATURES_H
#define ES_CUSTOMFEATURES_H

#include <algorithm>
#include <memory>
#include <string>
#include <vector>
#include <map>

#include "utils/VectorEx.h"

struct CustomFeatureChoice
{
	std::string name;
	std::string value;
};

struct CustomFeature
{
	std::string name;
	std::string value;
	std::string description;
	std::string submenu;
	std::string preset;
	std::string preset_parameters;

	std::string group;
	int order = 0;

	// batocera.conf key written by the system when the feature is supported
	std::string requiredSetting;

	std::vector<CustomFeatureChoice> choices;

	bool isAvailable() const;
	std::vector<CustomFeatureChoice> availableChoices() const;
};

struct EmulatorData;

class CustomFeatures : public VectorEx<CustomFeature>
{
public:
	// Reads es_features.cfg: the options that the games of each emulator have in the menu, which Retrobox makes from its
	// emulator_defs. False when there is none that can be used
	static bool loadEsFeaturesFile();

	static bool FeaturesLoaded;

	static CustomFeatures SharedFeatures;
	static CustomFeatures GlobalFeatures;

	static std::map<std::string, EmulatorData> EmulatorFeatures;

public:
	void sort();

	bool hasFeature(const std::string& name) const;
	bool hasGlobalFeature(const std::string& name) const;
};

class EmulatorFeatures
{
public:
	enum Features
	{
		none = 0,
		ratio = 1,
		rewind = 2,
		smooth = 4,
		shaders = 8,
		pixel_perfect = 16,
		decoration = 32,
		latency_reduction = 64,
		game_translation = 128,
		autosave = 256,
		netplay = 512,
		fullboot = 1024,
		emulated_wiimotes = 2048,
		screen_layout = 4096,
		internal_resolution = 8192,
		videomode = 16384,
		colorization = 32768,
		padTokeyboard = 65536,
		cheevos = 131072,
		autocontrollers = 262144,
		videofilters = 524288,

		all = 0x0FFFFFFF
	};

	static Features parseFeatures(const std::string& features);
};

EmulatorFeatures::Features operator|(EmulatorFeatures::Features a, EmulatorFeatures::Features b);
EmulatorFeatures::Features operator&(EmulatorFeatures::Features a, EmulatorFeatures::Features b);

struct SystemFeature
{
	std::string name;
	EmulatorFeatures::Features features = EmulatorFeatures::Features::none;
	CustomFeatures customFeatures;
};

struct CoreData
{
	std::string name;
	bool netplay = false;
	bool isDefault = false;
	
	std::string customCommandLine;
	CustomFeatures customFeatures;
	std::vector<std::string> incompatibleExtensions;

	EmulatorFeatures::Features features = EmulatorFeatures::Features::none;

	std::vector<SystemFeature> systemFeatures;
};

struct EmulatorData
{
	std::string name;	
	std::vector<CoreData> cores;

	std::string customCommandLine;
	CustomFeatures customFeatures;
	std::vector<std::string> incompatibleExtensions;

	EmulatorFeatures::Features features = EmulatorFeatures::Features::none;

	std::vector<SystemFeature> systemFeatures;
};

#endif // ES_CUSTOMFEATURES_H
