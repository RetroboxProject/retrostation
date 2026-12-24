#pragma once
#ifndef ES_APP_VIEWS_STATUS_BAR_H
#define ES_APP_VIEWS_STATUS_BAR_H

#include "GuiComponent.h"
#include "components/BatteryIconComponent.h"
#include "components/BatteryTextComponent.h"
#include "components/ControllerActivityComponent.h"
#include "components/NetworkIconComponent.h"
#include "components/TextComponent.h"

#include <string>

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

	// Leaves the bar of Android out of the library while it is what is at the top (see Renderer::setTopInset). It has to
	// be before the views are made.
	static void reserveTop();

	// SDL puts its window in fullscreen mode again when the app comes back from the background, which hides the bar of
	// Android: it is set once more after that (which also draws the window of Android again, see StationActivity.kt)
	static void onForeground() { sAppliedKey = -1; }

	// The strip of the bar of Android over the library, in the color of the theme of Android
	void renderStrip(const Transform4x4f& parentTrans);
	void setOverStrip(bool over) { mOverStrip = over; }

private:
	void layout();
	void sizes();

	std::unique_ptr<ControllerActivityComponent> mPads;
	std::unique_ptr<BatteryIconComponent> mBatteryIcon;
	std::unique_ptr<BatteryTextComponent> mBatteryText;
	std::unique_ptr<NetworkIconComponent> mNetwork;
	std::unique_ptr<TextComponent> mClock;
	std::unique_ptr<TextComponent> mMeridiem; // the AM/PM of the 12-hour clock, smaller, as in the overlay
	float mElapsed;
	float mHeight; // of the controllers
	// The sizes of the line of the right (the overlay's status line, from its formulas: see sizes())
	float mFontSize = 0;
	float mIconSize = 0;
	float mRow = 0;     // the height of its text
	float mMargin = 0;  // from the edge of the screen
	float mTop = 0;     // of the row
	float mCenterY = 0; // the middle of the digits, where the icons are centered too
	bool mLight; // the colors are the ones of this scheme
	bool mStyled = false;
	int mLayoutKey = -1;
	std::string mLayoutValues;
	// Android: what is at the top (0 the indicators of the frontend, 1 nothing, 2 the bar of Android made transparent, with the controllers small under it)
	int mMode = 0;
	static int sAppliedKey; // what the bar of Android (there is only one) was last set for
	bool mAndroidDark = true; // the theme of Android
	bool mOverStrip = false; // the strip is what is seen under the bar of Android
};

#endif // ES_APP_VIEWS_STATUS_BAR_H
