#pragma once
#ifndef ES_APP_COMPONENTS_ROUND_BUTTON_H
#define ES_APP_COMPONENTS_ROUND_BUTTON_H

#include "GuiComponent.h"
#include "components/ImageComponent.h"

#include <functional>
#include <string>

// A disc with an icon for the mouse and the touch, that looks as the ones of the game view and answers as the ones of the dock: it
// lights up under the mouse, more when it is pressed (with the outline of the cursor), and acts when it is let go over it.
class RoundButton : public GuiComponent
{
public:
	RoundButton(Window* window, const std::string& icon, const std::function<void()>& action);
	~RoundButton();

	void update(int deltaTime) override;
	void render(const Transform4x4f& parentTrans) override;
	void onSizeChanged() override;
	bool onMouseClick(int button, bool pressed, int x, int y) override;

private:
	bool pressed() const { return mPressed && mIsMouseOver; }

	ImageComponent mIcon;
	std::function<void()> mAction;
	float mLight = 0.0f;
	bool mPressed = false;
};

#endif // ES_APP_COMPONENTS_ROUND_BUTTON_H
