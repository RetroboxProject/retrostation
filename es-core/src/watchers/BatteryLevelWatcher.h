#pragma once

#include "WatchersManager.h"
#include "utils/Platform.h"

class BatteryLevelWatcher : public IWatcher
{
public:
	// The battery as it was the last time that it was read
	static Utils::Platform::BatteryInformation current();

protected:
	bool enabled() override { return true; };

	int  initialUpdateTime() override { return 0; }		// Immediate
	int  updateTime() override { return 2 * 1000; }		// 2 seconds

	bool check() override;
};
