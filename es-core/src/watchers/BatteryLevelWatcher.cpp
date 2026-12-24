#include "BatteryLevelWatcher.h"

#include <atomic>

// (the first who asks reads it, if the watcher did not do it yet)
static std::atomic<Utils::Platform::BatteryInformation>& lastRead()
{
	static std::atomic<Utils::Platform::BatteryInformation> info(Utils::Platform::queryBatteryInformation());
	return info;
}

Utils::Platform::BatteryInformation BatteryLevelWatcher::current()
{
	return lastRead();
}

bool BatteryLevelWatcher::check()
{
	const auto info = Utils::Platform::queryBatteryInformation();
	return !(lastRead().exchange(info) == info);
}
