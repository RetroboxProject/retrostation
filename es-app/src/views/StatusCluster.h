#pragma once
#ifndef ES_APP_VIEWS_STATUS_CLUSTER_H
#define ES_APP_VIEWS_STATUS_CLUSTER_H

#include "GuiComponent.h"
#include "components/BatteryIconComponent.h"
#include "components/BatteryTextComponent.h"
#include "components/NetworkIconComponent.h"
#include "components/TextComponent.h"

#include <memory>

// What goes at the top right of Home and the Game view: battery and its percentage, network and the
// clock. Each shows only if it has something to show, and the others close up around it, so the
// missing ones do not leave gaps or move the rest.
class StatusCluster : public GuiComponent
{
public:
	StatusCluster(Window* window);

	// The clock can be left out (when Home already has clock widgets)
	void setClockVisible(bool visible) { mClockVisible = visible; }

	void update(int deltaTime) override;
	void render(const Transform4x4f& parentTrans) override;

private:
	void layout();

	std::unique_ptr<BatteryIconComponent> mBatteryIcon;
	std::unique_ptr<BatteryTextComponent> mBatteryText;
	std::unique_ptr<NetworkIconComponent> mNetwork;
	std::unique_ptr<TextComponent> mClock;
	bool mClockVisible;
	float mElapsed;
	float mHeight;
	float mPillX, mPillW;
};

#endif // ES_APP_VIEWS_STATUS_CLUSTER_H
