#if defined(HAVE_NETWORKMANAGER)

#include "NetworkManagerClient.h"

#include <systemd/sd-bus.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <thread>

namespace NetworkManager
{
	namespace
	{
		const char* const NM_SERVICE = "org.freedesktop.NetworkManager";
		const char* const NM_PATH = "/org/freedesktop/NetworkManager";
		const char* const NM_IFACE = "org.freedesktop.NetworkManager";
		const char* const DEVICE_IFACE = "org.freedesktop.NetworkManager.Device";
		const char* const WIRELESS_IFACE = "org.freedesktop.NetworkManager.Device.Wireless";
		const char* const AP_IFACE = "org.freedesktop.NetworkManager.AccessPoint";
		const char* const ACTIVE_IFACE = "org.freedesktop.NetworkManager.Connection.Active";
		const char* const IP4_IFACE = "org.freedesktop.NetworkManager.IP4Config";
		const char* const SETTINGS_PATH = "/org/freedesktop/NetworkManager/Settings";
		const char* const SETTINGS_IFACE = "org.freedesktop.NetworkManager.Settings";
		const char* const PROFILE_IFACE = "org.freedesktop.NetworkManager.Settings.Connection";
		const char* const PROPERTIES_IFACE = "org.freedesktop.DBus.Properties";

		// NMDeviceType
		constexpr uint32_t TYPE_ETHERNET = 1;
		constexpr uint32_t TYPE_WIFI = 2;

		// NMDeviceState
		constexpr uint32_t STATE_UNMANAGED = 10;
		constexpr uint32_t STATE_UNAVAILABLE = 20;
		constexpr uint32_t STATE_DISCONNECTED = 30;
		constexpr uint32_t STATE_ACTIVATED = 100;
		constexpr uint32_t STATE_FAILED = 120;

		// NMActiveConnectionState
		constexpr uint32_t ACTIVE_ACTIVATED = 2;

		// NM80211ApFlags / NM80211ApSecurityFlags
		constexpr uint32_t AP_FLAG_PRIVACY = 0x1;
		constexpr uint32_t SEC_KEY_MGMT_PSK = 0x100;
		constexpr uint32_t SEC_KEY_MGMT_SAE = 0x400;

		constexpr uint64_t USEC = 1000000ULL;
		constexpr uint64_t PROBE_TIMEOUT = 5 * USEC;
		constexpr uint64_t CALL_TIMEOUT = 30 * USEC;

		// ---------------------------------------------------------------- helpers

		class Bus
		{
		public:
			explicit Bus(uint64_t timeout = CALL_TIMEOUT)
			{
				if (sd_bus_open_system(&mBus) < 0)
					mBus = nullptr;
				else
					sd_bus_set_method_call_timeout(mBus, timeout);
			}
			~Bus() { if (mBus != nullptr) sd_bus_flush_close_unref(mBus); }
			Bus(const Bus&) = delete;
			Bus& operator=(const Bus&) = delete;

			sd_bus* get() const { return mBus; }
			explicit operator bool() const { return mBus != nullptr; }

		private:
			sd_bus* mBus = nullptr;
		};

		class Error
		{
		public:
			Error() = default;
			~Error() { sd_bus_error_free(&mError); }
			Error(const Error&) = delete;
			Error& operator=(const Error&) = delete;

			sd_bus_error* get() { return &mError; }
			std::string text(int code) const
			{
				if (sd_bus_error_is_set(&mError))
					return std::string(mError.name != nullptr ? mError.name : "error") + ": " + (mError.message != nullptr ? mError.message : "");

				return std::string("error ") + std::to_string(code);
			}

		private:
			sd_bus_error mError = SD_BUS_ERROR_NULL;
		};

		class Message
		{
		public:
			Message() = default;
			~Message() { sd_bus_message_unref(mMessage); }
			Message(const Message&) = delete;
			Message& operator=(const Message&) = delete;

			sd_bus_message** out() { return &mMessage; }
			sd_bus_message* get() const { return mMessage; }

		private:
			sd_bus_message* mMessage = nullptr;
		};

		void setError(std::string* target, const std::string& text)
		{
			if (target != nullptr)
				*target = text;
		}

		// ------------------------------------------------------------ properties

		bool getU32(sd_bus* bus, const std::string& path, const char* iface, const char* name, uint32_t& value)
		{
			Error error;
			return sd_bus_get_property_trivial(bus, NM_SERVICE, path.c_str(), iface, name, error.get(), 'u', &value) >= 0;
		}

		bool getBool(sd_bus* bus, const std::string& path, const char* iface, const char* name, bool& value)
		{
			Error error;
			int flag = 0;
			if (sd_bus_get_property_trivial(bus, NM_SERVICE, path.c_str(), iface, name, error.get(), 'b', &flag) < 0)
				return false;

			value = flag != 0;
			return true;
		}

		bool getInt64(sd_bus* bus, const std::string& path, const char* iface, const char* name, int64_t& value)
		{
			Error error;
			return sd_bus_get_property_trivial(bus, NM_SERVICE, path.c_str(), iface, name, error.get(), 'x', &value) >= 0;
		}

		// Properties of type 's' (the default) or 'o'. sd_bus_get_property_string() only reads 's'.
		bool getString(sd_bus* bus, const std::string& path, const char* iface, const char* name, std::string& value, const char* type = "s")
		{
			Error error;
			Message reply;
			if (sd_bus_get_property(bus, NM_SERVICE, path.c_str(), iface, name, error.get(), reply.out(), type) < 0)
				return false;

			const char* text = nullptr;
			if (sd_bus_message_read(reply.get(), type, &text) < 0)
				return false;

			value = text != nullptr ? text : "";
			return true;
		}

		bool hasObject(const std::string& path)
		{
			return !path.empty() && path != "/";
		}

		bool callSimple(sd_bus* bus, const std::string& path, const char* iface, const char* member, std::string* errorText)
		{
			Error error;
			int r = sd_bus_call_method(bus, NM_SERVICE, path.c_str(), iface, member, error.get(), nullptr, "");
			if (r < 0)
			{
				setError(errorText, error.text(r));
				return false;
			}

			return true;
		}

		// ------------------------------------------------------------- devices

		struct Device
		{
			std::string path;
			std::string iface;
			uint32_t type = 0;
			uint32_t state = 0;
			bool managed = true;
		};

		std::vector<Device> readDevices(sd_bus* bus)
		{
			std::vector<Device> devices;

			Error error;
			Message reply;
			if (sd_bus_call_method(bus, NM_SERVICE, NM_PATH, NM_IFACE, "GetDevices", error.get(), reply.out(), "") < 0)
				return devices;

			sd_bus_message* m = reply.get();
			if (sd_bus_message_enter_container(m, 'a', "o") < 0)
				return devices;

			std::vector<std::string> paths;
			const char* item = nullptr;
			while (sd_bus_message_read(m, "o", &item) > 0)
				paths.push_back(item != nullptr ? item : "");

			for (const auto& path : paths)
			{
				Device device;
				device.path = path;

				if (!getU32(bus, path, DEVICE_IFACE, "DeviceType", device.type))
					continue;

				getU32(bus, path, DEVICE_IFACE, "State", device.state);
				getString(bus, path, DEVICE_IFACE, "Interface", device.iface);
				getBool(bus, path, DEVICE_IFACE, "Managed", device.managed);
				devices.push_back(device);
			}

			return devices;
		}

		bool findDevice(sd_bus* bus, uint32_t type, Device& found)
		{
			for (const auto& device : readDevices(bus))
				if (device.type == type && device.managed && device.state != STATE_UNMANAGED)
				{
					found = device;
					return true;
				}

			return false;
		}

		// First address of an IP4Config object: AddressData is aa{sv}
		std::string readIp(sd_bus* bus, const std::string& deviceOrConfigPath, bool isDevice)
		{
			std::string configPath = deviceOrConfigPath;
			if (isDevice && (!getString(bus, deviceOrConfigPath, DEVICE_IFACE, "Ip4Config", configPath, "o") || !hasObject(configPath)))
				return std::string();

			Error error;
			Message reply;
			if (sd_bus_get_property(bus, NM_SERVICE, configPath.c_str(), IP4_IFACE, "AddressData", error.get(), reply.out(), "aa{sv}") < 0)
				return std::string();

			sd_bus_message* m = reply.get();
			if (sd_bus_message_enter_container(m, 'a', "a{sv}") < 0)
				return std::string();

			std::string address;
			int r = 0;
			while (address.empty() && (r = sd_bus_message_enter_container(m, 'a', "{sv}")) > 0)
			{
				while ((r = sd_bus_message_enter_container(m, 'e', "sv")) > 0)
				{
					const char* key = nullptr;
					if (sd_bus_message_read(m, "s", &key) < 0)
						return address;

					char type = 0;
					const char* contents = nullptr;
					if (sd_bus_message_peek_type(m, &type, &contents) < 0)
						return address;

					// sd-bus reuses the buffer behind `contents` as soon as the variant is entered.
					const std::string signature = contents != nullptr ? contents : "";
					const std::string name = key != nullptr ? key : "";

					if (sd_bus_message_enter_container(m, 'v', signature.c_str()) < 0)
						return address;

					if (name == "address" && signature == "s")
					{
						const char* text = nullptr;
						if (sd_bus_message_read(m, "s", &text) >= 0 && text != nullptr && address.empty())
							address = text;
					}
					else if (sd_bus_message_skip(m, signature.c_str()) < 0)
						return address;

					if (sd_bus_message_exit_container(m) < 0 || sd_bus_message_exit_container(m) < 0)
						return address;
				}

				if (r < 0 || sd_bus_message_exit_container(m) < 0)
					return address;
			}

			return address;
		}

		// ---------------------------------------------------------- access points

		struct RawAccessPoint
		{
			std::string path;
			std::string ssid;
			int strength = 0;
			uint32_t flags = 0;
			uint32_t wpaFlags = 0;
			uint32_t rsnFlags = 0;
		};

		enum class Security { Open, Psk, Sae, Unsupported };

		Security classify(const RawAccessPoint& ap)
		{
			const uint32_t both = ap.wpaFlags | ap.rsnFlags;

			if ((ap.flags & AP_FLAG_PRIVACY) == 0 && both == 0)
				return Security::Open;

			if (both & SEC_KEY_MGMT_PSK)
				return Security::Psk;   // includes WPA2/WPA3 transition networks

			if (ap.rsnFlags & SEC_KEY_MGMT_SAE)
				return Security::Sae;

			// WPA-Enterprise and WEP (privacy flag without WPA/RSN) cannot be set up from here
			return Security::Unsupported;
		}

		// Properties.GetAll of an access point: a{sv}
		bool readAccessPoint(sd_bus* bus, const std::string& path, RawAccessPoint& ap)
		{
			Error error;
			Message reply;
			if (sd_bus_call_method(bus, NM_SERVICE, path.c_str(), PROPERTIES_IFACE, "GetAll", error.get(), reply.out(), "s", AP_IFACE) < 0)
				return false;

			sd_bus_message* m = reply.get();
			ap.path = path;

			if (sd_bus_message_enter_container(m, 'a', "{sv}") < 0)
				return false;

			int r = 0;
			while ((r = sd_bus_message_enter_container(m, 'e', "sv")) > 0)
			{
				const char* key = nullptr;
				if (sd_bus_message_read(m, "s", &key) < 0)
					return false;

				char type = 0;
				const char* contents = nullptr;
				if (sd_bus_message_peek_type(m, &type, &contents) < 0)
					return false;

				const std::string signature = contents != nullptr ? contents : "";
				const std::string name = key != nullptr ? key : "";

				if (sd_bus_message_enter_container(m, 'v', signature.c_str()) < 0)
					return false;

				if (name == "Ssid" && signature == "ay")
				{
					const void* data = nullptr;
					size_t size = 0;
					if (sd_bus_message_read_array(m, 'y', &data, &size) < 0)
						return false;

					ap.ssid.assign(static_cast<const char*>(data), size);
				}
				else if (name == "Strength" && signature == "y")
				{
					uint8_t strength = 0;
					if (sd_bus_message_read(m, "y", &strength) < 0)
						return false;

					ap.strength = strength;
				}
				else if ((name == "Flags" || name == "WpaFlags" || name == "RsnFlags") && signature == "u")
				{
					uint32_t value = 0;
					if (sd_bus_message_read(m, "u", &value) < 0)
						return false;

					if (name == "Flags") ap.flags = value;
					else if (name == "WpaFlags") ap.wpaFlags = value;
					else ap.rsnFlags = value;
				}
				else if (sd_bus_message_skip(m, signature.c_str()) < 0)
					return false;

				if (sd_bus_message_exit_container(m) < 0 || sd_bus_message_exit_container(m) < 0)
					return false;
			}

			return r >= 0;
		}

		std::vector<RawAccessPoint> readAccessPoints(sd_bus* bus, const std::string& devicePath)
		{
			std::vector<RawAccessPoint> result;

			Error error;
			Message reply;
			if (sd_bus_call_method(bus, NM_SERVICE, devicePath.c_str(), WIRELESS_IFACE, "GetAllAccessPoints", error.get(), reply.out(), "") < 0)
				return result;

			sd_bus_message* m = reply.get();
			if (sd_bus_message_enter_container(m, 'a', "o") < 0)
				return result;

			std::vector<std::string> paths;
			const char* item = nullptr;
			while (sd_bus_message_read(m, "o", &item) > 0)
				paths.push_back(item != nullptr ? item : "");

			for (const auto& path : paths)
			{
				RawAccessPoint ap;
				if (readAccessPoint(bus, path, ap) && !ap.ssid.empty())   // hidden networks have no SSID to show
					result.push_back(ap);
			}

			return result;
		}

		void requestScan(sd_bus* bus, const std::string& devicePath)
		{
			int64_t before = 0;
			getInt64(bus, devicePath, WIRELESS_IFACE, "LastScan", before);

			Error error;
			Message call;
			if (sd_bus_message_new_method_call(bus, call.out(), NM_SERVICE, devicePath.c_str(), WIRELESS_IFACE, "RequestScan") < 0
				|| sd_bus_message_append(call.get(), "a{sv}", 0) < 0)
				return;

			// A refused scan (NetworkManager limits how often it is allowed) just means the results are recent enough.
			if (sd_bus_call(bus, call.get(), 0, error.get(), nullptr) < 0)
				return;

			const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(8);
			while (std::chrono::steady_clock::now() < deadline)
			{
				int64_t now = before;
				if (getInt64(bus, devicePath, WIRELESS_IFACE, "LastScan", now) && now != before)
					return;

				std::this_thread::sleep_for(std::chrono::milliseconds(300));
			}
		}

		// ---------------------------------------------------------------- profiles

		struct Profile
		{
			std::string path;
			std::string type;
			std::string ssid;
		};

		// Settings.Connection.GetSettings: a{sa{sv}}. Only what identifies a wifi profile is kept.
		bool readProfile(sd_bus* bus, const std::string& path, Profile& profile)
		{
			Error error;
			Message reply;
			if (sd_bus_call_method(bus, NM_SERVICE, path.c_str(), PROFILE_IFACE, "GetSettings", error.get(), reply.out(), "") < 0)
				return false;

			sd_bus_message* m = reply.get();
			profile.path = path;

			if (sd_bus_message_enter_container(m, 'a', "{sa{sv}}") < 0)
				return false;

			int r = 0;
			while ((r = sd_bus_message_enter_container(m, 'e', "sa{sv}")) > 0)
			{
				const char* section = nullptr;
				if (sd_bus_message_read(m, "s", &section) < 0)
					return false;

				const std::string sectionName = section != nullptr ? section : "";

				if (sd_bus_message_enter_container(m, 'a', "{sv}") < 0)
					return false;

				while ((r = sd_bus_message_enter_container(m, 'e', "sv")) > 0)
				{
					const char* key = nullptr;
					if (sd_bus_message_read(m, "s", &key) < 0)
						return false;

					char type = 0;
					const char* contents = nullptr;
					if (sd_bus_message_peek_type(m, &type, &contents) < 0)
						return false;

					const std::string signature = contents != nullptr ? contents : "";
					const std::string name = key != nullptr ? key : "";

					if (sd_bus_message_enter_container(m, 'v', signature.c_str()) < 0)
						return false;

					if (sectionName == "connection" && name == "type" && signature == "s")
					{
						const char* text = nullptr;
						if (sd_bus_message_read(m, "s", &text) < 0)
							return false;

						profile.type = text != nullptr ? text : "";
					}
					else if (sectionName == "802-11-wireless" && name == "ssid" && signature == "ay")
					{
						const void* data = nullptr;
						size_t size = 0;
						if (sd_bus_message_read_array(m, 'y', &data, &size) < 0)
							return false;

						profile.ssid.assign(static_cast<const char*>(data), size);
					}
					else if (sd_bus_message_skip(m, signature.c_str()) < 0)
						return false;

					if (sd_bus_message_exit_container(m) < 0 || sd_bus_message_exit_container(m) < 0)
						return false;
				}

				if (r < 0 || sd_bus_message_exit_container(m) < 0 || sd_bus_message_exit_container(m) < 0)
					return false;
			}

			return r >= 0;
		}

		std::vector<Profile> wifiProfiles(sd_bus* bus)
		{
			std::vector<Profile> profiles;

			Error error;
			Message reply;
			if (sd_bus_call_method(bus, NM_SERVICE, SETTINGS_PATH, SETTINGS_IFACE, "ListConnections", error.get(), reply.out(), "") < 0)
				return profiles;

			sd_bus_message* m = reply.get();
			if (sd_bus_message_enter_container(m, 'a', "o") < 0)
				return profiles;

			std::vector<std::string> paths;
			const char* item = nullptr;
			while (sd_bus_message_read(m, "o", &item) > 0)
				paths.push_back(item != nullptr ? item : "");

			for (const auto& path : paths)
			{
				Profile profile;
				if (readProfile(bus, path, profile) && profile.type == "802-11-wireless" && !profile.ssid.empty())
					profiles.push_back(profile);
			}

			return profiles;
		}

		bool deleteProfile(sd_bus* bus, const std::string& path, std::string* errorText)
		{
			return callSimple(bus, path, PROFILE_IFACE, "Delete", errorText);
		}

		// ---------------------------------------------------- connection settings

		bool appendString(sd_bus_message* m, const char* key, const char* value)
		{
			return sd_bus_message_open_container(m, 'e', "sv") >= 0
				&& sd_bus_message_append(m, "s", key) >= 0
				&& sd_bus_message_open_container(m, 'v', "s") >= 0
				&& sd_bus_message_append(m, "s", value) >= 0
				&& sd_bus_message_close_container(m) >= 0
				&& sd_bus_message_close_container(m) >= 0;
		}

		bool appendBool(sd_bus_message* m, const char* key, bool value)
		{
			return sd_bus_message_open_container(m, 'e', "sv") >= 0
				&& sd_bus_message_append(m, "s", key) >= 0
				&& sd_bus_message_open_container(m, 'v', "b") >= 0
				&& sd_bus_message_append(m, "b", value ? 1 : 0) >= 0
				&& sd_bus_message_close_container(m) >= 0
				&& sd_bus_message_close_container(m) >= 0;
		}

		bool appendBytes(sd_bus_message* m, const char* key, const std::string& value)
		{
			return sd_bus_message_open_container(m, 'e', "sv") >= 0
				&& sd_bus_message_append(m, "s", key) >= 0
				&& sd_bus_message_open_container(m, 'v', "ay") >= 0
				&& sd_bus_message_append_array(m, 'y', value.data(), value.size()) >= 0
				&& sd_bus_message_close_container(m) >= 0
				&& sd_bus_message_close_container(m) >= 0;
		}

		// Opens "e" "sa{sv}" and the dictionary inside it; closeSection() closes both.
		bool openSection(sd_bus_message* m, const char* name)
		{
			return sd_bus_message_open_container(m, 'e', "sa{sv}") >= 0
				&& sd_bus_message_append(m, "s", name) >= 0
				&& sd_bus_message_open_container(m, 'a', "{sv}") >= 0;
		}

		bool closeSection(sd_bus_message* m)
		{
			return sd_bus_message_close_container(m) >= 0 && sd_bus_message_close_container(m) >= 0;
		}

		// The connection of AddAndActivateConnection: a{sa{sv}}
		bool appendConnection(sd_bus_message* m, const std::string& ssid, Security security, const std::string& key)
		{
			if (sd_bus_message_open_container(m, 'a', "{sa{sv}}") < 0)
				return false;

			if (!openSection(m, "connection")
				|| !appendString(m, "id", ssid.c_str())
				|| !appendString(m, "type", "802-11-wireless")
				|| !appendBool(m, "autoconnect", true)
				|| !closeSection(m))
				return false;

			if (!openSection(m, "802-11-wireless")
				|| !appendBytes(m, "ssid", ssid)
				|| !appendString(m, "mode", "infrastructure")
				|| !closeSection(m))
				return false;

			if (security != Security::Open)
			{
				if (!openSection(m, "802-11-wireless-security")
					|| !appendString(m, "key-mgmt", security == Security::Sae ? "sae" : "wpa-psk")
					|| !appendString(m, "psk", key.c_str())
					|| !closeSection(m))
					return false;
			}

			return sd_bus_message_close_container(m) >= 0;
		}

		// "authentication failed" reasons of NMDeviceStateReason
		std::string describeFailure(sd_bus* bus, const std::string& devicePath)
		{
			Error error;
			Message reply;
			if (sd_bus_get_property(bus, NM_SERVICE, devicePath.c_str(), DEVICE_IFACE, "StateReason", error.get(), reply.out(), "(uu)") >= 0)
			{
				uint32_t state = 0;
				uint32_t reason = 0;
				if (sd_bus_message_read(reply.get(), "(uu)", &state, &reason) >= 0)
				{
					if (reason == 7 || reason == 9 || reason == 10 || reason == 11)
						return "authentication failed (wrong password?)";

					if (reason != 0)
						return "connection failed (reason " + std::to_string(reason) + ")";
				}
			}

			return "connection failed";
		}

		bool waitForActivation(sd_bus* bus, const std::string& activePath, const std::string& devicePath, std::string* errorText)
		{
			const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(45);

			while (std::chrono::steady_clock::now() < deadline)
			{
				uint32_t state = 0;
				if (!getU32(bus, activePath, ACTIVE_IFACE, "State", state))
				{
					// The active connection is gone: it was torn down because it failed.
					setError(errorText, describeFailure(bus, devicePath));
					return false;
				}

				if (state == ACTIVE_ACTIVATED)
					return true;

				if (state == 3 || state == 4) // deactivating, deactivated
				{
					setError(errorText, describeFailure(bus, devicePath));
					return false;
				}

				std::this_thread::sleep_for(std::chrono::milliseconds(300));
			}

			setError(errorText, "timeout while connecting");
			return false;
		}

		Ethernet::State mapState(uint32_t state)
		{
			if (state == STATE_UNAVAILABLE || state == STATE_UNMANAGED)
				return Ethernet::Unavailable;
			if (state == STATE_DISCONNECTED)
				return Ethernet::Disconnected;
			if (state == STATE_ACTIVATED)
				return Ethernet::Connected;
			if (state >= STATE_FAILED)
				return Ethernet::Failed;

			return Ethernet::Connecting;
		}
	}

	// --------------------------------------------------------------- public API

	bool isAvailable()
	{
		Bus bus(PROBE_TIMEOUT);
		if (!bus)
			return false;

		std::string version;
		return getString(bus.get(), NM_PATH, NM_IFACE, "Version", version);
	}

	bool primaryConnection(bool& wired, int& strength)
	{
		Bus bus(PROBE_TIMEOUT);
		std::string type, connection, accessPoint;
		if (!bus || !getString(bus.get(), NM_PATH, NM_IFACE, "PrimaryConnectionType", type))
			return false;

		wired = type == "802-3-ethernet";
		if (wired)
			return true;

		if (type != "802-11-wireless")
			return false;

		uint8_t value = 0;
		if (getString(bus.get(), NM_PATH, NM_IFACE, "PrimaryConnection", connection, "o") &&
			getString(bus.get(), connection, ACTIVE_IFACE, "SpecificObject", accessPoint, "o") && hasObject(accessPoint) &&
			sd_bus_get_property_trivial(bus.get(), NM_SERVICE, accessPoint.c_str(), AP_IFACE, "Strength", nullptr, 'y', &value) >= 0)
			strength = value;

		return true;
	}

	WifiStatus wifiStatus()
	{
		WifiStatus status;

		Bus bus(PROBE_TIMEOUT);
		if (!bus)
			return status;

		Device device;
		if (!findDevice(bus.get(), TYPE_WIFI, device))
			return status;

		status.present = true;
		getBool(bus.get(), NM_PATH, NM_IFACE, "WirelessEnabled", status.enabled);

		bool hardwareEnabled = true;
		if (getBool(bus.get(), NM_PATH, NM_IFACE, "WirelessHardwareEnabled", hardwareEnabled))
			status.hardwareBlocked = !hardwareEnabled;

		if (status.enabled && device.state == STATE_ACTIVATED)
		{
			std::string apPath;
			if (getString(bus.get(), device.path, WIRELESS_IFACE, "ActiveAccessPoint", apPath, "o") && hasObject(apPath))
			{
				RawAccessPoint ap;
				if (readAccessPoint(bus.get(), apPath, ap))
					status.connectedSsid = ap.ssid;
			}

			status.ip = readIp(bus.get(), device.path, true);
		}

		return status;
	}

	bool setWifiEnabled(bool enabled, std::string* error)
	{
		Bus bus;
		if (!bus)
		{
			setError(error, "cannot connect to the system bus");
			return false;
		}

		Error callError;
		int r = sd_bus_set_property(bus.get(), NM_SERVICE, NM_PATH, NM_IFACE, "WirelessEnabled", callError.get(), "b", enabled ? 1 : 0);
		if (r < 0)
		{
			setError(error, callError.text(r));
			return false;
		}

		return true;
	}

	std::vector<AccessPoint> accessPoints(bool scan)
	{
		std::vector<AccessPoint> result;

		Bus bus;
		if (!bus)
			return result;

		Device device;
		if (!findDevice(bus.get(), TYPE_WIFI, device))
			return result;

		if (scan)
			requestScan(bus.get(), device.path);

		std::string activeSsid;
		std::string activePath;
		if (getString(bus.get(), device.path, WIRELESS_IFACE, "ActiveAccessPoint", activePath, "o") && hasObject(activePath) && device.state == STATE_ACTIVATED)
		{
			RawAccessPoint active;
			if (readAccessPoint(bus.get(), activePath, active))
				activeSsid = active.ssid;
		}

		std::vector<std::string> saved;
		for (const auto& profile : wifiProfiles(bus.get()))
			saved.push_back(profile.ssid);

		// Several access points can share a name (mesh, repeaters): keep the strongest.
		std::map<std::string, AccessPoint> bySsid;
		for (const auto& raw : readAccessPoints(bus.get(), device.path))
		{
			const Security security = classify(raw);

			AccessPoint ap;
			ap.ssid = raw.ssid;
			ap.strength = raw.strength;
			ap.secured = security != Security::Open;
			ap.supported = security != Security::Unsupported;
			ap.connected = raw.ssid == activeSsid;
			ap.saved = std::find(saved.begin(), saved.end(), raw.ssid) != saved.end();

			auto found = bySsid.find(raw.ssid);
			if (found == bySsid.end() || found->second.strength < ap.strength)
				bySsid[raw.ssid] = ap;
		}

		for (const auto& entry : bySsid)
			result.push_back(entry.second);

		std::sort(result.begin(), result.end(), [](const AccessPoint& a, const AccessPoint& b)
		{
			if (a.connected != b.connected)
				return a.connected;

			return a.strength > b.strength;
		});

		return result;
	}

	bool connectWifi(const std::string& ssid, const std::string& key, std::string* error)
	{
		Bus bus;
		if (!bus)
		{
			setError(error, "cannot connect to the system bus");
			return false;
		}

		Device device;
		if (!findDevice(bus.get(), TYPE_WIFI, device))
		{
			setError(error, "no wireless adapter");
			return false;
		}

		const RawAccessPoint* chosen = nullptr;
		std::vector<RawAccessPoint> aps = readAccessPoints(bus.get(), device.path);
		for (const auto& ap : aps)
			if (ap.ssid == ssid && (chosen == nullptr || chosen->strength < ap.strength))
				chosen = &ap;

		if (chosen == nullptr)
		{
			setError(error, "network " + ssid + " is not in range");
			return false;
		}

		const Security security = classify(*chosen);
		if (security == Security::Unsupported)
		{
			setError(error, "unsupported security (WEP or WPA-Enterprise)");
			return false;
		}

		std::vector<Profile> existing;
		for (const auto& profile : wifiProfiles(bus.get()))
			if (profile.ssid == ssid)
				existing.push_back(profile);

		// A new password replaces whatever was saved for this network.
		if (!key.empty() && !existing.empty())
		{
			for (const auto& profile : existing)
				deleteProfile(bus.get(), profile.path, nullptr);

			existing.clear();
		}

		std::string activePath;
		std::string createdProfile;

		if (!existing.empty())
		{
			Error callError;
			Message reply;
			int r = sd_bus_call_method(bus.get(), NM_SERVICE, NM_PATH, NM_IFACE, "ActivateConnection", callError.get(), reply.out(),
				"ooo", existing.front().path.c_str(), device.path.c_str(), chosen->path.c_str());
			if (r < 0)
			{
				setError(error, callError.text(r));
				return false;
			}

			const char* active = nullptr;
			if (sd_bus_message_read(reply.get(), "o", &active) < 0 || active == nullptr)
			{
				setError(error, "bad reply from NetworkManager");
				return false;
			}
			activePath = active;
		}
		else
		{
			if (security != Security::Open && key.empty())
			{
				setError(error, "a password is needed");
				return false;
			}

			Message call;
			int r = sd_bus_message_new_method_call(bus.get(), call.out(), NM_SERVICE, NM_PATH, NM_IFACE, "AddAndActivateConnection");
			if (r >= 0 && !appendConnection(call.get(), ssid, security, key))
				r = -1;
			if (r >= 0)
				r = sd_bus_message_append(call.get(), "oo", device.path.c_str(), chosen->path.c_str());
			if (r < 0)
			{
				setError(error, "cannot build the connection");
				return false;
			}

			Error callError;
			Message reply;
			r = sd_bus_call(bus.get(), call.get(), 0, callError.get(), reply.out());
			if (r < 0)
			{
				setError(error, callError.text(r));
				return false;
			}

			const char* profile = nullptr;
			const char* active = nullptr;
			if (sd_bus_message_read(reply.get(), "oo", &profile, &active) < 0 || profile == nullptr || active == nullptr)
			{
				setError(error, "bad reply from NetworkManager");
				return false;
			}

			createdProfile = profile;
			activePath = active;
		}

		if (waitForActivation(bus.get(), activePath, device.path, error))
			return true;

		// Do not keep a profile whose password does not work.
		if (!createdProfile.empty())
			deleteProfile(bus.get(), createdProfile, nullptr);

		return false;
	}

	bool disconnectWifi(std::string* error)
	{
		Bus bus;
		if (!bus)
		{
			setError(error, "cannot connect to the system bus");
			return false;
		}

		Device device;
		if (!findDevice(bus.get(), TYPE_WIFI, device))
		{
			setError(error, "no wireless adapter");
			return false;
		}

		return callSimple(bus.get(), device.path, DEVICE_IFACE, "Disconnect", error);
	}

	bool forgetWifi(const std::string& ssid, std::string* error)
	{
		Bus bus;
		if (!bus)
		{
			setError(error, "cannot connect to the system bus");
			return false;
		}

		bool ok = true;
		for (const auto& profile : wifiProfiles(bus.get()))
			if (profile.ssid == ssid)
				ok = deleteProfile(bus.get(), profile.path, error) && ok;

		return ok;
	}

	std::vector<Ethernet> ethernetDevices()
	{
		std::vector<Ethernet> result;

		Bus bus(PROBE_TIMEOUT);
		if (!bus)
			return result;

		for (const auto& device : readDevices(bus.get()))
		{
			if (device.type != TYPE_ETHERNET || !device.managed || device.state == STATE_UNMANAGED)
				continue;

			Ethernet ethernet;
			ethernet.path = device.path;
			ethernet.iface = device.iface;
			ethernet.state = mapState(device.state);

			if (ethernet.state == Ethernet::Connected)
				ethernet.ip = readIp(bus.get(), device.path, true);

			result.push_back(ethernet);
		}

		return result;
	}

	bool connectEthernet(const std::string& devicePath, std::string* error)
	{
		Bus bus;
		if (!bus)
		{
			setError(error, "cannot connect to the system bus");
			return false;
		}

		// "/" as the connection lets NetworkManager pick (or create) the profile that fits the device.
		Error callError;
		int r = sd_bus_call_method(bus.get(), NM_SERVICE, NM_PATH, NM_IFACE, "ActivateConnection", callError.get(), nullptr,
			"ooo", "/", devicePath.c_str(), "/");
		if (r < 0)
		{
			setError(error, callError.text(r));
			return false;
		}

		// Activation goes on in the background: wait until the device settles.
		bool progressed = false;
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
		while (std::chrono::steady_clock::now() < deadline)
		{
			uint32_t state = 0;
			if (getU32(bus.get(), devicePath, DEVICE_IFACE, "State", state))
			{
				if (state == STATE_ACTIVATED)
					return true;

				if (state > STATE_DISCONNECTED && state < STATE_ACTIVATED)
					progressed = true;

				if (state >= STATE_FAILED || (progressed && state <= STATE_DISCONNECTED))
				{
					setError(error, "connection failed");
					return false;
				}
			}

			std::this_thread::sleep_for(std::chrono::milliseconds(300));
		}

		setError(error, "timeout while connecting");
		return false;
	}

	bool disconnectEthernet(const std::string& devicePath, std::string* error)
	{
		Bus bus;
		if (!bus)
		{
			setError(error, "cannot connect to the system bus");
			return false;
		}

		return callSimple(bus.get(), devicePath, DEVICE_IFACE, "Disconnect", error);
	}
}

#endif
