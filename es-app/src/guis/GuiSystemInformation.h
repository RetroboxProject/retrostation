#pragma once

#include "GuiSettings.h"
#include "SystemInfo.h"

class Window;

class GuiSystemInformation : public GuiSettings
{
public:
	// Reads what there is to show and opens the screen with it
	static void show(Window* window);

private:
	GuiSystemInformation(Window* window, const std::vector<SystemInfo::Group>& groups);

	// The developer options are shown (or hidden again) when the version is pressed 7 times
	void versionPressed();
	int mVersionPresses = 0;
};
