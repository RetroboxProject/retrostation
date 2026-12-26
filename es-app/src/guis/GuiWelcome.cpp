#include "guis/GuiWelcome.h"

#include "LocaleES.h"
#include "Window.h"
#include "renderers/Renderer.h"
#include "views/ViewController.h"

void GuiWelcome::prepareStart(Window* window)
{
	ViewController::loadMenuTheme(); // (nothing of the theme is loaded yet)
	window->closeSplashScreen();
	Renderer::ScreenSettings::setFullScreenMenus(true);
}

GuiWelcome::GuiWelcome(Window* window, bool atStart, const std::string& title)
	: GuiSettings(window, atStart ? _("WELCOME TO RETROSTATION") : title, "-----"), mAtStart(atStart)
{
	if (mAtStart)
	{
		mPageHeader->setBack(nullptr);
		onFinalize([] { Renderer::ScreenSettings::setFullScreenMenus(false); });
	}

	mMenu.addButton(_("CONTINUE"), _("CONTINUE"), [this] { confirm(); });
}

bool GuiWelcome::input(InputConfig* config, Input input)
{
	return mAtStart ? GuiComponent::input(config, input) : GuiSettings::input(config, input);
}

std::vector<HelpPrompt> GuiWelcome::getHelpPrompts()
{
	return mAtStart ? mMenu.getHelpPrompts() : GuiSettings::getHelpPrompts();
}
