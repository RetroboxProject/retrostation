// VolumeControl for Android: there is no mixer to drive from here. The system
// owns the volume and the hardware keys change it, so this reports "unavailable"
// and the volume widgets stay hidden.

#include "VolumeControl.h"

std::weak_ptr<VolumeControl> VolumeControl::sInstance;

VolumeControl::VolumeControl() : internalVolume(100)
{
}

VolumeControl::~VolumeControl()
{
}

std::shared_ptr<VolumeControl>& VolumeControl::getInstance()
{
	static std::shared_ptr<VolumeControl> sharedInstance = sInstance.lock();
	if (sharedInstance == nullptr)
	{
		sharedInstance.reset(new VolumeControl);
		sInstance = sharedInstance;
	}
	return sharedInstance;
}

void VolumeControl::init()
{
}

void VolumeControl::deinit()
{
}

bool VolumeControl::isAvailable()
{
	return false;
}

int VolumeControl::getVolume() const
{
	return internalVolume;
}

void VolumeControl::setVolume(int volume)
{
	internalVolume = volume < 0 ? 0 : (volume > 100 ? 100 : volume);
}
