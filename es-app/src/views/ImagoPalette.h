#pragma once
#ifndef ES_APP_VIEWS_IMAGO_PALETTE_H
#define ES_APP_VIEWS_IMAGO_PALETTE_H

#include <string>

// The twelve colors of the folders of the imago theme: the light and the dark stop of the gradient of each
struct ImagoColor
{
	const char* id;
	const char* label;
	unsigned int light;
	unsigned int dark;
};

inline const ImagoColor* imagoColors(int& count)
{
	static const ImagoColor COLORS[] = {
		{ "vivid-red",       "VIVID RED",       0xFF2626FF, 0xBF1F1FFF },
		{ "vivid-orange",    "VIVID ORANGE",    0xFF8019FF, 0xC06113FF },
		{ "amber-yellow",    "AMBER YELLOW",    0xFCC10DFF, 0xBC900DFF },
		{ "spring-green",    "SPRING GREEN",    0x12E45DFF, 0x10AB47FF },
		{ "azure-blue",      "AZURE BLUE",      0x0F99FFFF, 0x0D73BFFF },
		{ "royal-blue",      "ROYAL BLUE",      0x0F71FFFF, 0x0D56BFFF },
		{ "navy-blue",       "NAVY BLUE",       0x295295FF, 0x224071FF },
		{ "electric-violet", "ELECTRIC VIOLET", 0x7532FEFF, 0x5828BEFF },
		{ "neon-magenta",    "NEON MAGENTA",    0xD612FFFF, 0xA20FC1FF },
		{ "slate-gray",      "SLATE GRAY",      0x647684FF, 0x4C5965FF },
		{ "dusk-blue",       "DUSK BLUE",       0x435F7CFF, 0x354A5DFF },
		{ "silver",          "SILVER",          0xBEC9D4FF, 0x8F969FFF }
	};

	count = (int)(sizeof(COLORS) / sizeof(COLORS[0]));
	return COLORS;
}

// null when the id is not one of them
inline const ImagoColor* imagoColor(const std::string& id)
{
	int count = 0;
	const ImagoColor* colors = imagoColors(count);
	for (int i = 0; i < count; i++)
		if (id == colors[i].id)
			return &colors[i];

	return nullptr;
}

#endif // ES_APP_VIEWS_IMAGO_PALETTE_H
