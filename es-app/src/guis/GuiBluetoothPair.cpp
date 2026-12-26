#include "guis/GuiBackup.h"
#include "guis/GuiMsgBox.h"
#include "Window.h"
#include <string>
#include "Log.h"
#include "Settings.h"
#include "ApiSystem.h"
#include "LocaleES.h"
#include "GuiBluetoothPair.h"
#include "GuiLoading.h"

GuiBluetoothPair* GuiBluetoothPair::Instance = nullptr;

GuiBluetoothPair::GuiBluetoothPair(Window* window) : GuiSettings(window, _("PAIR A BLUETOOTH DEVICE"), "-----"), mBusyAnim(window)
{
	if (!isPage())
	{
		// (it does not grow with what is found)
		mMenu.addButton(_("CANCEL"), "back", [this] { back(); });
		mMenu.setSize(mMenu.getSize().x(), Renderer::getScreenHeight() * 0.60f);
	}

	mBusyAnim.setText(_("SCANNING BLUETOOTH"));
	mBusyAnim.setSize(mMenu.getSize());

	Instance = this;
	mThread = new std::thread(&GuiBluetoothPair::loadDevicesAsync, this);
}

GuiBluetoothPair::~GuiBluetoothPair()
{
	Instance = nullptr;
	ApiSystem::getInstance()->stopBluetoothLiveDevices();
}

void GuiBluetoothPair::render(const Transform4x4f& parentTrans)
{
	GuiSettings::render(parentTrans);

	if (mMenu.size() == 0 && !mIsPairing && !isMoving())
		mBusyAnim.render(parentTrans * mMenu.getTransform());
}

void GuiBluetoothPair::loadDevicesAsync()
{
	Window* window = mWindow;

	ApiSystem::getInstance()->startBluetoothLiveDevices([window](const std::string deviceInfo)
	{
		if (Instance != nullptr && Utils::String::startsWith(deviceInfo, "<device "))
		{
			auto id = Utils::String::extractString(deviceInfo, "id=\"", "\"", false);
			auto name = Utils::String::extractString(deviceInfo, "name=\"", "\"", false);
			auto status = Utils::String::extractString(deviceInfo, "status=\"", "\"", false);
			auto type = Utils::String::extractString(deviceInfo, "type=\"", "\"", false);

			window->postToUiThread([id, name, status, type]
			{
				if (Instance == nullptr || Instance->mIsPairing)
					return;

				if (status == "removed")
					Instance->mMenu.removeEntry(id, false);
				else
				{
					std::string icon = type.empty() ? "unknown" : type;
					Instance->mMenu.addWithDescription(name, id, nullptr, [id]()
					{
						if (Instance != nullptr)
							Instance->onPairDevice(id);
					}, icon, false, false, id, false);
				}
			});
		}
	});	
}

std::vector<HelpPrompt> GuiBluetoothPair::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts = mMenu.getHelpPrompts();
	prompts.push_back(HelpPrompt(BUTTON_BACK, _("CANCEL")));
	prompts.push_back(HelpPrompt(BUTTON_OK, _("PAIR")));
	return prompts;
}

void GuiBluetoothPair::onPairDevice(const std::string& macAddress)
{
	mIsPairing = true;

	Window* window = mWindow;

	window->pushGui(new GuiLoading<bool>(window, _("PLEASE WAIT"), [this, window, macAddress](auto gui)
	{
		return ApiSystem::getInstance()->pairBluetoothDevice(macAddress);
	}, [this](bool ret)
	{
		mIsPairing = false;

		if (ret)
			back();
	}));
}
