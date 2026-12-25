#pragma once

// Thin client of NetworkManager over the D-Bus system bus, written on top of sd-bus
// (libsystemd). Like BluezBluetooth it has no dependency on the rest of
// EmulationStation. Every function opens its own connection, so any of them can be
// called from any thread; the ones that wait (scan, connect) are meant for a worker thread.

#if defined(HAVE_NETWORKMANAGER)

#include <string>
#include <vector>

namespace NetworkManager
{
	struct AccessPoint
	{
		std::string ssid;
		int strength = 0;          // 0-100
		bool secured = false;
		bool supported = true;     // false for WEP and WPA-Enterprise, which cannot be set up from here
		bool connected = false;
		bool saved = false;        // NetworkManager already has a profile for this SSID
	};

	struct WifiStatus
	{
		bool present = false;          // there is a wireless device
		bool enabled = false;          // the radio is on
		bool hardwareBlocked = false;  // a hardware switch has it off
		std::string connectedSsid;     // empty when not connected
		std::string ip;
	};

	struct Ethernet
	{
		enum State { Unavailable, Disconnected, Connecting, Connected, Failed };

		std::string path;
		std::string iface;
		State state = Unavailable;     // Unavailable is what NetworkManager reports without a cable
		std::string ip;
	};

	// NetworkManager answers on the system bus.
	bool isAvailable();

	// The connection that everything goes out by, when it is a cable or a Wi-Fi: `strength` (0-100) is only set for the Wi-Fi
	bool primaryConnection(bool& wired, int& strength);

	WifiStatus wifiStatus();
	bool setWifiEnabled(bool enabled, std::string* error = nullptr);

	// Networks in range, strongest first, the connected one on top. With `scan` it asks the
	// adapter for a fresh scan and waits for it (a few seconds at most).
	std::vector<AccessPoint> accessPoints(bool scan);

	// Joins a network and waits for the result. `key` is the WPA/WPA3 passphrase; leave it
	// empty for open networks and for networks that already have a profile. A new key
	// replaces the profile that was saved. A profile created by a failed attempt is removed,
	// so a wrong password is not kept.
	bool connectWifi(const std::string& ssid, const std::string& key, std::string* error = nullptr);
	bool disconnectWifi(std::string* error = nullptr);
	bool forgetWifi(const std::string& ssid, std::string* error = nullptr);

	std::vector<Ethernet> ethernetDevices();
	bool connectEthernet(const std::string& devicePath, std::string* error = nullptr);
	bool disconnectEthernet(const std::string& devicePath, std::string* error = nullptr);
}

#endif
