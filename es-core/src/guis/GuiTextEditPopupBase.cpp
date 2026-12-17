#include "guis/GuiTextEditPopupBase.h"

#include "utils/StringUtil.h"

GuiTextEditPopupBase::GuiTextEditPopupBase(Window* window, const std::string& title, const std::string& initValue, bool multiLine, int gridRows)
	: GuiComponent(window), mBackground(window, ":/frame.png"), mGrid(window, Vector2i(1, gridRows)), mMultiLine(multiLine)
{
	setTag("popup");

	auto theme = ThemeData::getMenuTheme();
	mBackground.applyMenuBackground(theme->Background);

	addChild(&mBackground);
	addChild(&mGrid);

	mTitle = std::make_shared<TextComponent>(mWindow, Utils::String::toUpper(title), theme->Title.font, theme->Title.color, ALIGN_CENTER);

	mText = std::make_shared<TextEditComponent>(mWindow);
	mText->setValue(initValue);

	if (!multiLine)
		mText->setCursor(initValue.size());
}
