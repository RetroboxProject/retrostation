#pragma once
#ifndef ES_CORE_UTILS_SD_BUS_H
#define ES_CORE_UTILS_SD_BUS_H

#include <systemd/sd-bus.h>

#include <cstdint>
#include <string>

// What sd-bus gives, let go by itself: the bus of the system, the error of a call and its messages
namespace SdBus
{
	constexpr uint64_t USEC = 1000000ULL;
	constexpr uint64_t PROBE_TIMEOUT = 5 * USEC; // is the service there?
	constexpr uint64_t CALL_TIMEOUT = 30 * USEC;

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

	inline void setError(std::string* target, const std::string& text)
	{
		if (target != nullptr)
			*target = text;
	}
}

#endif // ES_CORE_UTILS_SD_BUS_H
