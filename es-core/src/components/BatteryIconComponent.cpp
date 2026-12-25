#include "components/BatteryIconComponent.h"
#include "Settings.h"
#include "watchers/BatteryLevelWatcher.h"

// (read at once: what is on the screen all the time cannot be gone while another picture is read)
BatteryIconComponent::BatteryIconComponent(Window* window) : ImageComponent(window, true), mDirty(true), mIcons(BatteryIcons::defaults())
{
	WatchersManager::getInstance()->RegisterNotify(this);
}

BatteryIconComponent::~BatteryIconComponent()
{
	WatchersManager::getInstance()->UnregisterNotify(this);
}

void BatteryIconComponent::OnWatcherChanged(IWatcher* component)
{
	if (dynamic_cast<BatteryLevelWatcher*>(component) != nullptr)
		mDirty = true;
}

void BatteryIconComponent::update(int deltaTime)
{
	ImageComponent::update(deltaTime);

	const std::string shown = Settings::getInstance()->getString("ShowBattery");
	if (!mDirty.exchange(false) && shown == mShown) // (a change that comes from here on is for the next time)
		return;

	mShown = shown;

	if (mShown.empty())
		mBatteryInfo.hasBattery = false;
	else
		mBatteryInfo = BatteryLevelWatcher::current();

	setVisible(mBatteryInfo.hasBattery); // Settings::getInstance()->getBool("ShowNetworkIndicator") && !Utils::Platform::queryIPAddress().empty());

	if (!mBatteryInfo.hasBattery)
		return;

	setImage(mIcons.of(mBatteryInfo));

	// Red when little is left, green when it is full and plugged in; darker ones where the rest is dark, as it is over something light
	const bool low = !mBatteryInfo.isCharging && mBatteryInfo.level <= 20;
	const bool full = mBatteryInfo.isCharging && mBatteryInfo.level >= 100;
	const bool dark = (mBaseColor >> 24) + (mBaseColor >> 16 & 0xFF) + (mBaseColor >> 8 & 0xFF) < 3 * 128;
	const unsigned int color = low ? (dark ? 0xC6282800 : 0xFF5A5A00) : full ? (dark ? 0x1E8E3E00 : 0x5EDC7A00) : mBaseColor & 0xFFFFFF00;
	setColorShift(color | (mBaseColor & 0xFF));
}

void BatteryIconComponent::applyTheme(const std::shared_ptr<ThemeData>& theme, const std::string& view, const std::string& element, unsigned int properties)
{
	ImageComponent::applyTheme(theme, view, element, properties);

	const ThemeData::ThemeElement* elem = theme->getElement(view, element, getThemeTypeName());
	if (!elem)
		return;

	mIcons.applyTheme(elem);
	if (elem->has("color"))
		setBaseColor(elem->get<unsigned int>("color"));
}
