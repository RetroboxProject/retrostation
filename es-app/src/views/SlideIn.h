#pragma once
#ifndef ES_APP_VIEWS_SLIDE_IN_H
#define ES_APP_VIEWS_SLIDE_IN_H

#include "math/Misc.h"
#include "views/MainTabs.h"

// The way a screen that sits below Home comes up from the bottom edge and goes back down (the time is the one of the
// moves between sections; with transitions off it is instant)
class SlideIn
{
public:
	SlideIn() : mProgress(0), mClosing(false), mInstant(sectionTransitionStyle() == "instant")
	{
		if (mInstant)
			mProgress = 1.0f;
	}

	void update(int deltaTime)
	{
		const float step = deltaTime / SECTION_SLIDE_TIME;
		mProgress = mClosing ? mProgress - step : mProgress + step;
		mProgress = mProgress < 0.0f ? 0.0f : (mProgress > 1.0f ? 1.0f : mProgress);
	}

	void close()
	{
		mClosing = true;
		if (mInstant)
			mProgress = 0.0f;
	}

	bool closing() const { return mClosing; }
	bool finished() const { return mClosing && mProgress <= 0.0f; }

	// How far down the screen is, in pixels
	float offset(float height) const { return (1.0f - Math::easeOutCubic(mProgress)) * height; }

private:
	float mProgress;
	bool mClosing;
	bool mInstant;
};

#endif
