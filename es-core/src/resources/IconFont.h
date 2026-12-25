#pragma once
#ifndef ES_CORE_RESOURCES_ICON_FONT_H
#define ES_CORE_RESOURCES_ICON_FONT_H

#include <string>

// The icons of the program are the glyphs of one font (resources/icons/icons.ttf, see tools/make_icon_font.py), so there is one
// small file to read for all of them. Each one is an image as any other for what draws it: ":/icons/NAME.svg", with the
// name that it has in Remix Icon.
namespace IconFont
{
	constexpr float SIZE = 24.0f; // the side of the square they are drawn on

	bool isIcon(const std::string& path);

	// White, on `width` x `height` pixels of 4 bytes that start as transparent, from the top
	bool draw(const std::string& path, unsigned char* rgba, int width, int height);
}

#endif // ES_CORE_RESOURCES_ICON_FONT_H
