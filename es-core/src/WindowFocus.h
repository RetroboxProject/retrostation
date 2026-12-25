#pragma once
#ifndef ES_CORE_WINDOW_FOCUS_H
#define ES_CORE_WINDOW_FOCUS_H

#include "AudioManager.h"
#include "Log.h"
#include "math/Transform4x4f.h"
#include "renderers/Renderer.h"

#include <SDL_events.h>
#include <SDL_stdinc.h>
#include <functional>

// Focus state of ES' window.
//
// While the window is not focused (typically because a game is running on top of it) it
// neither plays nor draws anything: the music is paused and the screen stays as it was.
// Header only, the state lives in function-local statics.
namespace WindowFocus
{
	struct State
	{
		bool focused = true;
		std::function<void()> closeLaunchScreen;
		// Called after every focus change, once it has been applied (see GameSession)
		std::function<void(bool)> onChanged;
	};

	inline State& state()
	{
		static State instance;
		return instance;
	}

	inline bool hasFocus()
	{
		return state().focused;
	}

	// The popup of a game that is closing registers here how to close itself (see GuiLaunchScreen)
	inline void setLaunchScreen(const std::function<void()>& close)
	{
		state().closeLaunchScreen = close;
	}

	inline bool isLaunchScreenShown()
	{
		return (bool)state().closeLaunchScreen;
	}

	inline void closeLaunchScreen()
	{
		// work on a copy: the popup unregisters itself when it is destroyed
		std::function<void()> close = state().closeLaunchScreen;
		if (close)
			close();
	}

	// Fills the screen with black: what is behind a game that blocks the UI, or that may be closing
	inline void drawBlank(bool swapBuffers)
	{
		Renderer::setMatrix(Transform4x4f::Identity());
		Renderer::drawRect(0.0f, 0.0f, (float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight(), 0x000000FF);

		if (swapBuffers)
			Renderer::swapBuffers();
	}

	inline void setFocus(bool focused)
	{
		State& s = state();
		if (s.focused == focused)
			return;

		s.focused = focused;
		LOG(LogDebug) << "Window focus: " << (focused ? "gained" : "lost");

		// the music is paused (not stopped) while the window is away
		if (AudioManager::isInitialized())
			AudioManager::getInstance()->setSuspended(!focused);

		// the popup of a closing game does not outlive the focus
		if (!focused)
			closeLaunchScreen();

		// work on a copy: the listener may replace itself
		std::function<void(bool)> changed = s.onChanged;
		if (changed)
			changed(focused);
	}

	// Whoever wants to know when the focus changes (null removes it)
	inline void setFocusListener(const std::function<void(bool)>& listener)
	{
		state().onChanged = listener;
	}

	// Returns true when the event is a focus change, which it has already applied
	inline bool handleEvent(const SDL_Event& event)
	{
		if (event.type != SDL_WINDOWEVENT)
			return false;

		switch (event.window.event)
		{
		case SDL_WINDOWEVENT_FOCUS_LOST:
			setFocus(false);
			return true;

		case SDL_WINDOWEVENT_FOCUS_GAINED:
			setFocus(true);
			return true;

		default:
			return false;
		}
	}

	// Called in small steps from the thread that runs a game, while it waits for the game
	// to end (see ProcessStartInfo::run). The UI is not alive then, so the few events that
	// matter are handled here: the focus (which closes the popup, mutes and blanks the
	// window) and the exposure of the window, which is repainted black.
	inline void pumpWhileGameRuns()
	{
		bool redraw = false;
		bool quit = false;

		SDL_Event event;
		while (SDL_PollEvent(&event))
		{
			if (event.type == SDL_QUIT)
				quit = true;
			else if (handleEvent(event))
				redraw = true;
			else if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_EXPOSED)
				redraw = true;
		}

		if (redraw)
			drawBlank(true);

		// a quit request is for the main loop to see once the game is over
		if (quit)
		{
			SDL_Event quitEvent;
			SDL_zero(quitEvent);
			quitEvent.type = SDL_QUIT;
			SDL_PushEvent(&quitEvent);
		}
	}
}

#endif // ES_CORE_WINDOW_FOCUS_H
