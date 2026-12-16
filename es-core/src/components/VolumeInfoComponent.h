#pragma once

#include "GuiComponent.h"

class Window;

// Watches the system volume and shows it on the OSD (see Window::showOsd) when it changes.
class VolumeInfoComponent : public GuiComponent
{
public:
	VolumeInfoComponent(Window* window, bool actionLine = true);

	void update(int deltaTime) override;

	void reset() { mVolume = -1; }

private:
	int mVolume;
	int mCheckTime;
};
