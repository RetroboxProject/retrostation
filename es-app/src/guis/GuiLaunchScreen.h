#pragma once
#ifndef ES_APP_GUIS_GUI_LAUNCH_SCREEN_H
#define ES_APP_GUIS_GUI_LAUNCH_SCREEN_H

#include "components/BusyComponent.h"
#include "GuiComponent.h"
#include "LocaleES.h"
#include "renderers/Renderer.h"
#include "WindowFocus.h"
#include <string>

// The small popup of a game that is closing: a spinner and one line of text, in the font of
// the theme's menus (see BusyComponent). It is closed when the game is gone, or by itself
// when the window loses the focus (see WindowFocus).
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

		// what was under the black of the popup shows up again quickly, as the black of a game that
		// starts goes on quickly: the other way round
		mWindow->fadeFromBlack(END_FADE_MS);
	}

	// The popup closes by itself after this long, in case the game stays (0: it does not)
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
		// black under the text and the spinner: the screen behind does not show
		Renderer::setMatrix(Transform4x4f::Identity());
		Renderer::drawRect(0.0f, 0.0f, (float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight(), 0x000000FF);

		mBusy.render(parentTrans);
	}

private:
	static constexpr float END_FADE_MS = 150.0f;

	int mAutoCloseMs = 0;
	int mElapsedMs = 0;
	bool mAutoCloseRequested = false;

	BusyComponent mBusy;
};

#endif // ES_APP_GUIS_GUI_LAUNCH_SCREEN_H
