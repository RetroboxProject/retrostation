#pragma once
#ifndef ES_CORE_FLING_H
#define ES_CORE_FLING_H

#include "math/Vector2f.h"
#include "math/Vector2i.h"
#include "renderers/Renderer.h"

#include <SDL_timer.h>
#include <algorithm>
#include <cmath>
#include <vector>

// The pointer (the mouse or a finger) of a drag, that goes on by itself when it is let go while it moves, slower and slower.
// Who has the drag only sees a pointer that keeps moving (see Window), so it needs to know nothing about this. A pointer that
// comes back while it goes on takes it from where it is.
// The times are the ones of the events: a slow frame does not change how fast the pointer was.
class Fling
{
public:
	void press(const Vector2i& point, Uint32 time) { begin(point, Vector2i(0, 0), time); }

	// The pointer takes what goes on: it is not a new press, and what it is over does not matter
	void grab(const Vector2i& point, Uint32 time) { begin(point, mPoint - point, time); }

	// Where the pointer is for who has the drag
	Vector2i move(const Vector2i& point, Uint32 time)
	{
		mPoint = point + mOffset;
		mSamples.erase(mSamples.begin(), std::find_if(mSamples.begin(), mSamples.end(), [time](const Sample& sample) { return time - sample.time <= SAMPLE_MS; }));
		mSamples.push_back({ time, mPoint });
		mTravelled = mTravelled || std::hypot((float)(mPoint.x() - mOrigin.x()), (float)(mPoint.y() - mOrigin.y())) > Renderer::getTouchSlop();
		return mPoint;
	}

	// The pointer was let go: true if it goes on
	bool release(Uint32 time)
	{
		if (mSamples.size() < 2 || time - mSamples.back().time > REST_MS || (!mTravelled && !grabbed()))
			return false;

		const Vector2i travelled = mSamples.back().point - mSamples.front().point;
		const float elapsed = (float)std::max<Uint32>(mSamples.back().time - mSamples.front().time, 10);
		mSpeed = Vector2f(travelled.x() / elapsed, travelled.y() / elapsed);

		// (in heights of the screen for each millisecond)
		const float height = (float)Renderer::getScreenHeight();
		const float speed = std::hypot(mSpeed.x(), mSpeed.y()) / height;
		if (speed < MIN_SPEED)
			return false;

		mSpeed = mSpeed * std::min(1.0f, MAX_SPEED / speed);
		mDuration = SLOWDOWN_MS * std::log(std::min(speed, MAX_SPEED) / STOP_SPEED);
		mOrigin = mPoint;
		mStart = SDL_GetTicks();
		mRunning = true;
		return true;
	}

	bool running() const { return mRunning; }

	// It goes on, but so slowly that a pointer let go at that speed would have stayed where it was
	bool fading() const
	{
		const float speed = std::hypot(mSpeed.x(), mSpeed.y()) / (float)Renderer::getScreenHeight();
		return speed * std::exp(-(float)(SDL_GetTicks() - mStart) / SLOWDOWN_MS) < MIN_SPEED;
	}

	bool grabbed() const { return mOffset != Vector2i(0, 0); }
	const Vector2i& point() const { return mPoint; }

	// Moves it: false when it does not go any farther
	bool step()
	{
		const float elapsed = (float)(SDL_GetTicks() - mStart);
		const float distance = SLOWDOWN_MS * (1.0f - std::exp(-elapsed / SLOWDOWN_MS));
		mPoint = mOrigin + Vector2i((int)std::round(mSpeed.x() * distance), (int)std::round(mSpeed.y() * distance));
		return elapsed < mDuration;
	}

	void stop() { mRunning = false; }

private:
	struct Sample
	{
		Uint32 time;
		Vector2i point;
	};

	static constexpr Uint32 SAMPLE_MS = 100;	  // the speed is the one of the last moments
	static constexpr Uint32 REST_MS = 50;		  // a pointer that stopped before it was let go stays there
	static constexpr float SLOWDOWN_MS = 400.0f; // the larger, the farther it goes
	static constexpr float MIN_SPEED = 0.0003f, MAX_SPEED = 0.008f, STOP_SPEED = 0.00004f;

	void begin(const Vector2i& point, const Vector2i& offset, Uint32 time)
	{
		mRunning = false;
		mOffset = offset;
		mOrigin = point + offset;
		mTravelled = false;
		mSamples.clear();
		move(point, time);
	}

	std::vector<Sample> mSamples;
	Vector2i mPoint, mOffset;
	Vector2i mOrigin; // where the drag, or what goes on after it, began
	Vector2f mSpeed;
	Uint32 mStart = 0;
	float mDuration = 0.0f;
	bool mTravelled = false; // it is a drag, not a tap
	bool mRunning = false;
};

#endif // ES_CORE_FLING_H
