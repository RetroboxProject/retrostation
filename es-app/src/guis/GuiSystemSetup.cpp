#include "guis/GuiSystemSetup.h"

#include "ApiSystem.h"
#include "LocaleES.h"
#include "Log.h"
#include "NetworkManagerClient.h"
#include "Settings.h"
#include "SystemConf.h"
#include "Window.h"
#include "components/OptionListComponent.h"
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
	window->pushGui(new GuiSystemSetup(window, ApiSystem::getInstance()->getSystemLanguage()));
}

GuiSystemSetup::GuiSystemSetup(Window* window, const std::string& language) : GuiWelcome(window, true), mLanguage(language)
{
	const auto theme = ThemeData::getMenuTheme();
	const auto newValue = [window, theme] { return std::make_shared<TextComponent>(window, "", theme->Text.font, theme->Text.color); };

	GuiMenu::addSystemLanguages(window, this, mLanguage)->setSelectedChangedCallback([this, window](const std::string& chosen)
	{
		// (once the list of them is closed: this page is made again)
		window->postToUiThread([this, window, chosen]
		{
			if (window->peekGui() == this)
				showIn(chosen);
		});
	});

	if (const auto zones = GuiMenu::addTimezones(window, this, ":/icons/global-fill.svg"))
		zones->setSelectedChangedCallback([window](const std::string& zone)
		{
			const auto result = ApiSystem::getInstance()->setSystemTimezone(zone);
			if (result.second != 0)
				window->pushGui(new GuiMsgBox(window, result.first, _("OK"), nullptr));
		});

	mDate = newValue();
	addWithLabel(_("DATE AND TIME"), mDate, false, [window] { GuiMenu::openDateSettings(window, false); }, ":/icons/retrobox-calendar.svg");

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
void GuiSystemSetup::showIn(const std::string& language)
{
	mLanguage = language;
	setenv("LANG", (language + ".UTF-8").c_str(), 1);
	unsetenv("LANGUAGE");
	SystemConf::getInstance()->systemLanguageChanged();
	if (!EsLocale::load())
		return;

	Window* window = mWindow;
	delete this;
	window->pushGui(new GuiSystemSetup(window, language));
}

void GuiSystemSetup::confirm()
{
	const auto leave = [this]
	{
		Settings::getInstance()->setBool(DONE, true);
		Settings::getInstance()->saveFile();
		GuiMenu::restartSession(mWindow, [this] { close(); });
	};

	if (mLanguage == ApiSystem::getInstance()->getSystemLanguage())
		leave();
	else
		GuiMenu::setSystemLanguage(mWindow, mLanguage, leave);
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
