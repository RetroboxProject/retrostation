#pragma once
#ifndef ES_APP_VIEWS_IMAGO_PALETTE_H
#define ES_APP_VIEWS_IMAGO_PALETTE_H

#include <string>

// The colors of the folders of the imago theme (tools/colors.yml, there), and black: the light and the dark stop of the gradient of each
struct ImagoColor
{
	const char* id;
	unsigned int light;
	unsigned int dark;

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
		{ "vivid-red",       0xF23030FF, 0xB01C24FF },
		{ "vivid-orange",    0xFF7A0DFF, 0xCC5200FF },
		{ "sun-yellow",      0xFCC60AFF, 0xE69000FF },
		{ "spring-green",    0x10D455FF, 0x0C9A3CFF },
		{ "aquamarine",      0x10C4A4FF, 0x08806CFF },
		{ "azure-blue",      0x1CC2F8FF, 0x0E90CFFF },
		{ "royal-blue",      0x1B4FB8FF, 0x12378AFF },
		{ "electric-violet", 0x7A3CF5FF, 0x5628BDFF },
		{ "neon-magenta",    0xD018F5FF, 0x9A10B5FF },
		{ "black",           0x2A2C32FF, 0x131418FF },
		{ "slate-gray",      0x565E68FF, 0x383E46FF },
		{ "dusk-blue",       0x2A6486FF, 0x1B4560FF },
		{ "silver",          0xBDC6CFFF, 0x8B9198FF },
		{ "white",           0xFFFFFFFF, 0xD3DAE2FF }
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

#endif // ES_APP_VIEWS_IMAGO_PALETTE_H
