#pragma once
#ifndef ES_APP_VIEWS_STATUS_BAR_H
#define ES_APP_VIEWS_STATUS_BAR_H

#include "GuiComponent.h"
#include "components/BatteryIconComponent.h"
#include "components/BatteryTextComponent.h"
#include "components/ControllerActivityComponent.h"
#include "components/NetworkIconComponent.h"
#include "components/TextComponent.h"

#include <memory>

// What is always at the top of the main screens (Home, Game, library), whatever the theme: the controllers on the
// left, growing to the right, and on the right the battery, the network and the clock, each in a place of its
// own so that one that is missing does not move the others. The colors are the same for every theme: they follow
// whether the menus are light or dark.
class StatusBar : public GuiComponent
{
public:
	StatusBar(Window* window);

	bool input(InputConfig* config, Input input) override;
	void update(int deltaTime) override;
	void render(const Transform4x4f& parentTrans) override;

	// With `indicators` false only the controllers are drawn (no clock, network or battery)
	void render(const Transform4x4f& parentTrans, bool indicators);

private:
	void layout();

	std::unique_ptr<ControllerActivityComponent> mPads;
	std::unique_ptr<BatteryIconComponent> mBatteryIcon;
	std::unique_ptr<BatteryTextComponent> mBatteryText;
	std::unique_ptr<NetworkIconComponent> mNetwork;
	std::unique_ptr<TextComponent> mClock;
	float mElapsed;
	float mHeight;
	bool mLight; // the colors are the ones of this scheme
	bool mStyled = false;
	int mLayoutKey = -1;
	// Android: what is at the top (0 the indicators of the frontend, 1 nothing, 2 the bar of Android made transparent, with the controllers small under it)
	int mMode = 0;
	int mAppliedKey = -1; // what the bar of Android was last set for
	float mBarHeight = 0; // the height of the bar of Android, in pixels // what the last layout was made for: it is made again only when this changes
};

#endif // ES_APP_VIEWS_STATUS_BAR_H
