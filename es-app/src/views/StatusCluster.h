#pragma once
#ifndef ES_APP_VIEWS_STATUS_CLUSTER_H
#define ES_APP_VIEWS_STATUS_CLUSTER_H

#include "GuiComponent.h"
#include "components/BatteryIconComponent.h"
#include "components/BatteryTextComponent.h"
#include "components/NetworkIconComponent.h"
#include "components/TextComponent.h"

#include <memory>

// What is always in the top right corner of Home and the Game view, with no capsule behind it: battery
// and its percentage, network and the clock. Each shows only if it has something to show, and the
// others close up around it, so the missing ones do not leave gaps or move the rest.
class StatusCluster : public GuiComponent
{
public:
	StatusCluster(Window* window);

	void update(int deltaTime) override;
	void render(const Transform4x4f& parentTrans) override;

private:
	void layout();

	std::unique_ptr<BatteryIconComponent> mBatteryIcon;
	std::unique_ptr<BatteryTextComponent> mBatteryText;
	std::unique_ptr<NetworkIconComponent> mNetwork;
	std::unique_ptr<TextComponent> mClock;
	float mElapsed;
	float mHeight;
};

#endif // ES_APP_VIEWS_STATUS_CLUSTER_H
