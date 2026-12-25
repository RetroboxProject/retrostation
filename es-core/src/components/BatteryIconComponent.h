#pragma once

#ifndef ES_CORE_COMPONENTS_BATTERYICON_COMPONENT_H
#define ES_CORE_COMPONENTS_BATTERYICON_COMPONENT_H

#include "GuiComponent.h"
#include "components/BatteryIcons.h"
#include "components/ImageComponent.h"
#include "utils/Platform.h"
#include "watchers/WatchersManager.h"

#include <atomic>

class Window;

class BatteryIconComponent : public ImageComponent, IWatcherNotify
{
public:
	BatteryIconComponent(Window* window);
	~BatteryIconComponent();

	std::string getThemeTypeName() override { return "batteryIcon"; }

	void update(int deltaTime) override;
	void applyTheme(const std::shared_ptr<ThemeData>& theme, const std::string& view, const std::string& element, unsigned int properties) override;

	void OnWatcherChanged(IWatcher* component) override;

	// The one of the icon while there is nothing to tell with it (see update)
	void setBaseColor(unsigned int color) { mBaseColor = color; mDirty = true; }

private:
	Utils::Platform::BatteryInformation mBatteryInfo;
	std::atomic<bool> mDirty; // (the watcher has a thread of its own)
	std::string mShown; // what the options say to show

	BatteryIcons mIcons;
	unsigned int mBaseColor = 0xFFFFFFFF;
};

#endif // ES_CORE_COMPONENTS_NETWORK_COMPONENT_H
