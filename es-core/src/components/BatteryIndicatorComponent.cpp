#include "components/BatteryIndicatorComponent.h"

#include "resources/TextureResource.h"
#include "ThemeData.h"
#include "InputManager.h"
#include "Settings.h"
#include <SDL_power.h>
#include "utils/StringUtil.h"

BatteryIndicatorComponent::BatteryIndicatorComponent(Window* window) : ControllerActivityComponent(window) { }

void BatteryIndicatorComponent::setStatusBarGeometry()
{
	const float screenW = Renderer::getScreenWidth();
	const float margin = screenW * 0.008f;
	setPosition(screenW - margin - screenW * 0.40f, margin);
	setSize(screenW * 0.40f, Renderer::getScreenHeight() * 0.04f);
	setSpacing(margin);
}

void BatteryIndicatorComponent::applyTheme(const std::shared_ptr<ThemeData>& theme, const std::string& view, const std::string& element, unsigned int properties)
{
	ControllerActivityComponent::applyTheme(theme, view, element, properties);
	setStatusBarGeometry();
}

void BatteryIndicatorComponent::init()
{
	ControllerActivityComponent::init();

	mHorizontalAlignment = ALIGN_RIGHT;

	setStatusBarGeometry();
	mView = ActivityView::BATTERY;

	mBatteryIcons = BatteryIcons::defaults();

	if (ResourceManager::getInstance()->fileExists(":/icons/signal-wifi-fill.svg"))
	{
		mView |= ActivityView::NETWORK;
		mNetworkImage = TextureResource::get(ResourceManager::getInstance()->getResourcePath(":/icons/signal-wifi-fill.svg"), false, true);
	}

	updateBatteryInfo();
}
