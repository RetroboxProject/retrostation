#pragma once
#ifndef ES_APP_GUIS_GUI_SWITCH_LAYOUT_H
#define ES_APP_GUIS_GUI_SWITCH_LAYOUT_H

#include "components/ComponentList.h"
#include "components/ImageComponent.h"
#include "components/TextComponent.h"
#include "HelpPrompt.h"
#include "InputConfig.h"
#include "guis/SwitchStyle.h"
#include "math/Transform4x4f.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>

class GuiSettings;
class Window;

// The layout of the menus like the one of the System Settings of the Nintendo Switch: a title on top, the sections on the left
// and, on the right, what the highlighted section has, with the help of the buttons under a separator at the bottom (the
// way the overlay of Retrobox draws it). The sections are the ones that already exist (GuiSettings): instead of opening over
// the screen, the window they ask the stack for is taken and its list is shown in the right panel. What those open in turn
// (the third level) is shown over everything, as before.
class SwitchLayout
{
public:
	SwitchLayout(Window* window, GuiComponent* owner);
	~SwitchLayout();

	static bool enabled();

	// What the main menu offers. The sections of settings that only build a list are shown just by highlighting them;
	// the other sections are built when they are accepted, and the actions are done then
	void addEntry(const std::string& name, bool arrow, const std::function<void()>& func, const std::string& iconName);
	void setTitle(const std::string& text) { mTitleText = text; }
	void finish();

	bool input(InputConfig* config, Input input);

	// The settings that are open are closed (keeping what was changed in them)
	void closeAll() { closePanes(); mFocusPane = false; mShown = -1; }
	void update(int deltaTime);
	void render(const Transform4x4f& trans);

private:
	struct Entry
	{
		std::string name;
		std::function<void()> func;
		bool arrow;
		bool preview;
		std::shared_ptr<TextComponent> label;
		std::shared_ptr<ImageComponent> icon;
	};

	// While it is alive, the settings pushed go to the panel
	class Capture
	{
	public:
		Capture(SwitchLayout* layout, bool everything);
		~Capture();

	private:
		SwitchLayout* mLayout;
		std::function<bool(GuiComponent*)> mPrevious;
		bool mPreviousEverything;
	};

	bool capture(GuiComponent* gui);
	void showSection(int index);
	void openSection(int index);
	void closePanes();
	void popPane();
	void focusPane(bool pane);
	void placePane();
	void moveCursor(int amount);
	void updateSlide(int deltaTime);
	void renderNav(const Transform4x4f& trans);
	std::vector<HelpPrompt> helpPrompts();
	std::shared_ptr<ComponentList> paneList() const;

	Window* mWindow;
	GuiComponent* mOwner;
	std::vector<Entry> mEntries;
	std::string mTitleText;

	std::vector<GuiSettings*> mPanes; // the section (the pages that it opens are not here: they are over everything)
	std::vector<GuiComponent*> mDiscard;
	bool mTouched;      // something was done in the panel, so it is closed saving what changed
	bool mFocusPane;
	bool mInInput;
	bool mCapturingEverything;
	int mCursor;
	int mScroll;
	int mShown;
	int mWanted;
	int mWaited;
	int mHeld;          // the direction of the button held, to repeat it
	int mHeldTime;

	SwitchStyle mStyle;
	float mSlide;       // 0: the sections have their width; 1: narrower, as the settings of one are open

	// the layout, in pixels
	float mMargin, mHeaderH, mNavWide, mNavNarrow, mNavW, mIconSize, mNavTop, mNavBottom, mRowH, mPaneX, mPaneW, mLine, mBorder;
};

#endif
