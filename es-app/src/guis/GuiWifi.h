#pragma once

#include "guis/GuiSettings.h"
#include "components/BusyComponent.h"

#include <thread>

class GuiWifi : public GuiSettings
{
public:
	GuiWifi(Window* window, const std::string title, std::string data, const std::function<void(std::string)>& onsave);

private:
	void	load(std::vector<std::string> ssids);

	void	onSave(const std::string& value);
	void	onManualInput();
	void	onRefresh();


	std::string mTitle;
	std::string mInitialData;

	std::function<void(std::string)> mSaveFunction;

	bool		mWaitingLoad;
};
