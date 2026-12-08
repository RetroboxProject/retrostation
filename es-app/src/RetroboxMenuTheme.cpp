#include "RetroboxMenuTheme.h"

#include "HelpStyle.h"
#include "InputConfig.h"
#include "Log.h"
#include "Settings.h"
#include "SystemConf.h"
#include "ThemeData.h"
#include "renderers/Renderer.h"
#include "resources/Font.h"
#include "resources/ResourceManager.h"
#include "utils/FileSystemUtil.h"

#include <rapidjson/prettywriter.h>
#include <rapidjson/stringbuffer.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>

namespace
{
	const char* ENV_VARIABLE = "RETROBOX_ES_MENU_THEME";
	const int FORMAT_VERSION = 1;

	typedef rapidjson::PrettyWriter<rapidjson::StringBuffer> Writer;

	// ":/" paths live in EmulationStation's resources: give the real file
	std::string realPath(const std::string& path)
	{
		if (path.empty())
			return path;

		return ResourceManager::getInstance()->getResourcePath(path);
	}

	std::string hexColor(unsigned int color)
	{
		char buffer[9];
		snprintf(buffer, sizeof(buffer), "%08X", color);
		return buffer;
	}

	void writeString(Writer& writer, const char* key, const std::string& value)
	{
		writer.Key(key);
		writer.String(value.c_str());
	}

	void writeColor(Writer& writer, const char* key, unsigned int color)
	{
		writeString(writer, key, hexColor(color));
	}

	void writePath(Writer& writer, const char* key, const std::string& path)
	{
		writeString(writer, key, realPath(path));
	}

	void writePair(Writer& writer, const char* key, const Vector2f& pair)
	{
		writer.Key(key);
		writer.StartArray();
		writer.Double(pair.x());
		writer.Double(pair.y());
		writer.EndArray();
	}

	void writeFont(Writer& writer, const std::shared_ptr<Font>& font)
	{
		writer.Key("font");
		writer.StartObject();
		if (font != nullptr)
		{
			writePath(writer, "path", font->getPath());
			writer.Key("size");
			writer.Int(font->getSize());
			writer.Key("height");
			writer.Double(font->getHeight());
			writer.Key("letterHeight");
			writer.Double(font->getLetterHeight());
		}
		writer.EndObject();
	}

	void writeElement(Writer& writer, const char* key, const MenuElement& element)
	{
		writer.Key(key);
		writer.StartObject();
		writeFont(writer, element.font);
		writeColor(writer, "color", element.color);
		writeColor(writer, "selectedColor", element.selectedColor);
		writeColor(writer, "selectorColor", element.selectorColor);
		writeColor(writer, "selectorColorEnd", element.selectorGradientColor);
		// ThemeMenu stores "true" for anything but "horizontal"
		writeString(writer, "selectorGradientType", element.selectorGradientType ? "vertical" : "horizontal");
		writeColor(writer, "separatorColor", element.separatorColor);
		writer.EndObject();
	}

	void writeBackground(Writer& writer, const MenuBackground& background)
	{
		writer.Key("background");
		writer.StartObject();
		writeColor(writer, "color", background.color);
		writeColor(writer, "centerColor", background.centerColor);
		writePath(writer, "path", background.path);
		writePath(writer, "fadePath", background.fadePath);
		writePair(writer, "cornerSize", background.cornerSize);
		writeColor(writer, "scrollbarColor", background.scrollbarColor);
		writer.Key("scrollbarSize");
		writer.Double(background.scrollbarSize);
		writer.Key("scrollbarCorner");
		writer.Double(background.scrollbarCorner);
		writeString(writer, "scrollbarAlignment", background.scrollbarAlignment);
		writer.EndObject();
	}

	void writeGroup(Writer& writer, const MenuGroupElement& group)
	{
		writer.Key("group");
		writer.StartObject();
		writeFont(writer, group.font);
		writeColor(writer, "color", group.color);
		writeColor(writer, "backgroundColor", group.backgroundColor);
		writeColor(writer, "separatorColor", group.separatorColor);
		writer.Key("lineSpacing");
		writer.Double(group.lineSpacing);
		writeString(writer, "alignment",
			group.alignment == ALIGN_CENTER ? "center" : group.alignment == ALIGN_RIGHT ? "right" : "left");
		writer.Key("visible");
		writer.Bool(group.visible);
		writer.EndObject();
	}

	void writeIcons(Writer& writer, const ThemeData::ThemeMenu& menu)
	{
		writer.Key("icons");
		writer.StartObject();
		writePath(writer, "on", menu.Icons.on);
		writePath(writer, "off", menu.Icons.off);
		writePath(writer, "arrow", menu.Icons.arrow);
		writePath(writer, "optionArrow", menu.Icons.option_arrow);
		writePath(writer, "knob", menu.Icons.knob);
		writer.EndObject();

		writer.Key("button");
		writer.StartObject();
		writePath(writer, "path", menu.Button.path);
		writePath(writer, "filledPath", menu.Button.filledPath);
		writePair(writer, "cornerSize", menu.Button.cornerSize);
		writer.EndObject();
	}

	// HelpComponent's icons (ICON_PATH_MAP there), by prompt name
	const char* HELP_ICONS[][2] = {
		{ "up/down", ":/help/dpad_updown.svg" },
		{ "left/right", ":/help/dpad_leftright.svg" },
		{ "up/down/left/right", ":/help/dpad_all.svg" },
		{ "a", ":/help/button_a.svg" },
		{ "b", ":/help/button_b.svg" },
		{ "x", ":/help/button_x.svg" },
		{ "y", ":/help/button_y.svg" },
		{ "l", ":/help/button_l.svg" },
		{ "r", ":/help/button_r.svg" },
		{ "lr", ":/help/button_lr.svg" },
		{ "start", ":/help/button_start.svg" },
		{ "select", ":/help/button_select.svg" },
		{ "F1", ":/help/F1.svg" },
	};

	// The help prompts as menus draw them (GuiComponent::getHelpStyle: the
	// theme's "system" view), with each icon resolved to a file.
	void writeHelp(Writer& writer)
	{
		HelpStyle style;
		if (ThemeData::getDefaultTheme() != nullptr)
		{
			std::shared_ptr<ThemeData> theme(ThemeData::getDefaultTheme(), [](ThemeData*) {});
			style.applyTheme(theme, "system");
		}

		writer.Key("help");
		writer.StartObject();
		writer.Key("visible");
		writer.Bool(Settings::getInstance()->getBool("ShowHelpPrompts"));
		writePair(writer, "position", style.position);
		writePair(writer, "origin", style.origin);
		writeColor(writer, "iconColor", style.iconColor);
		writeColor(writer, "textColor", style.textColor);
		writeColor(writer, "glowColor", style.glowColor);
		writer.Key("glowSize");
		writer.Int(style.glowSize);
		writePair(writer, "glowOffset", style.glowOffset);
		writeFont(writer, style.font);

		writer.Key("icons");
		writer.StartObject();
		for (const auto& icon : HELP_ICONS)
		{
			auto custom = style.iconMap.find(icon[0]);
			bool themed = custom != style.iconMap.end() && ResourceManager::getInstance()->fileExists(custom->second);
			writePath(writer, icon[0], themed ? custom->second : std::string(icon[1]));
		}
		writer.EndObject();

		// the icons of confirm and back, after "Switch confirm & cancel"
		writeString(writer, "ok", InputConfig::buttonLabel(BUTTON_OK));
		writeString(writer, "back", InputConfig::buttonLabel(BUTTON_BACK));
		writer.EndObject();
	}

	void writeSettings(Writer& writer)
	{
		writer.Key("screen");
		writer.StartObject();
		writer.Key("width");
		writer.Int(Renderer::getScreenWidth());
		writer.Key("height");
		writer.Int(Renderer::getScreenHeight());
		writer.EndObject();

		writeString(writer, "themeSet", Settings::getInstance()->getString("ThemeSet"));
		// The built-in default ("en_US") is not a choice: leave it empty so the
		// overlay follows the system locale instead.
		std::string language = SystemConf::getInstance()->get("system.language");
		if (language == Settings::getInstance()->getDefaultString("Language"))
			language.clear();
		writeString(writer, "language", language);
		writer.Key("fullScreenMenus");
		writer.Bool(Renderer::ScreenSettings::fullScreenMenus());
		writer.Key("menuFontScale");
		writer.Double(Renderer::ScreenSettings::menuFontScale());
		writer.Key("invertButtons");
		writer.Bool(Settings::getInstance()->getBool("InvertButtons"));
		writer.Key("clock12h");
		writer.Bool(Settings::getInstance()->getBool("ClockMode12"));
	}

	// write next to the target, then rename: readers never see half a file
	bool writeAtomically(const std::string& path, const std::string& content)
	{
		const std::string tmp = path + ".tmp";
		{
			std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
			if (!out)
				return false;
			out << content;
			if (!out)
				return false;
		}
		return std::rename(tmp.c_str(), path.c_str()) == 0;
	}
}

void RetroboxMenuTheme::exportMenuTheme()
{
	const char* target = std::getenv(ENV_VARIABLE);
	if (target == nullptr || target[0] == '\0')
		return;

	const auto& menu = ThemeData::getMenuTheme();
	if (menu == nullptr)
		return;

	rapidjson::StringBuffer buffer;
	Writer writer(buffer);

	writer.StartObject();
	writer.Key("version");
	writer.Int(FORMAT_VERSION);
	writeSettings(writer);
	writeBackground(writer, menu->Background);
	writeElement(writer, "title", menu->Title);
	writeElement(writer, "text", menu->Text);
	writeElement(writer, "textSmall", menu->TextSmall);
	writeElement(writer, "footer", menu->Footer);
	writeGroup(writer, menu->Group);
	writeIcons(writer, *menu);
	writeHelp(writer);
	writer.EndObject();

	const std::string path(target);
	Utils::FileSystem::createDirectory(Utils::FileSystem::getParent(path));
	if (!writeAtomically(path, buffer.GetString()))
	{
		LOG(LogWarning) << "Retrobox: cannot write the menu theme to " << path;
	}
}
