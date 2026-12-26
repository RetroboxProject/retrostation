#pragma once
#ifndef ES_APP_GUIS_GUI_DISPLAY_TRIAL_H
#define ES_APP_GUIS_GUI_DISPLAY_TRIAL_H

#include "guis/GuiMsgBox.h"

#include <string>

// Whether to keep the screen and the video mode that were just set (see ApiSystem::setSystemDisplay). Without an answer, as when
// nothing is seen, the system goes back to the previous ones by itself: this goes away then.
//
// It is over a plain page, up to the edges of the screen: what is behind was just made again.
class GuiDisplayTrial : public GuiMsgBox
{
public:
	// If there is something to answer
	static void openIfNeeded(Window* window);

	void update(int deltaTime) override;
	void render(const Transform4x4f& parentTrans) override;

private:
	GuiDisplayTrial(Window* window, const std::string& display);

	int mSinceCheck = 0;
};

#endif // ES_APP_GUIS_GUI_DISPLAY_TRIAL_H
