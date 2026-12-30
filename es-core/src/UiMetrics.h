#pragma once
#ifndef ES_CORE_UI_METRICS_H
#define ES_CORE_UI_METRICS_H

#include "Settings.h"
#include "renderers/Renderer.h"
#include "ThemeData.h"
#include "resources/Font.h"

#include <algorithm>
#include <cmath>
#include <memory>

// The proportions of retrobox-overlay's menu (src/ui/panel.rs): every size is a fraction of a unit, the height of a screen of
// the density the menu is made for (a Switch's, 237 dpi: 1080 whatever its resolution). Setting `OverlayDpi` is that density;
// 0 follows the height of the screen.
namespace UiMetrics
{
	inline float unit()
	{
		const int dpi = Settings::getInstance()->getInt("OverlayDpi");
		return dpi > 0 ? dpi * 720.0f / 158.0f : (float)Renderer::getScreenHeight();
	}

	// FONT_SIZE_SMALL and FONT_SIZE_MEDIUM of the overlay, in pixels
	inline float small() { return std::round(0.0183f * unit()); }
	inline float medium() { return std::round(0.0232f * unit()); }

	// `size` as a fraction of the screen, as the fonts of the themes take it
	inline float asFraction(float pixels) { return pixels / (float)std::min(Renderer::getScreenHeight(), Renderer::getScreenWidth()); }

	// The font of what is not a menu nor the library, whose fonts are the ones of the theme: the main screens, the help and the
	// notifications are always in Nunito (condensed for the help and the small texts that are short of room). The sizes, as a
	// fraction of the screen, are the ones of the menus of the default theme
	constexpr float TITLE = 0.034f, TEXT = 0.026f, TEXT_SMALL = 0.022f;
	inline float shortSide() { return (float)std::min(Renderer::getScreenHeight(), Renderer::getScreenWidth()); }

	// The size that the user has chosen for the menus, the windows and the notifications (1 is 100 %). All that they have is in
	// proportion to it: the letters, and with them the rows, the buttons and the switches, that are larger for a finger too
	inline float scale() { return Renderer::ScreenSettings::menuScale(); }

	// A font in a size in pixels (they are scaled when they are made, which is taken back here)
	inline std::shared_ptr<Font> inPixels(const std::string& path, float pixels)
	{
		return Font::get((int)std::ceil(pixels / std::max(0.01f, Renderer::ScreenSettings::fontScale())), path);
	}

	// (what is not a menu does not follow the size of the menus)
	inline std::shared_ptr<Font> uiFont(float size, const std::string& path = Font::getDefaultPath())
	{
		return inPixels(path, std::floor(std::floor(size * shortSide()) * Renderer::ScreenSettings::menuFontScale() / scale()));
	}

	inline std::shared_ptr<Font> smallFont() { return uiFont(TEXT_SMALL, FONT_PATH_REGULAR); }

	// The same font, no smaller than `pixels` (never smaller than it was)
	inline std::shared_ptr<Font> atLeast(const std::shared_ptr<Font>& font, float pixels)
	{
		if (font == nullptr || (float)font->getSize() >= std::floor(pixels))
			return font;

		return inPixels(font->getPath(), std::floor(pixels));
	}

	// The row of a list: twice as tall as its letters, for a finger. The menus in a window are for a keyboard and a mouse, and
	// theirs is lower. The text takes more when it has several lines
	inline float rowHeight() { return std::round((Renderer::ScreenSettings::fullScreenMenusOption() ? 2.0f : 1.6f) * TEXT * shortSide() * scale()); }

	// The corners of what is drawn as a panel
	inline float radius() { return std::max(4.0f, Renderer::getScreenHeight() * 0.014f); }

	// What is at each side of the rows
	inline float rowPadding() { return std::round(Renderer::getScreenWidth() * 0.0135f * scale()); }

	// The letters of the notifications, always smaller than the ones of the menus, which are never under TEXT
	constexpr float NOTIFICATION = TEXT * 0.92f;

	// The windows of the menus (the options of a screen, the lists of options, the questions): the most that they can take. They are
	// wider with larger letters, but not as much: there is no room for it
	inline float windowWidth()
	{
		return std::min(Renderer::getScreenWidth() * 0.9f, Renderer::getScreenHeight() * (0.7f + 0.3f * scale()));
	}
	inline float windowHeight() { return Renderer::getScreenHeight() * 0.75f; }

	// The layout of whatever takes the whole screen (the sections, the pages of the menus, the task screen), which is the one of
	// Home: a row under the indicators for the title, what the screen has below it, and the help at the bottom
	inline float titleTop() { return std::max(32.0f, Renderer::getScreenHeight() * 0.055f) * 1.1f; }
	inline float titleHeight() { return std::round(titleTop() * 0.93f * std::max(1.0f, scale() / 1.25f)); } // (always over the entries)
	inline float pageTop() { return std::round(titleTop() + titleHeight() + titleTop() * 0.23f); }
	inline float pageBottom() { return std::round(Renderer::getScreenHeight() * 0.946f); }
	inline float pageMargin() { return std::floor(Renderer::getScreenWidth() * 0.03f); }

	// What the row of the title has, the same in the pages of the menus and in the other screens: the button to go back, if there is
	// one, and the title, in the font of the titles of the menus (`part`: how large, of a title)
	inline float backButtonSide() { return std::round(titleHeight() * 1.1f); }
	inline float titleLeft(bool backButton) { return pageMargin() + (backButton ? std::round(backButtonSide() * 1.35f) : 0.0f); }
	inline std::shared_ptr<Font> titleFont(float part = 1.0f)
	{
		return inPixels(ThemeData::getMenuTheme()->Title.font->getPath(), std::round(titleHeight() * 0.74f * part));
	}
}

#endif // ES_CORE_UI_METRICS_H
