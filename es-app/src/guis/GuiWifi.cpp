#include "guis/GuiBackup.h"
#include "guis/GuiMsgBox.h"
#include "Window.h"
#include <string>
#include "Log.h"
#include "Settings.h"
#include "ApiSystem.h"
#include "LocaleES.h"
#include "GuiWifi.h"
#include "guis/GuiTextEditPopup.h"
#include "guis/GuiTextEditPopupKeyboard.h"
#include "GuiLoading.h"

GuiWifi::GuiWifi(Window* window, const std::string title, std::string data, const std::function<void(std::string)>& onsave)
	: GuiSettings(window, title, "-----")
{
	mTitle = title;
	mInitialData = data;
	mSaveFunction = onsave;
	mWaitingLoad = false;

	auto theme = ThemeData::getMenuTheme();

	std::vector<std::string> ssids = ApiSystem::getInstance()->getWifiNetworks();
	if (ssids.empty())
		mWindow->postToUiThread([this]() { onRefresh(); });		
	else
		load(ssids);

	mMenu.addButton(_("REFRESH"), "refresh", [&] { onRefresh(); });
	mMenu.addButton(_("INPUT MANUALLY"), "manual input", [&] { onManualInput(); });
	addBackButton();
}

void GuiWifi::load(std::vector<std::string> ssids)
{
	const bool stayOnButtons = mMenu.isCursorToButtons();

	mMenu.clear();

	if (ssids.size() == 0)
		mMenu.addEntry(_("NO WI-FI NETWORKS FOUND"), false, std::bind(&GuiWifi::onRefresh, this));
	else
	{
		const std::string connectedSsid = ApiSystem::getInstance()->getConnectedWifiSsid();

		for (size_t i = 0; i < ssids.size(); i++)
		{
			const auto& ssid = ssids[i];
			const std::string label = !connectedSsid.empty() && ssid == connectedSsid
				? ssid + " (" + _("CONNECTED") + ")"
				: ssid;

			mMenu.addEntry(label, false,
				[this, ssid]() { GuiWifi::onSave(ssid); },
				"", stayOnButtons && i == ssids.size() - 1);
		}
	}

	mMenu.updateSize();

	if (stayOnButtons)
		mMenu.setCursorToButtons();
	else
		mMenu.setCursorToList();

	mWaitingLoad = false;
}

void GuiWifi::onManualInput()
{
	if (Settings::getInstance()->getBool("UseOSK"))
		mWindow->pushGui(new GuiTextEditPopupKeyboard(mWindow, mTitle, mInitialData, [this](const std::string& value) { onSave(value); }, false));
	else
		mWindow->pushGui(new GuiTextEditPopup(mWindow, mTitle, mInitialData, [this](const std::string& value) { onSave(value); }, false));
}

void GuiWifi::onSave(const std::string& value)
{
	if (mWaitingLoad)
		return;

	if (!value.empty() && value == ApiSystem::getInstance()->getConnectedWifiSsid())
	{
		mWindow->pushGui(new GuiMsgBox(mWindow, _("ALREADY CONNECTED")));
		return;
	}

	mSaveFunction(value);
	delete this;
}

void GuiWifi::onRefresh()
{		
	Window* window = mWindow;

	mWindow->pushGui(new GuiLoading<std::vector<std::string>>(mWindow, _("SEARCHING WI-FI NETWORKS"), 
		[this, window](auto gui)
		{
			mWaitingLoad = true;
			return ApiSystem::getInstance()->getWifiNetworks(true);
		},
		[this, window](std::vector<std::string> ssids)
		{
			mWaitingLoad = false;
			load(ssids);
		}));	
}
