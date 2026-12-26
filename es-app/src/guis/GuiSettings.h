#pragma once
#ifndef ES_APP_GUIS_GUI_SETTINGS_H
#define ES_APP_GUIS_GUI_SETTINGS_H

#include "components/MenuComponent.h"

class SwitchComponent;
template<typename T>
class OptionListComponent;

// What GuiFileBrowser, that is one of these menus, can be asked for
struct FileBrowserTypes
{
	enum FileTypes
	{
		IMAGES = 1,
		MANUALS = 2,
		VIDEO = 4,
		DIRECTORY = 8,
		FILES = 16,

		ALL = 255
	};
};

// This is just a really simple template for a GUI that calls some save functions when closed.
class GuiSettings : public GuiComponent
{
public:
	GuiSettings(Window* window, 
		const std::string& title,
		const std::string& customButton = "",
		const std::function<void(GuiSettings*)>& func = nullptr,
		bool popup = false, // a window over what it belongs to, also when the menus are pages
		bool tabbedUI = false);
	GuiSettings(Window* window, const std::string& title, bool tabbedUI);
	GuiSettings(Window* window, const std::string& title, const char* customButton) : GuiSettings(window, title, std::string(customButton)) { } // (it would be taken as the bool)

	virtual ~GuiSettings(); // just calls save();

	void save();
	void close();

	inline void setUpdateType(ComponentListFlags::UpdateType updateType) 
	{ 		
		mMenu.setUpdateType(updateType); 
	}

	inline void clear()
	{
		mMenu.clear();
	}

	inline void addRow(const ComponentListRow& row) 
	{ 
		mMenu.addRow(row); 
	}

        inline void addWithLabel(const std::string& label, const std::shared_ptr<GuiComponent>& comp, bool setCursorHere = false, const std::function<void()>& func = nullptr, const std::string& iconName = "")
	{ 
		mMenu.addWithLabel(label, comp, func, iconName, setCursorHere);
	}

	inline void addWithDescription(const std::string& label, const std::string& description, const std::shared_ptr<GuiComponent>& comp, bool setCursorHere = false) 
	{ 
		mMenu.addWithDescription(label, description, comp, nullptr, "", setCursorHere, true); 
	}

	inline void addWithDescription(const std::string& label, const std::string& description, const std::shared_ptr<GuiComponent>& comp, const std::function<void()>& func, const std::string iconName = "", bool setCursorHere = false, /*bool invert_when_selected = true,*/ bool multiLine = false) 
	{ 
		mMenu.addWithDescription(label, description, comp, func, iconName, setCursorHere, multiLine); 
	}

	inline void addSaveFunc(const std::function<void()>& func) 
	{ 
		mSaveFuncs.push_back(func); 
	}

	inline void addEntry(const std::string name, bool add_arrow = false, const std::function<void()>& func = nullptr, const std::string iconName = "", bool onButtonRelease = false, bool setCursorHere = false) 
	{ 
		mMenu.addEntry(name, add_arrow, func, iconName, setCursorHere, onButtonRelease); 
	}

	inline void addGroup(const std::string& label) 
	{ 
		mMenu.addGroup(label); 
	}

	inline void removeLastRowIfGroup() 
	{ 
		mMenu.removeLastRowIfGroup(); 
	}

	inline void updateSize()
	{
		mMenu.updateSize();
	}
	
	void addInputTextConfigRow(const std::string& title, const std::string& settingsID, bool password, bool storeInSettings = false, const std::function<void(Window*, std::string/*title*/, std::string /*value*/, const std::function<void(std::string)>& onsave)>& customEditor = nullptr);
  	void addInputTextRow(const std::string& title, const std::string& value, bool password, const std::function<void(Window*, std::string/*title*/, std::string /*value*/, const std::function<void(std::string)>& onsave)>& customEditor = nullptr, const std::function<void(std::string)>& onsave = nullptr);
	void addFileBrowser(const std::string& title, const std::string& settingsID, FileBrowserTypes::FileTypes type, bool storeInSettings = false);
	
	std::shared_ptr<SwitchComponent> addSwitch(const std::string& title, const std::string& settingsID, bool storeInSettings, const std::function<void()>& onChanged = nullptr, const std::string& iconName = "") { return addSwitch(title, "", settingsID, storeInSettings, onChanged, iconName); }
	std::shared_ptr<SwitchComponent> addSwitch(const std::string& title, const std::string& description, const std::string& settingsID, bool storeInSettings, const std::function<void()>& onChanged, const std::string& iconName = "");

	std::shared_ptr<OptionListComponent<std::string>> addOptionList(const std::string& title, const std::vector<std::pair<std::string, std::string>>& values, const std::string& settingsID, bool storeInSettings, const std::function<void()>& onChanged = nullptr, const std::string& iconName = "") { return addOptionList(title, "", values, settingsID, storeInSettings, onChanged, iconName); }
	std::shared_ptr<OptionListComponent<std::string>> addOptionList(const std::string& title, const std::string& description, const std::vector<std::pair<std::string, std::string>>& values, const std::string& settingsID, bool storeInSettings, const std::function<void()>& onChanged, const std::string& iconName = "");

	void addSubMenu(const std::string& label, const std::function<void()>& func);

    inline void setSave(bool sav) { mDoSave = sav; };

	// Closes everything over the main view. A settings menu closed from here keeps what was changed in it (and tells what
	// follows from it), as if it was closed with B: deleting it would lose the changes
	static void closeAll(Window* window);

	// There is nothing under it yet: closing everything leaves it (see GuiWelcome)
	virtual bool isFirstScreen() const { return false; }
	bool coversScreen() const override { return mMenu.isPageStyle() && !mClosing && !isArriving(); }

	// The button that does it: the one that opened what is in front
	static const char* closeButton();

	bool input(InputConfig* config, Input input) override;
	void render(const Transform4x4f& parentTrans) override;
	std::vector<HelpPrompt> getHelpPrompts() override;

	MenuComponent& getMenu() { return mMenu; }

	inline void onFinalize(const std::function<void()>& func) { mOnFinalizeFunc = func; };

	bool getVariable(const std::string name) 
	{
		if (mVariableMap.find(name) == mVariableMap.cend())
			return false;

		return mVariableMap[name];
	}

	void keepMenuPosition() { mKeepMenuPosition = true; }

	void update(int deltaTime) override;
	void topWindow(bool isTop) override;
	void setVariable(const std::string name, bool value) { mVariableMap[name] = value; }

	void setTitle(const std::string title) { mMenu.setTitle(title); }
	void setSubTitle(const std::string text) { mMenu.setSubTitle(text); }
	void setTitleImage(std::shared_ptr<ImageComponent> titleImage, bool replaceTitle = false) { mMenu.setTitleImage(titleImage, replaceTitle); }

	bool checkNetwork();

	virtual bool onMouseClick(int button, bool pressed, int x, int y);
	bool hitTest(int x, int y, Transform4x4f& parentTransform, std::vector<GuiComponent*>* pResult = nullptr) override;
	
	// Tabs
	void addTab(const std::string label, const std::string value = "", bool setCursorHere = false) { mMenu.addTab(label, value, setCursorHere); }
	void setOnTabIndexChanged(const std::function<void()>& callback);
	int getTabIndex();

	void clearSaveFuncs() { mSaveFuncs.clear(); }

protected:		
	virtual void OnTabChanged(int newIndex) { };

	// The last of the buttons, for the menus that have others (they pass "-----" and say when). A page goes back with the
	// arrow by its title, and does not have it
	void addBackButton();

	// B, the arrow and the button to go back: a menu can ask before
	virtual void goBack() { closeAnimated(); }

	// Whether it is still coming in (see render())
	bool isArriving() const;
	bool isClosing() const { return mClosing; }

	MenuComponent mMenu;

private:
	void closeAnimated();
	int mSlideIn = 0;
	bool mClosing = false;
	bool mDoSave = true;

	std::vector< std::function<void()> > mSaveFuncs;
	std::function<void()> mOnFinalizeFunc;

	std::map<std::string, bool> mVariableMap;

	bool			mKeepMenuPosition = false;
};

#endif // ES_APP_GUIS_GUI_SETTINGS_H
