#pragma once
#ifndef ES_APP_VIEWS_HELD_DIRECTION_H
#define ES_APP_VIEWS_HELD_DIRECTION_H

// A direction of the pad that is held: after a moment it repeats, as in the game lists. The view says when it is
// pressed and released, and each update gives the repeats that are due.
struct HeldDirection
{
	static const int DELAY = 380; // ms until the first repeat
	static const int RATE = 85;   // ms between repeats

	int dx = 0;
	int dy = 0;
	int ms = 0;

	bool active() const { return dx != 0 || dy != 0; }

	void press(int x, int y)
	{
		dx = x;
		dy = y;
		ms = -DELAY;
	}

	void release() { dx = dy = 0; }

	// "hasInput": the view is the one that gets the input (if something else has it, the release would never
	// come here, so the repeat ends). "step" is called with the direction for each repeat that is due.
	template <typename Step>
	void update(int deltaTime, bool hasInput, Step step)
	{
		if (!active())
			return;

		if (!hasInput)
		{
			release();
			return;
		}

		ms += deltaTime;
		while (ms >= RATE && active()) // (a step may end the repeat)
		{
			ms -= RATE;
			step(dx, dy);
		}
	}
};

#endif // ES_APP_VIEWS_HELD_DIRECTION_H
