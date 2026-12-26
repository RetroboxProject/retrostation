#include "components/NetworkIconComponent.h"
#include "Settings.h"
#include "utils/Platform.h"
#include "IExternalActivity.h"

#include "watchers/NetworkStateWatcher.h"

// (read at once: what is on the screen all the time cannot be gone while another picture is read)
NetworkIconComponent::NetworkIconComponent(Window* window) : ImageComponent(window, true), mDirty(true), mPlanemodeIcon(":/icons/signal-wifi-off-fill.svg")
{	
	setVisible(false);

	WatchersManager::getInstance()->RegisterNotify(this);
}

NetworkIconComponent::~NetworkIconComponent()
{
	WatchersManager::getInstance()->UnregisterNotify(this);
}

void NetworkIconComponent::OnWatcherChanged(IWatcher* component)
{
	if (dynamic_cast<NetworkStateWatcher*>(component) != nullptr)
		mDirty = true;
}

void NetworkIconComponent::update(int deltaTime)
{
	ImageComponent::update(deltaTime);

	if (!mDirty.exchange(false)) // (a change that comes from here on is for the next time)
		return;

	NetworkStateWatcher* watcher = WatchersManager::GetComponent<NetworkStateWatcher>();
	const bool planeMode = watcher != nullptr && watcher->isPlaneMode();
	const auto network = NetworkStateWatcher::current();

	setVisible(Settings::ShowNetworkIndicator() && (network.isConnected || planeMode));
	if (!isVisible())
		return;

	std::string icon = mNetworkIcon;
	if (planeMode)
		icon = mPlanemodeIcon;
	else if (icon.empty())
	{
		// (the icons of the overlay, and what each one is for there too)
		if (network.isWired)
			icon = ":/icons/retrobox-ethernet.svg";
		else if (network.strength < 0 || network.strength >= 66)
			icon = ":/icons/signal-wifi-fill.svg";
		else
			icon = network.strength >= 40 ? ":/icons/retrobox-wifi-high.svg" : network.strength >= 15 ? ":/icons/retrobox-wifi-low.svg" : ":/icons/retrobox-wifi-empty.svg";
	}

	setImage(icon);
}

void NetworkIconComponent::applyTheme(const std::shared_ptr<ThemeData>& theme, const std::string& view, const std::string& element, unsigned int properties)
{
	ImageComponent::applyTheme(theme, view, element, properties);

	const ThemeData::ThemeElement* elem = theme->getElement(view, element, getThemeTypeName());
	if (!elem)
		return;

	if (elem->has("networkIcon") && ResourceManager::getInstance()->fileExists(elem->get<std::string>("networkIcon")))
		mNetworkIcon = elem->get<std::string>("networkIcon");
	else if (elem->has("path") && ResourceManager::getInstance()->fileExists(elem->get<std::string>("path")))
		mNetworkIcon = elem->get<std::string>("path");

	if (elem->has("planemodeIcon") && ResourceManager::getInstance()->fileExists(elem->get<std::string>("planemodeIcon")))
		mPlanemodeIcon = elem->get<std::string>("planemodeIcon");
}

