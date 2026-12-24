#pragma once

#ifndef ES_CORE_COMPONENTS_BATTERYICON_COMPONENT_H
#define ES_CORE_COMPONENTS_BATTERYICON_COMPONENT_H

#include "GuiComponent.h"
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

	// The icon of the overlay and the lock screen: drawn, its level filling it continuously, red when low, a bolt
	// while charging. `height` in pixels; `color` is baked in (so no color shift on it).
	void setOverlayStyle(int height, unsigned int color);

private:
	void updateOverlayImage();

	bool mOverlay = false;
	int mOverlayHeight = 0;
	unsigned int mOverlayColor = 0xFFFFFFFF;

	Utils::Platform::BatteryInformation mBatteryInfo;
	std::atomic<bool> mDirty; // (the watcher has a thread of its own)
	std::string mShown; // what the options say to show

	std::string mIncharge;
	std::string mFull;
	std::string mAt75;
	std::string mAt50;
	std::string mAt25;
	std::string mEmpty;
};

#endif // ES_CORE_COMPONENTS_NETWORK_COMPONENT_H
