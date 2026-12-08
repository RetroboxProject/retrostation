#pragma once

// Thin client of BlueZ (bluetoothd) over the D-Bus system bus, written on top of
// sd-bus (libsystemd). It has no dependency on the rest of EmulationStation, so
// ApiSystem can use it where upstream calls the batocera-bluetooth script.

#if defined(HAVE_BLUEZ)

#include <atomic>
#include <chrono>
#include <functional>
#include <string>
#include <vector>

namespace Bluez
{
	struct Device
	{
		std::string path;                 // /org/bluez/hci0/dev_XX_XX_XX_XX_XX_XX
		std::string address;              // XX:XX:XX:XX:XX:XX
		std::string name;                 // Name property, empty when the device does not broadcast one
		std::string alias;                // Alias property (what the user sees in other tools)
		std::string icon;                 // Icon property (freedesktop icon name, e.g. input-gaming)
		std::vector<std::string> uuids;

		bool paired = false;
		bool trusted = false;
		bool connected = false;
		bool hasRssi = false;             // BlueZ only keeps RSSI while the device is in range

		std::string displayName() const;  // alias, else name, else address
		bool isInput() const;             // gamepad, keyboard, mouse...
		std::string guiType() const;      // icon name used by the menus: audio, joystick, keyboard, mouse, unknown
	};

	// bluetoothd answers on the system bus and there is at least one adapter.
	bool isAvailable();

	// State and power of the first adapter.
	bool isPowered();
	bool setPowered(bool powered, std::string* error = nullptr);

	// Every device BlueZ knows about (paired and discovered).
	std::vector<Device> listDevices();

	// Scans until `stop` is set or `timeout` expires. `onPoll` receives the devices
	// BlueZ knows about, about twice a second; it may block (to pair, for instance).
	// The adapter is powered on if needed. Returns false when the scan could not start.
	bool discover(std::chrono::seconds timeout, const std::atomic<bool>& stop,
	              const std::function<void(const std::vector<Device>&)>& onPoll,
	              std::string* error = nullptr);

	// Pair (with a built-in agent that accepts everything and answers 0000 to PIN
	// requests), trust and connect. Succeeds when the device ends up paired and trusted:
	// a failed connection is not an error, a trusted device connects by itself later.
	bool pair(const std::string& address, std::string* error = nullptr);

	bool connect(const std::string& address, std::string* error = nullptr);
	bool disconnect(const std::string& address, std::string* error = nullptr);
	bool remove(const std::string& address, std::string* error = nullptr);
	bool removeAllPaired(std::string* error = nullptr);
}

#endif
