#pragma once

#include "WatchersManager.h"
#include "utils/Platform.h"

#include <atomic>

class NetworkStateWatcher : public IWatcher
{
public:
	NetworkStateWatcher();

	// The network as it was the last time that it was read
	static Utils::Platform::NetworkInformation current();

	bool isConnected() { return current().isConnected; }
	bool isPlaneMode() { return mIsPlaneMode; }

protected:
	bool enabled() override { return true; };

	int  initialUpdateTime() override { return 0; }		// Immediate
	int  updateTime() override { return 5 * 1000; }		// 5 seconds

	bool check() override;

private:
	std::atomic<bool> mIsPlaneMode;
	bool mIsPlaneModeSupported;
};
