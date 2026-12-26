#pragma once

#include "guis/GuiSettings.h"
#include "components/BusyComponent.h"

#include <string>
#include <thread>

class GuiBluetoothPair : public GuiSettings
{
public:
	GuiBluetoothPair(Window* window);
	~GuiBluetoothPair();

	std::vector<HelpPrompt> getHelpPrompts() override;
	void render(const Transform4x4f& parentTrans) override;

protected:
	void updatePage(int deltaTime) override { mBusyAnim.update(deltaTime); }

private:
	std::thread* mThread;
	void loadDevicesAsync();
	void onPairDevice(const std::string& macAddress);

	BusyComponent mBusyAnim;
	bool mIsPairing = false;

	static GuiBluetoothPair* Instance;
};
