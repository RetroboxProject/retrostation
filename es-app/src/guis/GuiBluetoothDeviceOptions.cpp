#include "GuiBluetoothDeviceOptions.h"
#include "guis/GuiMsgBox.h"
#include "GuiLoading.h"
#include "ApiSystem.h"

GuiBluetoothDeviceOptions::GuiBluetoothDeviceOptions(Window* window, const std::string& id, const std::string& name, bool isConnected, std::function<void()> onComplete)
    : GuiSettings(window, _("DEVICE OPTIONS"), "-----"), mId(id), mName(name), mIsConnected(isConnected), mWaitingLoad(false), mOnComplete(onComplete)
{
    mMenu.setSubTitle(name);

    if (mIsConnected)
    {
        mMenu.addButton(_("DISCONNECT"), "disconnect", [&] { onDisconnectDevice(); });
    }
    else
    {
        mMenu.addButton(_("CONNECT"), "connect", [&] { onConnectDevice(); });
    }
    mMenu.addButton(_("FORGET"), "forget", [&] { onForgetDevice(); });
    addBackButton();
}

void GuiBluetoothDeviceOptions::onForgetDevice()
{
    if (mWaitingLoad)
        return;

    Window* window = mWindow;
    window->pushGui(new GuiMsgBox(window, Utils::String::format(_("Are you sure you want to forget '%s'?").c_str(), mName.c_str()),
        _("YES"), [this, window]
        {             
            window->pushGui(new GuiLoading<bool>(window, _("PLEASE WAIT"),
                [this, window](auto gui)
                {
                    mWaitingLoad = true;
                    return ApiSystem::getInstance()->removeBluetoothDevice(mId);
                },
                [this, window](bool ret)
                {
                    mWaitingLoad = false;
                    if (mOnComplete) mOnComplete();
                    delete this;
                }));
        },
        _("NO"), nullptr));
}

void GuiBluetoothDeviceOptions::onConnectDevice()
{
    if (mWaitingLoad)
        return;

    Window* window = mWindow;
    window->pushGui(new GuiMsgBox(window, Utils::String::format(_("Are you sure you want to connect to '%s'?").c_str(), mName.c_str()),
        _("YES"), [this, window]
        {             
            window->pushGui(new GuiLoading<bool>(window, _("PLEASE WAIT"),
                [this, window](auto gui)
                {
                    mWaitingLoad = true;
                    return ApiSystem::getInstance()->connectBluetoothDevice(mId);
                },
                [this, window](bool ret)
                {
                    mWaitingLoad = false;
                    if (mOnComplete) mOnComplete();
                    delete this;
                }));
        },
        _("NO"), nullptr));
}

void GuiBluetoothDeviceOptions::onDisconnectDevice()
{
    if (mWaitingLoad)
        return;

    Window* window = mWindow;
    window->pushGui(new GuiMsgBox(window, Utils::String::format(_("Are you sure you want to disconnect '%s'?").c_str(), mName.c_str()),
        _("YES"), [this, window]
        {             
            window->pushGui(new GuiLoading<bool>(window, _("PLEASE WAIT"),
                [this, window](auto gui)
                {
                    mWaitingLoad = true;
                    return ApiSystem::getInstance()->disconnectBluetoothDevice(mId);
                },
                [this, window](bool ret)
                {
                    mWaitingLoad = false;
                    if (mOnComplete) mOnComplete();
                    delete this;
                }));
        },
        _("NO"), nullptr));
}
