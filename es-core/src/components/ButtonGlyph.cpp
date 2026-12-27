#include "components/ButtonGlyph.h"

#include "LocaleES.h"
#include "Settings.h"
#include "resources/ResourceManager.h"
#include "resources/TextureResource.h"
#include "utils/StringUtil.h"

#include <cmath>

static const std::string FOLDER = ":/help/";
static const std::string COLOR = "_color", MONO = "_mono";

// The buttons that the help speaks of, which are the ones that a theme can have an icon for. The letters are the ones of a SNES
static const std::vector<std::pair<std::string, std::string>> BUTTONS
{
	{ "up/down", "dpad_updown" }, { "left/right", "dpad_leftright" }, { "up/down/left/right", "dpad_all" },
	{ "a", "buttons_east" }, { "b", "buttons_south" }, { "x", "buttons_north" }, { "y", "buttons_west" },
	{ "l", "button_l" }, { "r", "button_r" }, { "lr", "button_lr" },
	{ "start", "button_start" }, { "select", "button_select" }, { "F1", "F1" }, { "win+t", "win_t" }
};

std::string ButtonGlyph::ofButton(const std::string& button)
{
	for (const auto& one : BUTTONS)
		if (one.first == button)
			return one.second;

	return "";
}

std::vector<std::pair<std::string, std::string>> ButtonGlyph::sets()
{
	const std::string color = " (" + _("COLOR") + ")";
	return
	{
		{ _("CHOSEN BY THE THEME"), "" },
		{ "SNES", "snes_mono" }, { "SNES" + color, "snes_color" }, { "SNES USA" + color, "snes_usa_color" },
		{ "SWITCH", "switch_mono" },
		{ "PLAYSTATION", "playstation_mono" }, { "PLAYSTATION" + color, "playstation_color" },
		{ "XBOX", "xbox_mono" }, { "XBOX" + color, "xbox_color" }, { "XBOX ONE", "xbox_one_color" },
		{ _("ARCADE, 6 BUTTONS"), "arcade_6b" }, { _("ARCADE, 8 BUTTONS"), "arcade_8b" }
	};
}

std::string ButtonGlyph::find(const std::string& glyph, const HelpStyle& style)
{
	if (Utils::String::startsWith(glyph, FOLDER))
		return glyph;

	const auto& resources = ResourceManager::getInstance();
	std::string set = Settings::getInstance()->getString("ButtonGlyphs");

	if (set.empty())
	{
		for (const auto& one : BUTTONS)
		{
			const auto icon = one.second == glyph ? style.iconMap.find(one.first) : style.iconMap.cend();
			if (icon != style.iconMap.cend() && resources->fileExists(icon->second))
				return icon->second;
		}
	}
	else
	{
		std::string path = FOLDER + set + "/" + glyph + ".svg";
		mColored = Utils::String::endsWith(set, COLOR) && resources->fileExists(path);
		if (mColored)
			return path;

		path = FOLDER + Utils::String::replace(set, COLOR, MONO) + "/" + glyph + ".svg";
		if (resources->fileExists(path))
			return path;
	}

	return FOLDER + glyph + ".svg";
}

ButtonGlyph::ButtonGlyph(Window* window, const std::string& glyph, float height, unsigned int color, const HelpStyle* style) : ImageComponent(window)
{
	const std::string path = find(glyph, style != nullptr ? *style : getHelpStyle());
	height = std::round(height);

	// Made at the size that it is drawn at (each size is a texture): a larger picture loses pixels when it is drawn
	const MaxSizeInfo size(height * 8.0f, height);
	setImage(TextureResource::get(path, false, true, true, false, true, &size, std::to_string((int)height)));
	setResize(0, height);
	setColor(color);
}

void ButtonGlyph::setColor(unsigned int color)
{
	setColorShift(mColored ? 0xFFFFFF00 | (color & 0xFF) : color);
}

// In whole pixels, for the same reason
void ButtonGlyph::render(const Transform4x4f& parentTrans)
{
	const Vector3f at = (parentTrans * getTransform()).translation();
	Transform4x4f trans = parentTrans;
	trans.translation() += Vector3f(std::round(at.x()) - at.x(), std::round(at.y()) - at.y(), 0.0f);
	ImageComponent::render(trans);
}
