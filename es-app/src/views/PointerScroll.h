#pragma once
#ifndef ES_APP_VIEWS_POINTER_SCROLL_H
#define ES_APP_VIEWS_POINTER_SCROLL_H

#include <algorithm>
#include <cmath>
#include "renderers/Renderer.h"

// A press of the mouse or a finger on a view that scrolls: what is a tap and what is a drag, and how far a drag
// takes the content. The view keeps what it does with each (its items, its scroll limits, its long press).
struct PointerScroll
{
	// how long a press has to stay still to be a long press
	static const int LONG_PRESS_MS = 500;

	bool pressed = false;
	bool dragging = false;
	int pressX = 0;
	int pressY = 0;
	float pressScroll = 0; // the scroll the content had when the press began
	int holdMs = 0;

	void press(int x, int y, float scroll)
	{
		pressed = true;
		dragging = false;
		pressX = x;
		pressY = y;
		pressScroll = scroll;
		holdMs = 0;
	}

	// The press followed to (x, y), along one axis: a press that travels is a scroll, not a tap. When it is a scroll
	// `scroll` is set to where the content goes with the pointer (the view keeps it inside its limits).
	bool drag(int x, int y, bool horizontal, float screenHeight, float& scroll)
	{
		if (!pressed)
			return false;

		const float travelled = (float)(horizontal ? x - pressX : y - pressY);
		if (!dragging && std::fabs(travelled) > Renderer::getTouchSlop())
			dragging = true;

		if (dragging)
			scroll = pressScroll - travelled;

		return dragging;
	}

	// The press is over: true when it was a tap
	bool release()
	{
		const bool tap = pressed && !dragging;
		pressed = false;
		dragging = false;
		holdMs = 0;
		return tap;
	}

	// The press is dropped without being a tap (the view took it for something else)
	void cancel()
	{
		pressed = false;
		holdMs = 0;
	}

	// A press that has stayed still for long enough (to be called each update)
	bool longPress(int deltaTime)
	{
		if (!pressed || dragging)
			return false;

		holdMs += deltaTime;
		return holdMs >= LONG_PRESS_MS;
	}
};

#endif // ES_APP_VIEWS_POINTER_SCROLL_H
