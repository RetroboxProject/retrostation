#pragma once

#ifndef ES_CORE_COMPONENTS_NETWORK_COMPONENT_H
#define ES_CORE_COMPONENTS_NETWORK_COMPONENT_H

#include "GuiComponent.h"
#include "components/ImageComponent.h"
#include "watchers/WatchersManager.h"

#include <atomic>

class Window;

class NetworkIconComponent : public ImageComponent, IWatcherNotify
{
public:
	NetworkIconComponent(Window* window);
	~NetworkIconComponent();

	std::string getThemeTypeName() override { return "networkIcon"; }

	void update(int deltaTime) override;
	void applyTheme(const std::shared_ptr<ThemeData>& theme, const std::string& view, const std::string& element, unsigned int properties) override;

	void OnWatcherChanged(IWatcher* component) override;

private:
	std::atomic<bool> mDirty; // (the watcher has a thread of its own)
	
	std::string mNetworkIcon; // the one of a theme, that is the same for every network; the ones of the frontend if it is empty
	std::string mPlanemodeIcon;
};

#endif // ES_CORE_COMPONENTS_NETWORK_COMPONENT_H
