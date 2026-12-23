#pragma once
#ifndef ES_APP_GUIS_GUI_CONTROLLER_WAIT_H
#define ES_APP_GUIS_GUI_CONTROLLER_WAIT_H

#include "GuiComponent.h"
#include "components/ImageComponent.h"
#include "components/TextComponent.h"

// Asks for a controller: at the start, when there is nothing to use the frontend with (neither controllers nor a keyboard), and
// later when the last controller goes away. It fades to black as soon as there is one, or with whatever else is pressed or
// touched. Meanwhile, the bluetooth controllers that are being paired are looked for, as the menu of the controllers does.
//
// Setting: AskForController (off for who uses the frontend without controllers).
class GuiControllerWait : public GuiComponent
{
public:
	// At the start, before anything is loaded. The controllers have to be known already (see InputManager::init)
	static void openIfNeeded(Window* window);

	// Every frame after that. What happens behind a game waits until the frontend is in front again
	static void openIfLost(Window* window);

	bool input(InputConfig* config, Input input) override;
	bool onMouseClick(int button, bool pressed, int x, int y) override;
	void update(int deltaTime) override;
	void render(const Transform4x4f& parentTrans) override;
	bool isPage() const override { return true; }

private:
	GuiControllerWait(Window* window, bool atStart);

	void pairControllers();

	const bool mAtStart;

	ImageComponent mIcon;
	TextComponent mText;
	TextComponent mHint;

	int mSinceCheck = 0;
	int mSinceScan;
	bool mClosing = false;
	float mBlack = 0.0f;
};

#endif // ES_APP_GUIS_GUI_CONTROLLER_WAIT_H
