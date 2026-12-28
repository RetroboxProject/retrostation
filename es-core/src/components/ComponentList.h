#pragma once
#ifndef ES_CORE_COMPONENTS_COMPONENT_LIST_H
#define ES_CORE_COMPONENTS_COMPONENT_LIST_H

#include "IList.h"
#include "LocaleES.h"
#include "components/ScrollbarComponent.h"
#include "math/Vector2i.h"

namespace ComponentListFlags
{
	enum UpdateType
	{
		UPDATE_ALWAYS,
		UPDATE_WHEN_SELECTED,
		UPDATE_NEVER
	};
};

struct ComponentListElement
{
	ComponentListElement(const std::shared_ptr<GuiComponent>& cmp = nullptr, bool resize_w = true)
		: component(cmp), resize_width(resize_w) { };

	std::shared_ptr<GuiComponent> component;
	bool resize_width;	
};

struct ComponentListRow
{
	ComponentListRow() 
	{
		selectable = true;
		group = false;
	};

	bool group;
	bool selectable;
	std::vector<ComponentListElement> elements;

	// The input handler is called when the user enters any input while this row is highlighted (including up/down).
	// Return false to let the list try to use it or true if the input has been consumed.
	// If no input handler is supplied (input_handler == nullptr), the default behavior is to forward the input to 
	// the rightmost element in the currently selected row.
	std::function<bool(InputConfig*, Input)> input_handler;

	// What choosing the row does (the rightmost element does it if there is nothing here). With a button it is when it is pressed, or
	// when it is let go for what its release would stop (the screensaver)
	std::function<void()> accept;
	bool acceptOnRelease = false;

	// What keeping the finger, or the button of the mouse, on the row does
	std::function<void()> held;
	
	inline void addElement(const std::shared_ptr<GuiComponent>& component, bool resize_width)
	{
		if (EsLocale::isRTL())
			elements.insert(elements.begin(), ComponentListElement(component, resize_width));
		else
			elements.push_back(ComponentListElement(component, resize_width));
	}

	inline void makeAcceptInputHandler(const std::function<void()>& func, bool onButtonRelease = false)
	{
		accept = func;
		acceptOnRelease = onButtonRelease;
	}
};

class ComponentList : public IList<ComponentListRow, std::string>
{
public:
	ComponentList(Window* window);

	void addRow(const ComponentListRow& row, bool setCursorHere = false, bool updateSize = true, const std::string& userData = "");
	void addGroup(const std::string& label, bool forceVisible = false);
	void removeLastRowIfGroup();

	void textInput(const char* text) override;
	bool input(InputConfig* config, Input input) override;
	bool accept() override;
	void update(int deltaTime) override;
	void render(const Transform4x4f& parentTrans) override;
	virtual std::vector<HelpPrompt> getHelpPrompts() override;

	void onSizeChanged() override;
	void onFocusGained() override;
	void onFocusLost() override;

	void setUpdateType(ComponentListFlags::UpdateType updateType) { mUpdateType = updateType;  }

	// The room at each side of a row, the least that a row is tall, and what the colors and the lines of the rows go on for at
	// each side of the list (a page has them from edge to edge of the screen)
	void setRowMetrics(float padding, float minHeight, float bleed = 0.0f);
	void followTheme() { mScrollbar.loadFromMenuTheme(); }

	bool moveCursor(int amt);
	inline int getCursorId() const { return mCursor; }

	std::string getSelectedUserData();
	
	float getTotalRowHeight() const;
	inline float getRowHeight(int row) const { return getRowHeight(mEntries.at(row).data); }

	inline void setCursorChangedCallback(const std::function<void(CursorState state)>& callback) { mCursorChangedCallback = callback; };
	inline const std::function<void(CursorState state)>& getCursorChangedCallback() const { return mCursorChangedCallback; };

	void saySelectedLine();

	virtual bool onMouseClick(int button, bool pressed, int x, int y) override;
	bool flings() const override { return true; }
	virtual void onMouseMove(int x, int y) override;
	virtual bool onMouseWheel(int delta) override;
	virtual bool hitTest(int x, int y, Transform4x4f& parentTransform, std::vector<GuiComponent*>* pResult = nullptr) override;

	inline void setReadOnly(bool value) { mReadOnly = value; }

protected:
	void onCursorChanged(const CursorState& state) override;
	void onScroll(int amt) override;

	virtual int onBeforeScroll(int cursor, int direction) override
	{ 
		int looped = cursor;
		while (cursor >= 0 && cursor < mEntries.size() && !mEntries[cursor].data.selectable)
		{
			cursor += direction;
			if (cursor == looped || cursor < 0 || cursor >= mEntries.size())
				return mCursor;
		}
		
		return cursor; 
	}

private:
	bool mFocused;
	int mOldCursor;

	void updateCameraOffset();
	void updateElementPosition(const ComponentListRow& row, float yOffset = -1.0);
	void updateElementSize(const ComponentListRow& row);
	
	float getRowHeight(const ComponentListRow& row) const;
	float getNaturalRowHeight(const ComponentListRow& row) const; // what the row measures before the menu row factor

	float mRowPadding = 10.0f;
	float mMinRowHeight = 0.0f;
	const float mRowScale = Renderer::ScreenSettings::menuRowScale(); // (asked for once: it is used for every row at every frame)
	float mBleed = 0.0f;
	float mSelectorBarOffset;
	float mCameraOffset;

	ComponentListFlags::UpdateType mUpdateType = ComponentListFlags::UpdateType::UPDATE_WHEN_SELECTED;

	std::function<void(CursorState state)> mCursorChangedCallback;

	ScrollbarComponent mScrollbar;
	int		  mHotRow;
	int		  mPressedRow;
	int		  mPressedTime = 0; // (ms)
	Vector2i  mPressedPoint;
	Vector2i  mPressOrigin;      // where the press began
	bool      mSlopPassed = false; // it has travelled enough to be a drag and not a tap
	bool	  mIsDragging;
	bool	  mReadOnly;
};

#endif // ES_CORE_COMPONENTS_COMPONENT_LIST_H
