#if defined(HAVE_BLUEZ)

#include "BluezBluetooth.h"

#include <systemd/sd-bus.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <thread>

namespace Bluez
{
	namespace
	{
		const char* const BLUEZ_SERVICE = "org.bluez";
		const char* const ADAPTER_IFACE = "org.bluez.Adapter1";
		const char* const DEVICE_IFACE = "org.bluez.Device1";
		const char* const AGENT_MANAGER_IFACE = "org.bluez.AgentManager1";
		const char* const AGENT_PATH = "/org/retrobox/bluez/agent";

		const char* const HID_UUID = "00001124-0000-1000-8000-00805f9b34fb";
		const char* const HOG_UUID = "00001812-0000-1000-8000-00805f9b34fb";

		constexpr uint64_t USEC = 1000000ULL;
		constexpr uint64_t PROBE_TIMEOUT = 5 * USEC;      // is bluetoothd there?
		constexpr uint64_t CALL_TIMEOUT = 30 * USEC;      // Connect, Disconnect...
		constexpr uint64_t PAIR_TIMEOUT = 60 * USEC;

		// ---------------------------------------------------------------- helpers

		class Bus
		{
		public:
			Bus() { if (sd_bus_open_system(&mBus) < 0) mBus = nullptr; }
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
			bool is(const char* name) const { return sd_bus_error_has_name(&mError, name) != 0; }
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

		std::string upper(std::string text)
		{
			std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return (char)std::toupper(c); });
			return text;
		}

		// Plain method call without arguments, with an explicit timeout.
		int callNoArgs(sd_bus* bus, const char* path, const char* iface, const char* member, uint64_t timeout, Message* reply, Error& error)
		{
			Message call;
			int r = sd_bus_message_new_method_call(bus, call.out(), BLUEZ_SERVICE, path, iface, member);
			if (r < 0)
				return r;

			return sd_bus_call(bus, call.get(), timeout, error.get(), reply != nullptr ? reply->out() : nullptr);
		}

		// Method call taking one object path.
		int callWithPath(sd_bus* bus, const char* path, const char* iface, const char* member, const std::string& arg, uint64_t timeout, Error& error)
		{
			Message call;
			int r = sd_bus_message_new_method_call(bus, call.out(), BLUEZ_SERVICE, path, iface, member);
			if (r < 0)
				return r;

			r = sd_bus_message_append(call.get(), "o", arg.c_str());
			if (r < 0)
				return r;

			return sd_bus_call(bus, call.get(), timeout, error.get(), nullptr);
		}

		// ------------------------------------------------------- object model

		struct Adapter
		{
			std::string path;
			bool powered = false;
		};

		struct State
		{
			std::vector<Adapter> adapters;
			std::vector<Device> devices;
		};

		// Reads the value of a property variant that was just entered. `contents` is its signature.
		int readDeviceProperty(sd_bus_message* m, Device& device, const std::string& key, const char* contents)
		{
			const std::string type = contents;
			const char* text = nullptr;
			int flag = 0;
			int r = 0;

			if (type == "s" && (key == "Address" || key == "Name" || key == "Alias" || key == "Icon"))
			{
				r = sd_bus_message_read(m, "s", &text);
				if (r < 0)
					return r;

				std::string value = text != nullptr ? text : "";
				if (key == "Address") device.address = value;
				else if (key == "Name") device.name = value;
				else if (key == "Alias") device.alias = value;
				else device.icon = value;
			}
			else if (type == "b" && (key == "Paired" || key == "Trusted" || key == "Connected"))
			{
				r = sd_bus_message_read(m, "b", &flag);
				if (r < 0)
					return r;

				if (key == "Paired") device.paired = flag != 0;
				else if (key == "Trusted") device.trusted = flag != 0;
				else device.connected = flag != 0;
			}
			else if (type == "n" && key == "RSSI")
			{
				int16_t rssi = 0;
				r = sd_bus_message_read(m, "n", &rssi);
				if (r < 0)
					return r;

				device.hasRssi = true;
			}
			else if (type == "as" && key == "UUIDs")
			{
				r = sd_bus_message_enter_container(m, 'a', "s");
				if (r < 0)
					return r;

				while ((r = sd_bus_message_read(m, "s", &text)) > 0)
					device.uuids.push_back(text != nullptr ? text : "");

				if (r < 0)
					return r;

				r = sd_bus_message_exit_container(m);
				if (r < 0)
					return r;
			}
			else
			{
				r = sd_bus_message_skip(m, contents);
				if (r < 0)
					return r;
			}

			return 0;
		}

		int readAdapterProperty(sd_bus_message* m, Adapter& adapter, const std::string& key, const char* contents)
		{
			if (key == "Powered" && std::string(contents) == "b")
			{
				int flag = 0;
				int r = sd_bus_message_read(m, "b", &flag);
				if (r < 0)
					return r;

				adapter.powered = flag != 0;
				return 0;
			}

			return sd_bus_message_skip(m, contents);
		}

		// Reads the dictionary of properties of one interface: a{sv}
		int readProperties(sd_bus_message* m, const std::string& iface, Device& device, Adapter& adapter)
		{
			int r = sd_bus_message_enter_container(m, 'a', "{sv}");
			if (r < 0)
				return r;

			while ((r = sd_bus_message_enter_container(m, 'e', "sv")) > 0)
			{
				const char* key = nullptr;
				r = sd_bus_message_read(m, "s", &key);
				if (r < 0)
					return r;

				char type = 0;
				const char* contents = nullptr;
				r = sd_bus_message_peek_type(m, &type, &contents);
				if (r < 0)
					return r;

				// sd-bus reuses the buffer behind `contents` as soon as the variant is entered.
				const std::string signature = contents != nullptr ? contents : "";
				const std::string name = key != nullptr ? key : "";

				r = sd_bus_message_enter_container(m, 'v', signature.c_str());
				if (r < 0)
					return r;

				if (iface == DEVICE_IFACE)
					r = readDeviceProperty(m, device, name, signature.c_str());
				else if (iface == ADAPTER_IFACE)
					r = readAdapterProperty(m, adapter, name, signature.c_str());
				else
					r = sd_bus_message_skip(m, signature.c_str());

				if (r < 0)
					return r;

				r = sd_bus_message_exit_container(m); // v
				if (r < 0)
					return r;

				r = sd_bus_message_exit_container(m); // e
				if (r < 0)
					return r;
			}

			if (r < 0)
				return r;

			return sd_bus_message_exit_container(m);
		}

		// GetManagedObjects() of the BlueZ root: a{oa{sa{sv}}}
		int readState(sd_bus* bus, State& state, uint64_t timeout, std::string* errorText)
		{
			Error error;
			Message reply;

			int r = callNoArgs(bus, "/", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects", timeout, &reply, error);
			if (r < 0)
			{
				setError(errorText, error.text(r));
				return r;
			}

			sd_bus_message* m = reply.get();

			r = sd_bus_message_enter_container(m, 'a', "{oa{sa{sv}}}");
			if (r < 0)
				return r;

			while ((r = sd_bus_message_enter_container(m, 'e', "oa{sa{sv}}")) > 0)
			{
				const char* path = nullptr;
				r = sd_bus_message_read(m, "o", &path);
				if (r < 0)
					return r;

				Device device;
				Adapter adapter;
				bool isDevice = false;
				bool isAdapter = false;

				r = sd_bus_message_enter_container(m, 'a', "{sa{sv}}");
				if (r < 0)
					return r;

				while ((r = sd_bus_message_enter_container(m, 'e', "sa{sv}")) > 0)
				{
					const char* iface = nullptr;
					r = sd_bus_message_read(m, "s", &iface);
					if (r < 0)
						return r;

					std::string ifaceName = iface != nullptr ? iface : "";
					isDevice |= ifaceName == DEVICE_IFACE;
					isAdapter |= ifaceName == ADAPTER_IFACE;

					r = readProperties(m, ifaceName, device, adapter);
					if (r < 0)
						return r;

					r = sd_bus_message_exit_container(m); // e
					if (r < 0)
						return r;
				}

				if (r < 0)
					return r;

				r = sd_bus_message_exit_container(m); // a{sa{sv}}
				if (r < 0)
					return r;

				r = sd_bus_message_exit_container(m); // e
				if (r < 0)
					return r;

				if (isAdapter)
				{
					adapter.path = path != nullptr ? path : "";
					state.adapters.push_back(adapter);
				}

				if (isDevice)
				{
					device.path = path != nullptr ? path : "";
					state.devices.push_back(device);
				}
			}

			if (r < 0)
				return r;

			return sd_bus_message_exit_container(m);
		}

		const Device* findDevice(const State& state, const std::string& address)
		{
			const std::string wanted = upper(address);
			for (const auto& device : state.devices)
				if (upper(device.address) == wanted)
					return &device;

			return nullptr;
		}

		// "/org/bluez/hci0/dev_XX..." -> "/org/bluez/hci0"
		std::string adapterOf(const Device& device)
		{
			const auto slash = device.path.rfind('/');
			return slash == std::string::npos || slash == 0 ? std::string() : device.path.substr(0, slash);
		}

		// Opens the bus and finds `address`.
		bool openAndFind(const std::string& address, Bus& bus, State& state, Device& device, std::string* errorText)
		{
			if (!bus)
			{
				setError(errorText, "cannot connect to the system bus");
				return false;
			}

			if (readState(bus.get(), state, CALL_TIMEOUT, errorText) < 0)
			{
				if (errorText != nullptr && errorText->empty())
					*errorText = "cannot read the BlueZ objects";
				return false;
			}

			const Device* found = findDevice(state, address);
			if (found == nullptr)
			{
				setError(errorText, "device " + address + " is not known to BlueZ");
				return false;
			}

			device = *found;
			return true;
		}

		bool powerAdapter(sd_bus* bus, const std::string& adapterPath, bool powered, std::string* errorText)
		{
			Error error;
			int r = sd_bus_set_property(bus, BLUEZ_SERVICE, adapterPath.c_str(), ADAPTER_IFACE, "Powered", error.get(), "b", powered ? 1 : 0);

			if (r < 0 && powered)
			{
				// A soft-blocked radio refuses to power on: unblock it and try once more.
				if (system("rfkill unblock bluetooth >/dev/null 2>&1") == 0)
				{
					Error retryError;
					r = sd_bus_set_property(bus, BLUEZ_SERVICE, adapterPath.c_str(), ADAPTER_IFACE, "Powered", retryError.get(), "b", 1);
					if (r < 0)
					{
						setError(errorText, retryError.text(r));
						return false;
					}
					return true;
				}
			}

			if (r < 0)
			{
				setError(errorText, error.text(r));
				return false;
			}

			return true;
		}

		// ------------------------------------------------------- pairing agent
		//
		// Registered on the very connection that calls Pair(): BlueZ then uses it for that
		// request and any agent of the desktop session (bluedevil, GNOME) is left alone.
		// It has no display and no keyboard: it accepts confirmations and answers 0000 to
		// PIN requests, which is what gamepads and headsets need.

		int agentOk(sd_bus_message* m, void*, sd_bus_error*)
		{
			return sd_bus_reply_method_return(m, nullptr);
		}

		int agentPinCode(sd_bus_message* m, void*, sd_bus_error*)
		{
			return sd_bus_reply_method_return(m, "s", "0000");
		}

		int agentPasskey(sd_bus_message* m, void*, sd_bus_error*)
		{
			return sd_bus_reply_method_return(m, "u", (uint32_t)0);
		}

		const sd_bus_vtable AGENT_VTABLE[] =
		{
			SD_BUS_VTABLE_START(0),
			SD_BUS_METHOD("Release", "", "", agentOk, 0),
			SD_BUS_METHOD("RequestPinCode", "o", "s", agentPinCode, 0),
			SD_BUS_METHOD("DisplayPinCode", "os", "", agentOk, 0),
			SD_BUS_METHOD("RequestPasskey", "o", "u", agentPasskey, 0),
			SD_BUS_METHOD("DisplayPasskey", "ouq", "", agentOk, 0),
			SD_BUS_METHOD("RequestConfirmation", "ou", "", agentOk, 0),
			SD_BUS_METHOD("RequestAuthorization", "o", "", agentOk, 0),
			SD_BUS_METHOD("AuthorizeService", "os", "", agentOk, 0),
			SD_BUS_METHOD("Cancel", "", "", agentOk, 0),
			SD_BUS_VTABLE_END
		};

		struct PairResult
		{
			bool done = false;
			bool ok = false;
			bool alreadyExists = false;
			std::string error;
		};

		int onPairReply(sd_bus_message* m, void* userdata, sd_bus_error*)
		{
			PairResult* result = static_cast<PairResult*>(userdata);
			result->done = true;

			if (sd_bus_message_is_method_error(m, nullptr))
			{
				const sd_bus_error* error = sd_bus_message_get_error(m);
				result->ok = false;
				result->alreadyExists = sd_bus_error_has_name(error, "org.bluez.Error.AlreadyExists") != 0;
				result->error = std::string(error->name != nullptr ? error->name : "error") + ": " + (error->message != nullptr ? error->message : "");
			}
			else
				result->ok = true;

			return 1;
		}

		bool runPair(sd_bus* bus, const Device& device, std::string* errorText)
		{
			sd_bus_slot* agentSlot = nullptr;
			bool registered = false;

			int r = sd_bus_add_object_vtable(bus, &agentSlot, AGENT_PATH, "org.bluez.Agent1", AGENT_VTABLE, nullptr);
			if (r >= 0)
			{
				Error error;
				Message call;
				r = sd_bus_message_new_method_call(bus, call.out(), BLUEZ_SERVICE, "/org/bluez", AGENT_MANAGER_IFACE, "RegisterAgent");
				if (r >= 0)
					r = sd_bus_message_append(call.get(), "os", AGENT_PATH, "NoInputNoOutput");
				if (r >= 0)
					r = sd_bus_call(bus, call.get(), CALL_TIMEOUT, error.get(), nullptr);

				registered = r >= 0; // when it fails, BlueZ falls back on the default agent
			}

			PairResult result;
			Message pairCall;
			r = sd_bus_message_new_method_call(bus, pairCall.out(), BLUEZ_SERVICE, device.path.c_str(), DEVICE_IFACE, "Pair");
			if (r >= 0)
				r = sd_bus_call_async(bus, nullptr, pairCall.get(), onPairReply, &result, PAIR_TIMEOUT);

			if (r < 0)
			{
				setError(errorText, "cannot start the pairing: error " + std::to_string(r));
				if (registered)
				{
					Error error;
					callWithPath(bus, "/org/bluez", AGENT_MANAGER_IFACE, "UnregisterAgent", AGENT_PATH, CALL_TIMEOUT, error);
				}
				sd_bus_slot_unref(agentSlot);
				return false;
			}

			// The agent answers from inside sd_bus_process() while Pair() is pending.
			const auto deadline = std::chrono::steady_clock::now() + std::chrono::microseconds(PAIR_TIMEOUT + 5 * USEC);
			while (!result.done && std::chrono::steady_clock::now() < deadline)
			{
				r = sd_bus_process(bus, nullptr);
				if (r < 0)
					break;
				if (r > 0)
					continue;

				r = sd_bus_wait(bus, 250000);
				if (r < 0)
					break;
			}

			if (!result.done)
			{
				Error error;
				callNoArgs(bus, device.path.c_str(), DEVICE_IFACE, "CancelPairing", CALL_TIMEOUT, nullptr, error);
				result.error = "timeout while pairing";
			}

			if (registered)
			{
				Error error;
				callWithPath(bus, "/org/bluez", AGENT_MANAGER_IFACE, "UnregisterAgent", AGENT_PATH, CALL_TIMEOUT, error);
			}
			sd_bus_slot_unref(agentSlot);

			if (!result.ok && !result.alreadyExists)
			{
				setError(errorText, result.error);
				return false;
			}

			return true;
		}
	}

	// ------------------------------------------------------------------- Device

	std::string Device::displayName() const
	{
		if (!alias.empty())
			return alias;
		if (!name.empty())
			return name;
		return address;
	}

	bool Device::isInput() const
	{
		if (icon.compare(0, 6, "input-") == 0)
			return true;

		for (const auto& uuid : uuids)
		{
			std::string lower = uuid;
			std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return (char)std::tolower(c); });
			if (lower == HID_UUID || lower == HOG_UUID)
				return true;
		}

		return false;
	}

	std::string Device::guiType() const
	{
		if (icon.compare(0, 6, "audio-") == 0)
			return "audio";
		if (icon == "input-gaming")
			return "joystick";
		if (icon == "input-keyboard")
			return "keyboard";
		if (icon == "input-mouse" || icon == "input-tablet")
			return "mouse";

		return "unknown";
	}

	// --------------------------------------------------------------- public API

	bool isAvailable()
	{
		// (the kernel has the folder with no adapter too, and it is empty then: asking BlueZ would only start it, or take a while
		// to fail)
		std::error_code error;
		if (std::filesystem::directory_iterator("/sys/class/bluetooth", error) == std::filesystem::directory_iterator())
			return false;

		Bus bus;
		if (!bus)
			return false;

		State state;
		return readState(bus.get(), state, PROBE_TIMEOUT, nullptr) >= 0 && !state.adapters.empty();
	}

	bool isPowered()
	{
		Bus bus;
		if (!bus)
			return false;

		State state;
		if (readState(bus.get(), state, PROBE_TIMEOUT, nullptr) < 0 || state.adapters.empty())
			return false;

		return state.adapters.front().powered;
	}

	bool setPowered(bool powered, std::string* error)
	{
		Bus bus;
		if (!bus)
		{
			setError(error, "cannot connect to the system bus");
			return false;
		}

		State state;
		if (readState(bus.get(), state, CALL_TIMEOUT, error) < 0)
			return false;

		if (state.adapters.empty())
		{
			setError(error, "no Bluetooth adapter");
			return false;
		}

		return powerAdapter(bus.get(), state.adapters.front().path, powered, error);
	}

	std::vector<Device> listDevices()
	{
		Bus bus;
		State state;

		if (bus && readState(bus.get(), state, CALL_TIMEOUT, nullptr) >= 0)
			return state.devices;

		return std::vector<Device>();
	}

	bool discover(std::chrono::seconds timeout, const std::atomic<bool>& stop,
	              const std::function<void(const std::vector<Device>&)>& onPoll, std::string* error)
	{
		Bus bus;
		if (!bus)
		{
			setError(error, "cannot connect to the system bus");
			return false;
		}

		State state;
		if (readState(bus.get(), state, CALL_TIMEOUT, error) < 0)
			return false;

		if (state.adapters.empty())
		{
			setError(error, "no Bluetooth adapter");
			return false;
		}

		const Adapter adapter = state.adapters.front();
		if (!adapter.powered && !powerAdapter(bus.get(), adapter.path, true, error))
			return false;

		// Discovery belongs to this connection: BlueZ stops it if the connection closes.
		{
			Error startError;
			int r = callNoArgs(bus.get(), adapter.path.c_str(), ADAPTER_IFACE, "StartDiscovery", CALL_TIMEOUT, nullptr, startError);
			if (r < 0 && !startError.is("org.bluez.Error.InProgress"))
			{
				setError(error, startError.text(r));
				return false;
			}
		}

		const auto deadline = std::chrono::steady_clock::now() + timeout;
		while (!stop.load() && std::chrono::steady_clock::now() < deadline)
		{
			State current;
			if (readState(bus.get(), current, CALL_TIMEOUT, nullptr) >= 0 && onPoll)
				onPoll(current.devices);

			for (int i = 0; i < 5 && !stop.load(); i++)
				std::this_thread::sleep_for(std::chrono::milliseconds(100));
		}

		Error stopError;
		callNoArgs(bus.get(), adapter.path.c_str(), ADAPTER_IFACE, "StopDiscovery", CALL_TIMEOUT, nullptr, stopError);
		return true;
	}

	bool pair(const std::string& address, std::string* error)
	{
		Bus bus;
		State state;
		Device device;
		if (!openAndFind(address, bus, state, device, error))
			return false;

		if (!device.paired && !runPair(bus.get(), device, error))
			return false;

		{
			Error trustError;
			int r = sd_bus_set_property(bus.get(), BLUEZ_SERVICE, device.path.c_str(), DEVICE_IFACE, "Trusted", trustError.get(), "b", 1);
			if (r < 0)
			{
				setError(error, trustError.text(r));
				return false;
			}
		}

		// Best effort: gamepads often connect on their own right after pairing.
		Error connectError;
		callNoArgs(bus.get(), device.path.c_str(), DEVICE_IFACE, "Connect", CALL_TIMEOUT, nullptr, connectError);
		return true;
	}

	bool connect(const std::string& address, std::string* error)
	{
		Bus bus;
		State state;
		Device device;
		if (!openAndFind(address, bus, state, device, error))
			return false;

		Error callError;
		int r = callNoArgs(bus.get(), device.path.c_str(), DEVICE_IFACE, "Connect", CALL_TIMEOUT, nullptr, callError);
		if (r < 0)
		{
			setError(error, callError.text(r));
			return false;
		}

		return true;
	}

	bool disconnect(const std::string& address, std::string* error)
	{
		Bus bus;
		State state;
		Device device;
		if (!openAndFind(address, bus, state, device, error))
			return false;

		Error callError;
		int r = callNoArgs(bus.get(), device.path.c_str(), DEVICE_IFACE, "Disconnect", CALL_TIMEOUT, nullptr, callError);
		if (r < 0)
		{
			setError(error, callError.text(r));
			return false;
		}

		return true;
	}

	static bool removeDevice(sd_bus* bus, const Device& device, std::string* error)
	{
		const std::string adapter = adapterOf(device);
		if (adapter.empty())
		{
			setError(error, "bad device path " + device.path);
			return false;
		}

		Error callError;
		int r = callWithPath(bus, adapter.c_str(), ADAPTER_IFACE, "RemoveDevice", device.path, CALL_TIMEOUT, callError);
		if (r < 0 && !callError.is("org.bluez.Error.DoesNotExist"))
		{
			setError(error, callError.text(r));
			return false;
		}

		return true;
	}

	bool remove(const std::string& address, std::string* error)
	{
		Bus bus;
		State state;
		Device device;
		if (!openAndFind(address, bus, state, device, error))
			return false;

		return removeDevice(bus.get(), device, error);
	}

	bool removeAllPaired(std::string* error)
	{
		Bus bus;
		if (!bus)
		{
			setError(error, "cannot connect to the system bus");
			return false;
		}

		State state;
		if (readState(bus.get(), state, CALL_TIMEOUT, error) < 0)
			return false;

		bool ok = true;
		for (const auto& device : state.devices)
			if (device.paired)
				ok = removeDevice(bus.get(), device, error) && ok;

		return ok;
	}
}

#endif
