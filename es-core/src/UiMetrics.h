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
	inline std::shared_ptr<Font> uiFont(float size, const std::string& path = Font::getDefaultPath())
	{
		return Font::get((int)(size * std::min(Renderer::getScreenHeight(), Renderer::getScreenWidth())), path, true);
	}

	// A font in a size in pixels (they are scaled when they are made, which is taken back here)
	inline std::shared_ptr<Font> inPixels(const std::string& path, float pixels)
	{
		return Font::get((int)std::ceil(pixels / std::max(0.01f, Renderer::ScreenSettings::fontScale())), path);
	}

	// The same font, no smaller than `pixels` (never smaller than it was)
	inline std::shared_ptr<Font> atLeast(const std::shared_ptr<Font>& font, float pixels)
	{
		if (font == nullptr || (float)font->getSize() >= std::floor(pixels))
			return font;

		return inPixels(font->getPath(), std::floor(pixels));
	}

	// The windows of the menus (the menu of Select, the lists of options, the questions) are larger when the menus take the
	// whole screen, which is the interface for touch screens: their text (compared to the one of the pages), and the most that
	// they can take, that leaves the indicators and the help in sight
	constexpr float WINDOW_TEXT = 1.1f;
	inline float windowWidth()
	{
		const float width = (float)Renderer::getScreenWidth(), height = (float)Renderer::getScreenHeight();
		return Renderer::ScreenSettings::fullScreenMenusOption() ? std::min(width * 0.9f, height * 1.35f) : std::min(width * 0.66f, height);
	}
	inline float windowHeight() { return Renderer::getScreenHeight() * (Renderer::ScreenSettings::fullScreenMenusOption() ? 0.84f : 0.75f); }

	// The layout of whatever takes the whole screen (the sections, the pages of the menus, the task screen), which is the one of
	// Home: a row under the indicators for the title, what the screen has below it, and the help at the bottom
	inline float titleTop() { return std::max(32.0f, Renderer::getScreenHeight() * 0.055f) * 1.1f; }
	inline float titleHeight() { return titleTop() * 0.8f / 1.1f; }
	inline float pageTop(float title = titleHeight()) { return titleTop() + title + titleTop() * 0.25f / 1.1f; }
	inline float pageBottom() { return std::round(Renderer::getScreenHeight() * 0.934f); }
	inline float pageMargin() { return std::floor(Renderer::getScreenWidth() * 0.03f); }

	// The row of the title of the pages of the menus, that has the font of the titles of the menus
	inline float pageTitleHeight(const std::shared_ptr<Font>& font) { return std::max(titleHeight(), std::round(font->getSize() * 1.35f)); }

	inline std::shared_ptr<Font> titleFont()
	{
		return Font::get((int)std::max(12.0f, titleHeight() * 0.76f));
	}
}

#endif // ES_CORE_UI_METRICS_H
