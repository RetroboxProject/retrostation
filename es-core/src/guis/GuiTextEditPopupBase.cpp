#include "guis/GuiTextEditPopupBase.h"

#include "utils/StringUtil.h"

#ifdef __ANDROID__
#include <SDL_hints.h>
#endif

GuiTextEditPopupBase::GuiTextEditPopupBase(Window* window, const std::string& title, const std::string& initValue, bool multiLine, int gridRows, bool ownKeyboard)
	: GuiComponent(window), mBackground(window, ":/frame.png"), mGrid(window, Vector2i(1, gridRows)), mMultiLine(multiLine)
{
	setTag("popup");

#ifdef __ANDROID__
	// The keyboard of the system is not for a window that has its own (the SDL of some Linux distributions does not have this yet)
	SDL_SetHint(SDL_HINT_ENABLE_SCREEN_KEYBOARD, ownKeyboard ? "0" : "1");
#endif

	auto theme = ThemeData::getMenuTheme();
	mBackground.applyMenuBackground(theme->Background);

	addChild(&mBackground);
	addChild(&mGrid);

	mTitle = std::make_shared<TextComponent>(mWindow, Utils::String::toUpper(title), theme->Title.font, theme->Title.color, ALIGN_CENTER);

	mText = std::make_shared<TextEditComponent>(mWindow);
#ifdef __ANDROID__
	mText->setSystemField(!ownKeyboard);
#endif
	mText->setValue(initValue);

	if (!multiLine)
		mText->setCursor(initValue.size());
}

// A click in the field writes in it
bool GuiTextEditPopupBase::onMouseClick(int button, bool pressed, int, int)
{
	if (button != 1 || !pressed || !mText->isMouseOver())
		return false;

	// (the cursor that goes where it is would close the keyboard, and open it again)
	if (mGrid.getSelectedComponent() != mText)
		mGrid.setCursorTo(mText);

	mText->startEditing();
	return true;
}
