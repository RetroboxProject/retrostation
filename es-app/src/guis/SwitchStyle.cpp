#include "guis/SwitchStyle.h"

#include "renderers/Renderer.h"
#include "views/MainTabs.h"
#include "ThemeData.h"
#include "Settings.h"
#include "UiMetrics.h"
#include <cmath>
#include <algorithm>

bool SwitchStyle::enabled()
{
	return Settings::getInstance()->getBool("SwitchMenus");
}

SwitchStyle::SwitchStyle(Window* window) : mWindow(window)
{
	const float w = (float)Renderer::getScreenWidth();
	const float h = (float)Renderer::getScreenHeight();

	line = std::max(1.0f, std::round(UiMetrics::unit() / 540.0f));

	// the list takes all there is between the title and the help of EmulationStation, which is at the bottom
	margin = std::round(w * 0.04f);
	headerH = std::round(h * 0.115f);
	top = headerH + std::round(h * 0.02f);
	bottom = std::round(h * 0.935f);
}

void SwitchStyle::renderPage(const Transform4x4f& trans, const std::string& title, const std::shared_ptr<ComponentList>& list)
{
	const float w = (float)Renderer::getScreenWidth();
	const float h = (float)Renderer::getScreenHeight();

	if (mTitle == nullptr || title != mTitleText)
	{
		mTitleText = title;

		auto theme = ThemeData::getMenuTheme();
		auto font = UiMetrics::atLeast(theme->Title.font, std::round(UiMetrics::unit() * 0.028f * 1.2f));

		mTitle = std::make_shared<TextComponent>(mWindow, title, font, theme->Text.color);
		mTitle->setVerticalAlignment(ALIGN_CENTER);
		mTitle->setPosition(margin, 0);
		mTitle->setSize(w * 0.6f, headerH - line);
	}

	Renderer::setMatrix(trans);

	// the panel of the menus of the theme (the plain white of a theme that has none counts as dark, as it does everywhere)
	Renderer::drawRect(0, 0, w, h, menuPanelColor() | 0xFF);

	mTitle->render(trans);

	Renderer::setMatrix(trans);
	Renderer::drawRect(margin, headerH - line, w - 2 * margin, line, faintText(0x40));

	// (the menu lays its list out again when it changes, so this is done on each frame)
	const Vector2f size(w - 2 * margin, bottom - top);
	if (list->getSize() != size)
		list->setSize(size);

	if (list->getPosition().x() != margin || list->getPosition().y() != top)
		list->setPosition(margin, top);

	// Show a subtle scrollbar only when the list is taller than its viewport.
	auto theme = ThemeData::getMenuTheme();
	list->ensureScrollbar((theme->Text.color & 0xFFFFFF00) | 0x70);
	list->render(trans);
}
