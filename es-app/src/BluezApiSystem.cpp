#if defined(HAVE_BLUEZ)

#include "BluezApiSystem.h"
#include "BluezBluetooth.h"
#include "Log.h"
#include "LocaleES.h"
#include "utils/StringUtil.h"

#include <chrono>
#include <map>
#include <set>

namespace
{
	// The menus read these lines with Utils::String::extractString between double
	// quotes, so a quote or a line break inside a name would cut or split the entry.
	std::string clean(const std::string& text)
	{
		std::string result = text;
		for (auto& c : result)
			if (c == '"')
				c = '\'';
			else if (c == '\n' || c == '\r' || c == '\t')
				c = ' ';

		return result;
	}

	std::string deviceLine(const Bluez::Device& device, const std::string& extra)
	{
		return "<device id=\"" + device.address + "\" name=\"" + clean(device.displayName()) + "\" type=\"" + device.guiType() + "\" " + extra + "/>";
	}

	bool report(const char* action, bool ok, const std::string& error)
	{
		if (!ok)
			LOG(LogError) << "Bluetooth: " << action << " failed: " << error;

		return ok;
	}
}

bool BluezApiSystem::isScriptingSupported(ScriptId script)
{
	if (script == ApiSystem::BLUETOOTH)
		return Bluez::isAvailable();

	return ApiSystem::isScriptingSupported(script);
}

bool BluezApiSystem::enableBluetooth()
{
	std::string error;
	return report("power on", Bluez::setPowered(true, &error), error);
}

bool BluezApiSystem::disableBluetooth()
{
	std::string error;
	return report("power off", Bluez::setPowered(false, &error), error);
}

// Announces the devices in range that are not paired yet, as <device ... status="added|removed"/>
// lines, until stopBluetoothLiveDevices() is called (or five minutes pass).
void BluezApiSystem::startBluetoothLiveDevices(const std::function<void(const std::string)>& func)
{
	mStopLiveDevices = false;

	std::map<std::string, Bluez::Device> announced;

	std::string error;
	bool ok = Bluez::discover(std::chrono::minutes(5), mStopLiveDevices, [&](const std::vector<Bluez::Device>& devices)
	{
		std::set<std::string> visible;

		for (const auto& device : devices)
		{
			// Without a name it is a beacon or a phone passing by; without RSSI it is only cached.
			if (device.paired || !device.hasRssi || device.name.empty())
				continue;

			visible.insert(device.address);

			if (announced.find(device.address) == announced.end())
			{
				announced[device.address] = device;
				func(deviceLine(device, "status=\"added\""));
			}
		}

		for (auto it = announced.begin(); it != announced.end(); )
		{
			if (visible.find(it->first) == visible.end())
			{
				func(deviceLine(it->second, "status=\"removed\""));
				it = announced.erase(it);
			}
			else
				++it;
		}
	}, &error);

	report("scan", ok, error);
}

void BluezApiSystem::stopBluetoothLiveDevices()
{
	mStopLiveDevices = true;
}

bool BluezApiSystem::pairBluetoothDevice(const std::string& deviceName)
{
	std::string error;
	return report("pair", Bluez::pair(deviceName, &error), error);
}

bool BluezApiSystem::connectBluetoothDevice(const std::string& deviceName)
{
	std::string error;
	return report("connect", Bluez::connect(deviceName, &error), error);
}

bool BluezApiSystem::disconnectBluetoothDevice(const std::string& deviceName)
{
	std::string error;
	return report("disconnect", Bluez::disconnect(deviceName, &error), error);
}

bool BluezApiSystem::removeBluetoothDevice(const std::string& deviceName)
{
	std::string error;
	return report("remove", Bluez::remove(deviceName, &error), error);
}

bool BluezApiSystem::forgetBluetoothControllers()
{
	std::string error;
	return report("remove all", Bluez::removeAllPaired(&error), error);
}

std::vector<std::string> BluezApiSystem::getPairedBluetoothDeviceList()
{
	std::vector<std::string> lines;

	for (const auto& device : Bluez::listDevices())
		if (device.paired)
			lines.push_back(deviceLine(device, std::string("connected=\"") + (device.connected ? "yes" : "no") + "\""));

	return lines;
}

// "Pair Bluetooth pads automatically": scans for input devices (pads, keyboards, mice) and
// pairs each one as it shows up. It stops after 30 seconds, or 5 seconds after the last
// successful pairing, so a second pad can still be picked up.
bool BluezApiSystem::scanNewBluetooth(const std::function<void(const std::string)>& func)
{
	auto notify = [&func](const std::string& text) { if (func != nullptr) func(text); };

	std::set<std::string> tried;
	std::atomic<bool> stop{ false };
	int paired = 0;
	auto lastPaired = std::chrono::steady_clock::now();

	notify(_("Searching for controllers..."));

	std::string error;
	bool ok = Bluez::discover(std::chrono::seconds(30), stop, [&](const std::vector<Bluez::Device>& devices)
	{
		for (const auto& device : devices)
		{
			if (device.paired || !device.hasRssi || !device.isInput() || tried.count(device.address) != 0)
				continue;

			tried.insert(device.address);
			const std::string name = device.displayName();

			notify(Utils::String::format(_("Pairing %s...").c_str(), name.c_str()));

			std::string pairError;
			if (report("pair", Bluez::pair(device.address, &pairError), pairError))
			{
				paired++;
				lastPaired = std::chrono::steady_clock::now();
				notify(Utils::String::format(_("%s paired").c_str(), name.c_str()));
			}
			else
				notify(Utils::String::format(_("Could not pair %s").c_str(), name.c_str()));
		}

		if (paired > 0 && std::chrono::steady_clock::now() - lastPaired > std::chrono::seconds(5))
			stop = true;
	}, &error);

	report("scan", ok, error);
	return ok && paired > 0;
}

#endif
