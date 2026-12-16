#include "VolumeInfoComponent.h"
#include "LocaleES.h"
#include "Settings.h"
#include "VolumeControl.h"
#include "Window.h"

#define VISIBLE_TIME		2200
#define CHECKVOLUMEDELAY	40

VolumeInfoComponent::VolumeInfoComponent(Window* window, bool /*actionLine*/)
	: GuiComponent(window), mVolume(-1), mCheckTime(0)
{
}

void VolumeInfoComponent::update(int deltaTime)
{
	GuiComponent::update(deltaTime);

	mCheckTime += deltaTime;
	if (mCheckTime < CHECKVOLUMEDELAY)
		return;

	mCheckTime = 0;

	const int volume = VolumeControl::getInstance()->getVolume();
	if (volume == mVolume)
		return;

	const bool firstTime = (mVolume < 0);
	mVolume = volume;

	if (firstTime || !Settings::VolumePopup())
		return;

	// off, low and high speaker glyphs
	const std::string icon = volume == 0 ? _U("") : volume < 50 ? _U("") : _U("");
	const std::string text = volume == 0 ? _("MUTED") : std::to_string(volume) + "%";

	mWindow->showOsd("volume", icon, "", text, VISIBLE_TIME, volume, "", true);
}
