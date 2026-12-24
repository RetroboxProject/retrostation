#pragma once

#include "guis/GuiSettings.h"
#include "components/BusyComponent.h"

#include <thread>

class GuiBluetoothDevices : public GuiSettings
{
public:
	GuiBluetoothDevices(Window* window);

private:
	bool	load();
	void	onRemoveDevice(const std::string& id, const std::string& name = "");
	void	onRemoveAll();
	void	onConnectDevice(const std::string& id);
	void	onDisconnectDevice(const std::string& id);


	std::function<void(std::string)> mSaveFunction;

	bool		mWaitingLoad;
};
