#pragma once
#ifndef ES_CORE_COMPONENTS_TEXT_EDIT_COMPONENT_H
#define ES_CORE_COMPONENTS_TEXT_EDIT_COMPONENT_H

#include "components/NinePatchComponent.h"
#include "GuiComponent.h"

#include <vector>

class Font;
class TextCache;

// Used to enter text. It has the selection, the clipboard and the undo that any text field has, with the keys of a keyboard.
class TextEditComponent : public GuiComponent
{
public:
	TextEditComponent(Window* window);
	~TextEditComponent();
	
	void textInput(const char* text) override;
	bool input(InputConfig* config, Input input) override;
	void update(int deltaTime) override;
	void render(const Transform4x4f& parentTrans) override;

	void onFocusGained() override;
	void onFocusLost() override;

	void onSizeChanged() override;

	void setValue(const std::string& val) override;
	std::string getValue() const override;

	inline bool isEditing() const { return mEditing; };
	inline const std::shared_ptr<Font>& getFont() const { return mFont; }

	void setCursor(size_t pos);

	virtual std::vector<HelpPrompt> getHelpPrompts() override;

	void startEditing(); 
	void stopEditing(); 

#ifdef __ANDROID__
	// While it is written in, the text field of Android is over it (see AndroidBridge): it does all that is done with the text
	void setSystemField(bool value) { mSystemField = value; }
#endif

private:
	bool hasAnyKeyPressed();

	void onTextChanged();
	void onCursorChanged();

	void updateCursorRepeat(int deltaTime);
	void moveCursor(int amt); // (with shift, what it goes over is selected)

	// What is written, and where the cursor was
	struct Step
	{
		std::string text;
		unsigned int cursor;
	};

	bool hasSelection() const { return mMark != mCursor; }
	void replaceSelection(const std::string& text, bool typing = false);
	void selectAll();
	void copy();
	void cut();
	void paste();

	void saveStep(bool typing); // before each change: what is typed in a row is one step
	void goToStep(std::vector<Step>& from, std::vector<Step>& to);
	void shortcut(int key); // the ones with control

	Vector2f getCursorOffset(size_t pos);
	void renderSelection();

	bool isMultiline();
	Vector2f getTextAreaPos() const;
	Vector2f getTextAreaSize() const;

	std::string mText;
	bool mFocused;
	bool mEditing;
	unsigned int mCursor; // cursor position in characters
	unsigned int mMark = 0; // the other end of what is selected: with nothing selected, it is where the cursor is

	std::vector<Step> mUndo, mRedo;
	bool mTyping = false; // what is typed now goes in the last step

	void openInput(); // the keyboard
	void closeInput();
	bool isInputClosed() const; // (by the user)

#ifdef __ANDROID__
	bool mSystemField = false;
	Renderer::Rect mSystemFieldPlace; // where it was told to be
#endif

	int mCursorRepeatTimer;
	int mCursorRepeatDir;

	Vector2f mScrollOffset;

	NinePatchComponent mBox;

	std::shared_ptr<Font> mFont;
	std::unique_ptr<TextCache> mTextCache;

	int mBlinkTime;
	bool mDeferTextInputStart;
};

#endif // ES_CORE_COMPONENTS_TEXT_EDIT_COMPONENT_H
