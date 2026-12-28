#pragma once
#ifndef ES_APP_VIEWS_PALETTE_H
#define ES_APP_VIEWS_PALETTE_H

#include <functional>
#include <string>

// All the colors of the frontend that are not of the theme are here

inline unsigned int withAlpha(unsigned int rgba, unsigned int alpha)
{
	return (rgba & 0xFFFFFF00) | (alpha & 0xFF);
}

// A color that has a tone for the light schemes and another one for the dark ones
struct SchemeColor
{
	unsigned int light;
	unsigned int dark;

	unsigned int of(bool lightScheme) const { return lightScheme ? light : dark; }
};

namespace Palette
{
	constexpr SchemeColor BACKGROUND { 0xE6E9EEFF, 0x0A0D14FF };    // of Home, with a touch of blue
	constexpr SchemeColor SHAPES_MIDDLE { 0x5C7CB010, 0x7C9CD820 }; // of the drawing over it: in the middle of the screen,
	constexpr SchemeColor SHAPES_SIDE { 0x5C7CB01C, 0x7C9CD812 };   // and at its sides
	constexpr SchemeColor DISC { 0xFCFCFED8, 0x2A2B32D8 };          // the circles of the dock

	constexpr SchemeColor STATUS { 0x2E2E2EFF, 0xF0F0F0FF };        // the indicators and the help
	constexpr SchemeColor PAD_ACTIVE { 0x2563D8FF, 0x8DB4FFFF };    // the indicator of a controller, with a button pressed
	constexpr SchemeColor PAD_HOTKEY { 0xC83C3CFF, 0xFF9B9BFF };    // and with the hotkey

	constexpr unsigned int NIGHT = 0x101010FF;                      // what is behind a picture, the tags over one, and a terminal
	constexpr unsigned int CHALK = 0xE8E8E8FF;                      // the text of a terminal,
	constexpr unsigned int BLUE = 0x4C78E8FF;                       // its blue, and its bright one: the usual ones can
	constexpr unsigned int BRIGHT_BLUE = 0x7C9CFFFF;                // hardly be read over it
}

// The colors of the folders of the imago theme (tools/colors.yml, there), and black: the light and the dark stop of the gradient of
// each, and the tone that it has as an icon or a line over a dark surface, where all of them have about the same lightness
struct ImagoColor
{
	const char* id;
	unsigned int light;
	unsigned int dark;
	unsigned int bright;

	// As an icon or a line, over a light surface or a dark one
	unsigned int ink(bool overLight) const { return overLight ? dark : bright; }

	// Halfway between the two
	unsigned int middle() const
	{
		unsigned int color = 0xFF;
		for (int shift = 24; shift >= 8; shift -= 8)
			color |= (((light >> shift & 0xFF) + (dark >> shift & 0xFF)) / 2) << shift;
		return color;
	}
};

inline const ImagoColor* imagoColors(int& count)
{
	static const ImagoColor COLORS[] = {
		{ "vivid-red",       0xF23030FF, 0xB01C24FF, 0xFB6061FF },
		{ "vivid-orange",    0xFF7A0DFF, 0xCC5200FF, 0xFD9330FF },
		{ "sun-yellow",      0xFCC60AFF, 0xE69000FF, 0xF6B915FF },
		{ "spring-green",    0x10D455FF, 0x0C9A3CFF, 0x4CC76CFF },
		{ "aquamarine",      0x10C4A4FF, 0x08806CFF, 0x30C8ABFF },
		{ "azure-blue",      0x1CC2F8FF, 0x0E90CFFF, 0x36BDF2FF },
		{ "royal-blue",      0x1B4FB8FF, 0x12378AFF, 0x5BA3FEFF },
		{ "electric-violet", 0x7A3CF5FF, 0x5628BDFF, 0xA685FEFF },
		{ "neon-magenta",    0xD018F5FF, 0x9A10B5FF, 0xDE72ECFF },
		{ "black",           0x2A2C32FF, 0x131418FF, 0x83868EFF },
		{ "slate-gray",      0x565E68FF, 0x383E46FF, 0x94A0AEFF },
		{ "dusk-blue",       0x2A6486FF, 0x1B4560FF, 0x63A7D3FF },
		{ "silver",          0xBDC6CFFF, 0x8B9198FF, 0xBDC6CFFF },
		{ "white",           0xFFFFFFFF, 0xD3DAE2FF, 0xFFFFFFFF }
	};

	count = (int)(sizeof(COLORS) / sizeof(COLORS[0]));
	return COLORS;
}

// The place of a color in the list, -1 when the id is not one of them. Two ids that imago no longer has may still be in
// the settings and the tiles of a user: they are the ones that took their place
inline int imagoColorIndex(const std::string& id)
{
	const std::string current = id == "amber-yellow" ? "sun-yellow" : id == "navy-blue" ? "royal-blue" : id;

	int count = 0;
	const ImagoColor* colors = imagoColors(count);
	for (int i = 0; i < count; i++)
		if (current == colors[i].id)
			return i;

	return -1;
}

// null when the id is not one of them
inline const ImagoColor* imagoColor(const std::string& id)
{
	int count = 0;
	const int index = imagoColorIndex(id);
	return index < 0 ? nullptr : &imagoColors(count)[index];
}

// One of the vivid colors (the first ones), always the same for the same key
inline const ImagoColor& imagoColorFor(const std::string& key)
{
	static const int VIVID = 9;
	int count = 0;
	return imagoColors(count)[std::hash<std::string>{}(key) % VIVID];
}

#endif // ES_APP_VIEWS_PALETTE_H
