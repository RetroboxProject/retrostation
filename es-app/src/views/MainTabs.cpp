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
