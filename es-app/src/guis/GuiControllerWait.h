#pragma once
#ifndef ES_APP_GUIS_GUI_CONTROLLER_WAIT_H
#define ES_APP_GUIS_GUI_CONTROLLER_WAIT_H

#include "GuiComponent.h"
#include "components/PageMessage.h"

// Asks for a controller when there is none: at the start, and later when the last one goes away. It fades to black as soon as
// there is one, or with whatever else is pressed (a key) or touched, to go on without it. Meanwhile, the bluetooth controllers that
// are being paired are looked for, as the menu of the controllers does.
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

	void updateHint();
	void pairControllers();

	const bool mAtStart;

	PageMessage mMessage;
	bool mBluetooth; // there is an adapter, and BlueZ to use it
	int mOffered = -1; // what the hint talks about: 1 a keyboard, 2 a touch screen, 4 the bluetooth

	int mSinceCheck = 0;
	int mSinceScan;
	bool mClosing = false;
	float mBlack = 0.0f;
};

#endif // ES_APP_GUIS_GUI_CONTROLLER_WAIT_H
