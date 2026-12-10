#pragma once
#ifndef ES_APP_GUIS_GUI_LAUNCH_SCREEN_H
#define ES_APP_GUIS_GUI_LAUNCH_SCREEN_H

#include "components/BusyComponent.h"
#include "GuiComponent.h"
#include "LocaleES.h"
#include "renderers/Renderer.h"
#include "WindowFocus.h"
#include <string>

// The small popup of a game that is starting or closing: a spinner and one line of text, in
// the font of the theme's menus (see BusyComponent). It stays until the emulator takes the
// focus, and it is closed right then (see WindowFocus).
class GuiLaunchScreen : public GuiComponent
{
public:
	GuiLaunchScreen(Window* window, const std::string& text)
		: GuiComponent(window), mBusy(window, text)
	{
		setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());
		mBusy.setSize(mSize);

		// WindowFocus closes the popup by itself as soon as the window loses the focus
		WindowFocus::setLaunchScreen([this] { delete this; });
	}

	~GuiLaunchScreen() override
	{
		WindowFocus::setLaunchScreen(nullptr);
	}

	// Home mode: the popup closes by itself after this long, in case the game's window never takes
	// the focus (0: it stays until it does)
	void setAutoClose(int milliseconds)
	{
		mAutoCloseMs = milliseconds;
	}

	void update(int deltaTime) override
	{
		GuiComponent::update(deltaTime);
		mBusy.update(deltaTime);

		if (mAutoCloseMs <= 0 || mAutoCloseRequested)
			return;

		mElapsedMs += deltaTime;
		if (mElapsedMs >= mAutoCloseMs)
		{
			// not from here: the window is going through its stack
			mAutoCloseRequested = true;
			mWindow->postToUiThread([] { WindowFocus::closeLaunchScreen(); });
		}
	}

	// Closes the popup, if it is up
	static void close()
	{
		WindowFocus::closeLaunchScreen();
	}

	void render(const Transform4x4f& parentTrans) override
	{
		mBusy.render(parentTrans);
	}

private:
	int mAutoCloseMs = 0;
	int mElapsedMs = 0;
	bool mAutoCloseRequested = false;

	BusyComponent mBusy;
};

#endif // ES_APP_GUIS_GUI_LAUNCH_SCREEN_H
