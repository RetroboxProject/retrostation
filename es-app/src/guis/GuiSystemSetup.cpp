#include "guis/GuiSystemSetup.h"

#include "ApiSystem.h"
#include "LocaleES.h"
#include "Log.h"
#include "NetworkManagerClient.h"
#include "Settings.h"
#include "SystemConf.h"
#include "Window.h"
#include "components/OptionListComponent.h"
#include "guis/GuiLoading.h"
#include "guis/GuiMenu.h"
#include "guis/GuiMsgBox.h"
#include "guis/GuiNetworkSettings.h"
#include "utils/StringUtil.h"
#include "utils/TimeUtil.h"

#include <cstdlib>

static const char* const DONE = "SystemSetup"; // the setting
static const int CHECK_TIME = 1000; // ms between two looks at the time and the network

void GuiSystemSetup::openIfNeeded(Window* window)
{
	if (!ApiSystem::getInstance()->hasConsoleSettings() || Settings::getInstance()->getBool(DONE))
		return;

	LOG(LogInfo) << "First start on this machine: its settings first";
	prepareStart(window);
	window->pushGui(new GuiSystemSetup(window));
}

GuiSystemSetup::GuiSystemSetup(Window* window) : GuiWelcome(window, true)
{
	const auto theme = ThemeData::getMenuTheme();
	const auto newValue = [window, theme] { return std::make_shared<TextComponent>(window, "", theme->Text.font, theme->Text.color); };
	const auto check = [window](const std::pair<std::string, int>& result)
	{
		if (result.second != 0)
			window->pushGui(new GuiMsgBox(window, result.first, _("OK"), nullptr));
		return result.second == 0;
	};

	if (const auto languages = GuiMenu::addSystemLanguages(window, this))
		languages->setSelectedChangedCallback([this, window, check](const std::string& language)
		{
			// (once the list of them is closed: this page is made again)
			window->postToUiThread([this, window, check, language]
			{
				if (window->peekGui() == this && check(ApiSystem::getInstance()->setSystemLanguage(language)))
					setLanguage(language);
			});
		});

	if (const auto zones = GuiMenu::addTimezones(window, this, ":/icons/global-line.svg"))
		zones->setSelectedChangedCallback([check](const std::string& zone) { check(ApiSystem::getInstance()->setSystemTimezone(zone)); });

	mDate = newValue();
	addWithLabel(_("DATE AND TIME"), mDate, false, [window] { GuiMenu::openDateSettings(window, false); }, ":/icons/calendar-fill.svg");

#if defined(HAVE_NETWORKMANAGER)
	if (NetworkManager::isAvailable())
	{
		mNetwork = newValue();
		addWithLabel(_("NETWORK SETTINGS"), mNetwork, false, [window] { window->pushGui(new GuiNetworkSettings(window)); }, ":/icons/signal-wifi-fill.svg");
	}
#endif

	showValues();
}

void GuiSystemSetup::showValues()
{
	const time_t now = time(nullptr);
	mDate->setText(Utils::String::toUpper(EsLocale::formatTime("%d %B %Y", *localtime(&now))) + ", " +
		Utils::Time::timeToString(now, Settings::ClockMode12() ? "%I:%M %p" : "%H:%M"));

#if defined(HAVE_NETWORKMANAGER)
	if (mNetwork != nullptr)
	{
		bool wired;
		int strength;
		mNetwork->setText(NetworkManager::primaryConnection(wired, strength) ? _("CONNECTED") : _("NOT CONNECTED"));
	}
#endif

	mMenu.updateSize();
}

// The frontend is in the language of the system while no other is chosen for it
void GuiSystemSetup::setLanguage(const std::string& language)
{
	setenv("LANG", (language + ".UTF-8").c_str(), 1);
	unsetenv("LANGUAGE");
	SystemConf::getInstance()->systemLanguageChanged();
	if (!EsLocale::load())
		return;

	Window* window = mWindow;
	delete this;
	window->pushGui(new GuiSystemSetup(window));
}

void GuiSystemSetup::confirm()
{
	Settings::getInstance()->setBool(DONE, true);
	Settings::getInstance()->saveFile();

	Window* window = mWindow;
	window->pushGui(new GuiLoading<std::pair<std::string, int>>(window, _("PLEASE WAIT"),
		[](IGuiLoadingHandler*) { return ApiSystem::getInstance()->restartSession(); },
		[this, window](const std::pair<std::string, int>& result)
		{
			if (result.second == 0) // (the session is ending, and this goes with it)
				return;

			close();
			window->pushGui(new GuiMsgBox(window, result.first, _("OK"), nullptr));
		}));
}

void GuiSystemSetup::update(int deltaTime)
{
	mSinceCheck += deltaTime;
	if (mSinceCheck >= CHECK_TIME)
	{
		mSinceCheck = 0;
		showValues();
	}

	GuiWelcome::update(deltaTime); // (it may be the end of it)
}
