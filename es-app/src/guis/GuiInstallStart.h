#pragma once

#include "guis/GuiSettings.h"
#include <map>

template<typename T>
class OptionListComponent;

class SwitchComponent;

class GuiInstallStart : public GuiSettings
{
public:
	GuiInstallStart(Window* window);

private:
	void start();
	void startInternal(const std::string& device, std::map<std::string, std::string> info);

	std::shared_ptr< OptionListComponent<std::string> >moptionsStorage;
	std::shared_ptr< OptionListComponent<std::string> >moptionsArchitecture;
	std::shared_ptr<SwitchComponent> moptionsValidation;
};
