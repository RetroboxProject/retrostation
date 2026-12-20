#pragma once
#ifndef ES_APP_GUIS_GUI_SWITCH_LAYOUT_H
#define ES_APP_GUIS_GUI_SWITCH_LAYOUT_H

#include "components/ComponentList.h"
#include "HelpPrompt.h"
#include "InputConfig.h"
#include "math/Transform4x4f.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>

class GuiSettings;
class TextComponent;
class Window;

// The layout of the menus like the one of the System Settings of the Nintendo Switch: the sections on the left and, on the right,
// what the highlighted section has. The sections are the ones that already exist (GuiSettings): instead of opening over the
// screen, the window they ask the stack for is taken and its list is shown in the right panel.
class SwitchLayout
{
public:
	SwitchLayout(Window* window, GuiComponent* owner);
	~SwitchLayout();

	static bool enabled();

	// What the main menu offers. The sections of settings can be shown in the panel just by highlighting them;
	// the rest (actions, other kinds of windows) are done when they are accepted
	void addEntry(const std::string& name, bool arrow, const std::function<void()>& func, const std::string& iconName);
	void setFooter(const std::string& text);
	void finish();

	bool input(InputConfig* config, Input input);
	void update(int deltaTime);
	void render(const Transform4x4f& trans);
	std::vector<HelpPrompt> getHelpPrompts();

private:
	struct Entry
	{
		std::string name;
		std::function<void()> func;
		bool preview;
	};

	// While it is alive, the windows pushed go to the panel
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
	void closePanes();
	void popPane();
	void focusPane(bool pane);
	void placePane();
	std::shared_ptr<ComponentList> paneList() const;

	Window* mWindow;
	GuiComponent* mOwner;
	std::vector<Entry> mEntries;
	std::shared_ptr<ComponentList> mNav;
	std::shared_ptr<TextComponent> mFooter;

	std::vector<GuiSettings*> mPanes; // the section and, over it, the pages that it opened
	std::vector<GuiComponent*> mDiscard;
	bool mTouched;      // something was done in the panel, so it is closed saving what changed
	bool mFocusPane;
	bool mCapturingEverything;
	int mShown;
	int mWanted;
	int mWaited;

	// the layout, in pixels
	float mLeftW, mTop, mBottom, mPaneX, mPaneW;
};

#endif
