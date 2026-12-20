#include "guis/SwitchStyle.h"

#include "renderers/Renderer.h"
#include "views/MainTabs.h"
#include "utils/StringUtil.h"
#include "HelpStyle.h"
#include "ThemeData.h"
#include "UiMetrics.h"
#include <cmath>
#include <algorithm>

namespace
{
	// The sizes of the help strip, as the overlay has them (fractions of its unit)
	const float HELP_HEIGHT = 0.0683f;
	const float HELP_GLYPH = 0.0268f;
	const float HELP_GAP = 0.0098f;
	const float HELP_SPACE = 0.0244f;
	const float BORDER = 0.0037f;

	std::string sentenceCase(const std::string& label)
	{
		std::string text = Utils::String::toLower(label);
		if (!text.empty() && (unsigned char)text[0] < 0x80)
			text[0] = (char)toupper((unsigned char)text[0]);

		return text;
	}
}

SwitchStyle::SwitchStyle(Window* window) : mWindow(window)
{
	const float w = (float)Renderer::getScreenWidth();
	const float h = (float)Renderer::getScreenHeight();
	const float unit = UiMetrics::unit();

	line = std::max(1.0f, std::round(unit / 540.0f));
	border = std::max(2.0f, std::round(unit * BORDER));
	helpH = std::round(unit * HELP_HEIGHT);

	margin = std::round(w * 0.045f);
	headerH = std::round(h * 0.14f);
	helpTop = h - std::round(h * 0.015f) - helpH;
	top = headerH + std::round(h * 0.03f);
	bottom = helpTop - line - std::round(h * 0.02f);
	rowH = std::max(std::round(h * 0.085f), std::round(UiMetrics::medium() * 2.3f));
}

void SwitchStyle::setTitle(const std::string& title)
{
	if (mTitle != nullptr && title == mTitleText)
		return;

	mTitleText = title;

	auto theme = ThemeData::getMenuTheme();
	auto font = UiMetrics::atLeast(theme->Title.font, std::round(UiMetrics::unit() * 0.028f * 1.2f));

	mTitle = std::make_shared<TextComponent>(mWindow, title, font, theme->Text.color);
	mTitle->setVerticalAlignment(ALIGN_CENTER);
	mTitle->setPosition(margin, 0);
	mTitle->setSize((float)Renderer::getScreenWidth() * 0.6f, headerH - line);
}

void SwitchStyle::renderFrame(const Transform4x4f& trans)
{
	const float w = (float)Renderer::getScreenWidth();
	const float h = (float)Renderer::getScreenHeight();

	Renderer::setMatrix(trans);

	// the panel of the menus of the theme (the plain white of a theme that has none counts as dark, as it does everywhere)
	Renderer::drawRect(0, 0, w, h, menuPanelColor() | 0xFF);

	if (mTitle != nullptr)
		mTitle->render(trans);

	Renderer::setMatrix(trans);
	Renderer::drawRect(margin, headerH - line, w - 2 * margin, line, faintText(0x40));
}

void SwitchStyle::renderHelp(const Transform4x4f& trans, const std::vector<HelpPrompt>& prompts)
{
	std::string key;
	for (const auto& prompt : prompts)
		key += prompt.first + "\x1f" + prompt.second + "\x1e";

	const float unit = UiMetrics::unit();
	const float glyph = std::round(unit * HELP_GLYPH);
	const float gap = std::round(unit * HELP_GAP);
	const float space = std::round(unit * HELP_SPACE);

	if (key != mHelpKey)
	{
		mHelpKey = key;
		mHelp.clear();

		auto theme = ThemeData::getMenuTheme();
		auto font = UiMetrics::atLeast(theme->TextSmall.font, UiMetrics::small());
		const unsigned int color = theme->Text.color;

		HelpStyle style;

		for (const auto& prompt : prompts)
		{
			HelpItem item;

			std::string label = sentenceCase(prompt.second);
			const float textWidth = std::ceil(font->sizeText(label).x());

			auto icon = style.iconMap.find(prompt.first);
			if (icon != style.iconMap.cend() && !icon->second.empty())
			{
				item.glyph = std::make_shared<ImageComponent>(mWindow);
				item.glyph->setImage(icon->second);
				item.glyph->setMaxSize(glyph, glyph);
				item.glyph->setColorShift(color);
			}

			item.text = std::make_shared<TextComponent>(mWindow, label, font, color);
			item.text->setVerticalAlignment(ALIGN_CENTER);
			item.text->setSize(textWidth + 2, helpH);

			item.width = (item.glyph != nullptr ? glyph + gap : 0) + textWidth;
			mHelp.push_back(item);
		}
	}

	const float w = (float)Renderer::getScreenWidth();

	Renderer::setMatrix(trans);
	Renderer::drawRect(margin, helpTop - line, w - 2 * margin, line, faintText(0x40));

	float used = 0;
	for (size_t i = 0; i < mHelp.size(); i++)
		used += mHelp[i].width + (i > 0 ? space : 0);

	float x = w - margin - used;
	for (auto& item : mHelp)
	{
		if (item.glyph != nullptr)
		{
			item.glyph->setPosition(x, helpTop + std::round((helpH - glyph) / 2.0f));
			item.glyph->render(trans);
			x += glyph + gap;
		}

		item.text->setPosition(x, helpTop);
		item.text->render(trans);
		x += item.width - (item.glyph != nullptr ? glyph + gap : 0) + space;
	}
}
