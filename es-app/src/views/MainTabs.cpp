#include "views/MainTabs.h"

#include "renderers/Renderer.h"
#include "ThemeData.h"
#include "LocaleES.h"
#include "Window.h"

#include <algorithm>
#include <cmath>

static float luma(unsigned int rgba, unsigned int under)
{
	float a = (rgba & 0xFF) / 255.0f;
	auto channel = [&](int shift) { return (((rgba >> shift) & 0xFF) * a + ((under >> shift) & 0xFF) * (1.0f - a)) / 255.0f; };
	return 0.299f * channel(24) + 0.587f * channel(16) + 0.114f * channel(8);
}

unsigned int menuSelectionColor()
{
	unsigned int color = ThemeData::getMenuTheme()->Text.selectorColor;
	return (color & 0xFF) >= 0x80 ? color : 0xFFFFFF30;
}

unsigned int menuSelectionTextColor()
{
	auto theme = ThemeData::getMenuTheme();
	unsigned int background = menuSelectionColor();
	unsigned int text = (background & 0xFF) >= 0x80 ? theme->Text.selectedColor : theme->Text.color;

	// over the dark base the views are drawn on
	if (fabsf(luma(background, 0x101010FF) - luma(text, 0x101010FF)) >= 0.35f)
		return text;

	return luma(background, 0x101010FF) > 0.5f ? 0x000000FF : 0xFFFFFFFF;
}

float mainTopInset()
{
	// room for what themes draw along the top (title, clock, network)
	return std::max(32.0f, Renderer::getScreenHeight() * 0.055f) * 1.1f;
}

unsigned int menuPanelColor()
{
	unsigned int color = ThemeData::getMenuTheme()->Background.color;

	// a menu with the plain white of a theme that has no color of its own is dark underneath
	if ((color & 0xFFFFFF00) == 0xFFFFFF00)
		color = 0x24242C00 | (color & 0xFF);

	return color;
}

// a part of the height, but never sharper than what a panel of that height can have
float panelRadius(float height)
{
	return std::max(4.0f, std::min(height * 0.3f, Renderer::getScreenHeight() * 0.022f));
}

void drawPanel(float x, float y, float w, float h, unsigned int color, float radius)
{
	if (radius < 0)
		radius = panelRadius(h);

	radius = std::min(radius, std::min(w, h) / 2);
	if (radius < 1.0f)
		Renderer::drawRect(x, y, w, h, color);
	else
		Renderer::drawRoundRect(x, y, w, h, radius, color);
}

float sectionFadeOpacity(float elapsed)
{
	if (elapsed < SECTION_FADE_OUT)
		return elapsed / SECTION_FADE_OUT;

	if (elapsed < SECTION_FADE_OUT + SECTION_FADE_WAIT)
		return 1.0f;

	float back = (elapsed - SECTION_FADE_OUT - SECTION_FADE_WAIT) / SECTION_FADE_IN;
	return std::max(0.0f, 1.0f - back);
}

std::string sectionTransitionStyle()
{
	if (Settings::PowerSaverMode() == "instant")
		return "instant";

	const std::string style = Settings::TransitionStyle();
	if (style == "instant" || style == "fade")
		return style;

	return "slide";
}
