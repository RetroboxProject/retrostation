#pragma once

#ifndef ES_CORE_COMPONENTS_SCROLLBAR_COMPONENT_H
#define ES_CORE_COMPONENTS_SCROLLBAR_COMPONENT_H

#include "GuiComponent.h"

// The bar of everything that scrolls. It is there whenever the content does not fit (unless it hides itself: see setAutoHide),
// and it is thicker while the content is dragged with a finger or the mouse, and for a while since the last touch.
// It looks the same everywhere, whatever the theme (a gray with a faint shadow, that is seen over anything), but in the lists that
// are of the theme (see fromTheme).
class ScrollbarComponent : public GuiComponent
{
public:
	ScrollbarComponent(Window* window);

	bool isEnabled() const { return mColor != 0; }

	void render(const Transform4x4f& parentTrans) override;

	// What scrolls: the bar goes along its right side, or its bottom
	void setContainerBounds(Vector3f position, Vector2f size, bool vertical = true);

	// How long the content is, and how much of it is seen
	void setRange(float content, float page)
	{
		mContent = content;
		mPage = page;
	}

	void setScrollPosition(float position);

	// Where the content is when the bar is held at a point (from the start of the bar)
	float scrollAt(float point) const;

	// Is a finger or the mouse, at a point of the screen, on the bar?
	bool touches(int x, int y) const;

	// It is only seen for a while after the content moves
	void setAutoHide(bool autoHide) { mAutoHide = autoHide; }
	bool isShown() const { return fits() && (!mAutoHide || mShown > 0.0f); }

	void fromTheme(const std::shared_ptr<ThemeData>& theme, const std::string& view, const std::string& element, const std::string& containerType);

private:
	void setAlignment(const std::string& alignment);
	void animate();

	bool fits() const { return mContent - mPage >= 1.0f; } // (there is something to scroll)
	float length() const { return mVertical ? mSize.y() : mSize.x(); }
	float thickness() const { return mVertical ? mSize.x() : mSize.y(); }
	float thumbLength() const;

	float mContent = 0.0f;
	float mPage = 1.0f;
	float mPosition = 0.0f;

	float mCornerSize = 0.5f;   // (of its thickness)
	float mScrollSize = 0.006f; // (of the width of the screen)
	unsigned int mColor = 0x9A9A9AC0;
	bool mShadow = true;

	unsigned int mDrawnAt = 0;
	int mMovedTime = 0;   // what is left of the time since the content moved
	int mTouchedTime = 0; // ...and since it was touched, once it is dragged
	float mShown = 0.0f;  // from hidden to shown, and from its usual thickness to the one of the touch
	float mThick = 0.0f;

	bool mReversed = false;
	bool mOuter = false;
	bool mVertical = true;
	bool mAutoHide = false;
};

#endif // ES_CORE_COMPONENTS_SCROLLBAR_COMPONENT_H
