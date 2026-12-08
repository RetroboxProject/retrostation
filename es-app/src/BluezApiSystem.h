#pragma once

#if defined(HAVE_BLUEZ)

#include "ApiSystem.h"

#include <atomic>

// ApiSystem for a regular Linux desktop: the Bluetooth entries talk to BlueZ through
// D-Bus instead of the batocera-bluetooth script, which does not exist there.
class BluezApiSystem : public ApiSystem
{
public:
	BluezApiSystem() { }

	bool isScriptingSupported(ScriptId script) override;

	bool enableBluetooth() override;
	bool disableBluetooth() override;
	void startBluetoothLiveDevices(const std::function<void(const std::string)>& func) override;
	void stopBluetoothLiveDevices() override;
	bool pairBluetoothDevice(const std::string& deviceName) override;
	bool connectBluetoothDevice(const std::string& deviceName) override;
	bool disconnectBluetoothDevice(const std::string& deviceName) override;
	bool removeBluetoothDevice(const std::string& deviceName) override;
	bool forgetBluetoothControllers() override;
	std::vector<std::string> getPairedBluetoothDeviceList() override;
	bool scanNewBluetooth(const std::function<void(const std::string)>& func = nullptr) override;

private:
	std::atomic<bool> mStopLiveDevices{ false };
};

#endif
