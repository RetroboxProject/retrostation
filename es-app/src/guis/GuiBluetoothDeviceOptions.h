#pragma once

#include "guis/GuiSettings.h"

#include <functional>

class GuiBluetoothDeviceOptions : public GuiSettings
{
public:
    GuiBluetoothDeviceOptions(Window* window, const std::string& id, const std::string& name, bool isConnected, std::function<void()> onComplete);

protected:
    void back() override { if (!mWaitingLoad) GuiSettings::back(); }

private:
    void onForgetDevice();
    void onConnectDevice();
    void onDisconnectDevice();

    std::string mId;
    std::string mName;
    bool mIsConnected;
    bool mWaitingLoad;
    std::function<void()> mOnComplete; // Callback to be called after action
};
