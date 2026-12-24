#include "components/BatteryTextComponent.h"
#include "Settings.h"
#include <time.h>
#include "watchers/BatteryLevelWatcher.h"

#define UPDATE_NETWORK_DELAY	2000

BatteryTextComponent::BatteryTextComponent(Window* window) : TextComponent(window), mDirty(true)
{		
	WatchersManager::getInstance()->RegisterNotify(this);
}

BatteryTextComponent::~BatteryTextComponent()
{
	WatchersManager::getInstance()->UnregisterNotify(this);
}

void BatteryTextComponent::OnWatcherChanged(IWatcher* component)
{
	if (dynamic_cast<BatteryLevelWatcher*>(component) != nullptr)
		mDirty = true;
}

void BatteryTextComponent::update(int deltaTime)
{
	TextComponent::update(deltaTime);
		
	const std::string shown = Settings::getInstance()->getString("ShowBattery");
	if (!mDirty.exchange(false) && shown == mShown) // (a change that comes from here on is for the next time)
		return;

	mShown = shown;
	
	if (mShown != "text")
		mBatteryInfo.hasBattery = false;
	else 
		mBatteryInfo = BatteryLevelWatcher::current();

	setVisible(mBatteryInfo.hasBattery && mBatteryInfo.level >= 0);

	auto batteryText = std::to_string(mBatteryInfo.level) + "%";

	float sx = mSize.x();

	mAutoCalcExtent.x() = 1;

	setText(batteryText);

	if (mSize.x() != sx)
	{
		auto sz = mSize;
		mSize.x() = sx;
		setSize(sz);
	}
}
