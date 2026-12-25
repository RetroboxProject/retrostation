#pragma once
#ifndef ES_APP_GUIS_GUI_CLOCK_H
#define ES_APP_GUIS_GUI_CLOCK_H

#include "GuiComponent.h"
#include "components/ButtonComponent.h"
#include "components/RoundButton.h"
#include "components/TextComponent.h"
#include "views/HeldDirection.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

// A clock to choose a time: the hours, the minutes and the seconds (and AM or PM), each with an arrow over it and another under it.
// Up and down change the one that has the cursor, and left and right go to the others. The figures of a keyboard are written on it;
// without one, there is a box to write them (pressing Y, or a tap on the one that has the cursor)
class GuiClock : public GuiComponent
{
public:
	// It starts in the time that it is; onPick is called with the chosen one, as HH:MM:SS (of 24 hours)
	GuiClock(Window* window, const std::function<void(const std::string&)>& onPick);

	bool input(InputConfig* config, Input input) override;
	bool onMouseClick(int button, bool pressed, int x, int y) override;
	void update(int deltaTime) override;
	void render(const Transform4x4f& parentTrans) override;
	std::vector<HelpPrompt> getHelpPrompts() override;

private:
	enum Part { HOURS = 0, MINUTES, SECONDS, HALF }; // (the half of the day: AM or PM)

	bool accept() override;
	void select(int part);
	void change(int part, int step);
	void writeFigure(int figure);
	void askFigures();

	int shown(int part) const;           // the hours are of 12 or of 24
	void set(int part, int value);
	int highest(int part) const { return part == HOURS ? (mOf12 ? 12 : 23) : 59; }

	const bool mOf12;
	const std::function<void(const std::string&)> mOnPick;

	int mTime[3]; // hours (0 to 23), minutes and seconds
	int mPart = HOURS;
	int mWritten = 0; // figures that were written of the part

	struct Column
	{
		std::unique_ptr<RoundButton> up, down;
		std::unique_ptr<TextComponent> text;
	};
	std::vector<Column> mColumns;
	TextComponent mTitle;
	TextComponent mColon;
	ButtonComponent mAccept;
	HeldDirection mHeld;

	float mX, mY, mW, mH; // the window
};

#endif // ES_APP_GUIS_GUI_CLOCK_H
