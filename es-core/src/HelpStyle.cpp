#include "HelpStyle.h"

#include "resources/Font.h"
#include "renderers/Renderer.h"
#include <algorithm>

HelpStyle::HelpStyle()
{
	position = Vector2f(Renderer::getScreenWidth() * 0.012f, Renderer::getScreenHeight() * 0.9515f);
	origin = Vector2f(0.0f, 0.0f);
	iconColor = 0x777777FF;
	textColor = 0x777777FF;
	glowColor = 0;
	glowSize = 0;
	glowOffset = 0;
	font = nullptr;

	if (FONT_SIZE_SMALL != 0)
		font = Font::get(FONT_SIZE_SMALL);
}

void HelpStyle::applyTheme(const std::shared_ptr<ThemeData>& theme, const std::string& view)
{
	// (the system of the apps of Android has no theme: the default style stays)
	if (theme == nullptr)
		return;

	auto elem = theme->getElement(view, "help", "helpsystem");
	if (elem)
	{
		if (elem->has("pos"))
			position = Vector2f(0.0f, (float)Renderer::getTopInset()) + elem->get<Vector2f>("pos") * Vector2f((float)Renderer::getScreenWidth(), (float)Renderer::getThemeHeight());

		if (elem->has("origin"))
			origin = elem->get<Vector2f>("origin");

		if (elem->has("textColor"))
			textColor = elem->get<unsigned int>("textColor");

		if (elem->has("iconColor"))
			iconColor = elem->get<unsigned int>("iconColor");

		if (elem->has("glowColor"))
			glowColor = elem->get<unsigned int>("glowColor");
		else
			glowColor = 0;

		if (elem->has("glowSize"))
			glowSize = (int)elem->get<float>("glowSize");

		if (elem->has("glowOffset"))
			glowOffset = elem->get<Vector2f>("glowOffset");

		if (elem->has("fontPath") || elem->has("fontSize"))
		{
			// (of the whole screen: the help has the same size in the library, the only one that keeps the rest of this style)
			const float screen = (float)std::min(Renderer::getScreenHeight(), Renderer::getScreenWidth());
			const int size = elem->has("fontSize") ? (int)(elem->get<float>("fontSize") * screen) : FONT_SIZE_SMALL;
			const std::string path = elem->has("fontPath") ? elem->get<std::string>("fontPath") : font->getPath();
			const bool condensed = path.find("condensed") != std::string::npos || path.find("Condensed") != std::string::npos;
			font = Font::get(size, condensed ? FONT_PATH_CONDENSED : FONT_PATH_REGULAR);
		}

		if (elem->has("iconUpDown"))
			iconMap["up/down"] = elem->get<std::string>("iconUpDown");

		if (elem->has("iconLeftRight"))
			iconMap["left/right"] = elem->get<std::string>("iconLeftRight");

		if (elem->has("iconUpDownLeftRight"))
			iconMap["up/down/left/right"] = elem->get<std::string>("iconUpDownLeftRight");

		if (elem->has("iconA"))
			iconMap["a"] = elem->get<std::string>("iconA");

		if (elem->has("iconB"))
			iconMap["b"] = elem->get<std::string>("iconB");

		if (elem->has("iconX"))
			iconMap["x"] = elem->get<std::string>("iconX");

		if (elem->has("iconY"))
			iconMap["y"] = elem->get<std::string>("iconY");

		if (elem->has("iconL"))
			iconMap["l"] = elem->get<std::string>("iconL");

		if (elem->has("iconR"))
			iconMap["r"] = elem->get<std::string>("iconR");

		if (elem->has("iconStart"))
			iconMap["start"] = elem->get<std::string>("iconStart");

		if (elem->has("iconSelect"))
			iconMap["select"] = elem->get<std::string>("iconSelect");

		if (elem->has("iconF1"))
			iconMap["F1"] = elem->get<std::string>("iconF1");
	}
}
