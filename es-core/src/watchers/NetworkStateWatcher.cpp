#include "NetworkStateWatcher.h"
#include "components/IExternalActivity.h"
#include "utils/Platform.h"

static std::atomic<Utils::Platform::NetworkInformation>& lastRead()
{
	static std::atomic<Utils::Platform::NetworkInformation> info(Utils::Platform::NetworkInformation{});
	return info;
}

Utils::Platform::NetworkInformation NetworkStateWatcher::current()
{
	return lastRead();
}

NetworkStateWatcher::NetworkStateWatcher() : mIsPlaneMode(false)
{
	mIsPlaneModeSupported = IExternalActivity::Instance != nullptr && IExternalActivity::Instance->isReadPlaneModeSupported();
}

bool NetworkStateWatcher::check()
{
	const auto network = Utils::Platform::queryNetworkInformation();
	bool planemodeEnabled = mIsPlaneModeSupported && IExternalActivity::Instance != nullptr && IExternalActivity::Instance->isPlaneMode();

	const bool sameNetwork = lastRead().exchange(network) == network;
	return mIsPlaneMode.exchange(planemodeEnabled) != planemodeEnabled || !sameNetwork;
}
