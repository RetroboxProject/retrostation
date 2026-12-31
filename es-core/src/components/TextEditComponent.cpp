#include "components/TextEditComponent.h"

#include "resources/Font.h"
#include "utils/StringUtil.h"
#include "LocaleES.h"
#include "Window.h"

#include <SDL_clipboard.h>

#ifdef __ANDROID__
#include "platform/android/AndroidBridge.h"
#include "resources/ResourceManager.h"
#endif

#define TEXT_PADDING_HORIZ 10
#define TEXT_PADDING_VERT 2

#define CURSOR_REPEAT_START_DELAY 500
#define CURSOR_REPEAT_SPEED 28 // lower is faster

#define BLINKTIME	1000

TextEditComponent::TextEditComponent(Window* window) : GuiComponent(window),
	mBox(window, ":/textinput_ninepatch.png"), mFocused(false), 
	mScrollOffset(0.0f, 0.0f), mCursor(0), mEditing(false), mFont(Font::get(FONT_SIZE_MEDIUM)), 
	mCursorRepeatDir(0)
{
	mBlinkTime = 0;
	mDeferTextInputStart = false;

	auto theme = ThemeData::getMenuTheme();
	mBox.setImagePath(ThemeData::getMenuTheme()->Icons.textinput_ninepatch);

	addChild(&mBox);
	
	onFocusLost();

	setSize(4096, mFont->getHeight() + TEXT_PADDING_VERT);
}

// (the window closes with the text still being written: a button of it was touched)
TextEditComponent::~TextEditComponent()
{
	mWindow->unregisterPostedFunctions(this);
	if (mEditing)
		closeInput();
}

void TextEditComponent::onFocusGained()
{
	mFocused = true;
	mBox.setImagePath(ThemeData::getMenuTheme()->Icons.textinput_ninepatch_active);	

	mWindow->postToUiThread([this]() { startEditing(); }, this);
}

void TextEditComponent::onFocusLost()
{
	mFocused = false;
	mBox.setImagePath(ThemeData::getMenuTheme()->Icons.textinput_ninepatch);
	
	mWindow->postToUiThread([this]() { stopEditing(); }, this);
}

void TextEditComponent::onSizeChanged()
{
	GuiComponent::onSizeChanged();
	mBox.fitTo(mSize, Vector3f::Zero(), Vector2f(-34, -32 - TEXT_PADDING_VERT));
	onTextChanged(); // wrap point probably changed
}

void TextEditComponent::setValue(const std::string& val)
{
	mText = val;
	mMark = mCursor;
	mUndo.clear();
	mRedo.clear();
	onTextChanged();
}

std::string TextEditComponent::getValue() const
{
#ifdef __ANDROID__
	if (mSystemField && mEditing)
		return AndroidBridge::textFieldText();
#endif

	return mText;
}

void TextEditComponent::textInput(const char* text)
{
	if (!mEditing)
		return;

	mCursorRepeatDir = 0;
	if (text[0] == '\b')
	{
		if (!hasSelection())
			mMark = (unsigned int)Utils::String::prevCursor(mText, mCursor);

		replaceSelection("", true);
	}
	else if (!hasSelection() && mCursor > 2 && Utils::String::isKorean(text) && Utils::String::isKorean(mText.substr(mCursor - 3, 3).c_str()))
	{
		saveStep(true);
		Utils::String::koreanTextInput(text, mText, mCursor);
		mMark = mCursor;
		onTextChanged();
		onCursorChanged();
	}
	else
		replaceSelection(text, true);
}

void TextEditComponent::saveStep(bool typing)
{
	if (!typing || !mTyping)
		mUndo.push_back({ mText, mCursor });

	mRedo.clear();
	mTyping = typing;
}

void TextEditComponent::goToStep(std::vector<Step>& from, std::vector<Step>& to)
{
	if (from.empty())
		return;

	to.push_back({ mText, mCursor });
	mText = from.back().text;
	mCursor = mMark = from.back().cursor;
	from.pop_back();

	mTyping = false;
	onTextChanged();
	onCursorChanged();
}

void TextEditComponent::replaceSelection(const std::string& text, bool typing)
{
	if (text.empty() && !hasSelection())
		return;

	saveStep(typing);

	const size_t start = std::min(mCursor, mMark);
	mText.replace(start, std::max(mCursor, mMark) - start, text);
	mCursor = mMark = (unsigned int)(start + text.length());

	onTextChanged();
	onCursorChanged();
}

void TextEditComponent::selectAll()
{
	mMark = 0;
	mCursor = (unsigned int)mText.length();
	mTyping = false;
	onCursorChanged();
}

void TextEditComponent::copy()
{
	if (hasSelection())
		SDL_SetClipboardText(mText.substr(std::min(mCursor, mMark), std::max(mCursor, mMark) - std::min(mCursor, mMark)).c_str());
}

void TextEditComponent::cut()
{
	copy();
	replaceSelection("");
}

void TextEditComponent::paste()
{
	char* clipboard = SDL_GetClipboardText();
	std::string text = clipboard != nullptr ? clipboard : "";
	SDL_free(clipboard);

	// (a key is often copied with the end of its line)
	text = Utils::String::replace(text, "\r", "");
	if (!isMultiline())
		text = Utils::String::replace(text, "\n", "");

	if (!text.empty())
		replaceSelection(text);
}

void TextEditComponent::shortcut(int key)
{
	switch (key)
	{
	case SDLK_a: selectAll(); break;
	case SDLK_c: copy(); break;
	case SDLK_x: cut(); break;
	case SDLK_v: paste(); break;
	case SDLK_z:
		if (SDL_GetModState() & KMOD_SHIFT)
			goToStep(mRedo, mUndo);
		else
			goToStep(mUndo, mRedo);
		break;
	}
}

bool TextEditComponent::hasAnyKeyPressed()
{
	bool anyKeyPressed = false;

	int numKeys;
	const Uint8* keys = SDL_GetKeyboardState(&numKeys);
	for (int i = 0; i < numKeys && !anyKeyPressed; i++)
		anyKeyPressed |= keys[i];

	return anyKeyPressed;
}

void TextEditComponent::startEditing()
{
	if (mEditing)
		return;

	openInput();
	mEditing = true;
	updateHelpPrompts();
}

void TextEditComponent::stopEditing()
{
	if (!mEditing)
		return;

	const std::string text = getValue();
	closeInput();
	mEditing = false;
	mDeferTextInputStart = false;

	if (text != mText) // (it was written in the field of the system)
	{
		setValue(text);
		setCursor(std::string::npos);
	}

	updateHelpPrompts();
}

void TextEditComponent::openInput()
{
#ifdef __ANDROID__
	if (mSystemField)
	{
		mSystemFieldPlace = Renderer::Rect(0, 0, 0, 0);
		AndroidBridge::textFieldShow(mText, isMultiline(), ResourceManager::getInstance()->getResourcePath(mFont->getPath()), ThemeData::getMenuTheme()->Text.color);
		return;
	}
#endif

	// Defer if a key is pressed to avoid repeat behaviour if a TextEditComponent is opened with a keypress
	mDeferTextInputStart = hasAnyKeyPressed();
	if (!mDeferTextInputStart)
		SDL_StartTextInput();
}

void TextEditComponent::closeInput()
{
#ifdef __ANDROID__
	if (mSystemField)
	{
		AndroidBridge::textFieldHide();
		return;
	}
#endif

	SDL_StopTextInput();
}

bool TextEditComponent::isInputClosed() const
{
#ifdef __ANDROID__
	if (mSystemField)
		return AndroidBridge::textFieldState() == AndroidBridge::TEXT_FIELD_CLOSED;
#endif

	return !SDL_IsTextInputActive();
}

bool TextEditComponent::input(InputConfig* config, Input input)
{	
	bool const cursor_left = (config->getDeviceId() != DEVICE_KEYBOARD && config->isMappedLike("left", input)) ||
		(config->getDeviceId() == DEVICE_KEYBOARD && input.id == SDLK_LEFT);
	bool const cursor_right = (config->getDeviceId() != DEVICE_KEYBOARD && config->isMappedLike("right", input)) ||
		(config->getDeviceId() == DEVICE_KEYBOARD && input.id == SDLK_RIGHT);

	if(input.value == 0)
	{
		if(cursor_left || cursor_right)
			mCursorRepeatDir = 0;

		return false;
	}

	bool const cursor_up = (config->getDeviceId() != DEVICE_KEYBOARD && config->isMappedLike("up", input)) ||
		(config->getDeviceId() == DEVICE_KEYBOARD && input.id == SDLK_UP);
	bool const cursor_down = (config->getDeviceId() != DEVICE_KEYBOARD && config->isMappedLike("down", input)) ||
		(config->getDeviceId() == DEVICE_KEYBOARD && input.id == SDLK_DOWN);

	if (cursor_up || cursor_down)
	{
		// (from the cursor to the start or to the end)
		if (mEditing && config->getDeviceId() == DEVICE_KEYBOARD && (SDL_GetModState() & KMOD_SHIFT))
		{
			setCursor(cursor_up ? 0 : std::string::npos);
			return true;
		}

		if (mEditing)
			stopEditing();

		return false;
	}

	if((config->isMappedTo(BUTTON_OK, input) || (config->getDeviceId() == DEVICE_KEYBOARD && input.id == SDLK_RETURN)) && mFocused && !mEditing)
	{
		startEditing();
		return true;
	}

#ifdef __ANDROID__
	if (mSystemField && mEditing)
		return cursor_left || cursor_right; // (the keys of a keyboard are for the field of the system: these are of a pad)
#endif

	if(mEditing)
	{
		if(config->getDeviceId() == DEVICE_KEYBOARD && input.id == SDLK_RETURN)
		{
			if(isMultiline())
			{
				textInput("\n");
			}
			else
			{
				stopEditing();
				return false;
			}

			return true;
		}

		if((config->getDeviceId() == DEVICE_KEYBOARD && input.id == SDLK_ESCAPE)) // || (config->getDeviceId() != DEVICE_KEYBOARD && config->isMappedTo(BUTTON_BACK, input)))
		{
			stopEditing();
			return false;
		}

		if(cursor_left || cursor_right)
		{
			mBlinkTime = 0;
			mCursorRepeatDir = cursor_left ? -1 : 1;
			mCursorRepeatTimer = -(CURSOR_REPEAT_START_DELAY - CURSOR_REPEAT_SPEED);
			moveCursor(mCursorRepeatDir);
			return true;
		} 
		else if(config->getDeviceId() == DEVICE_KEYBOARD)
		{
			// (control and alt are the AltGr of some keyboards)
			if ((SDL_GetModState() & KMOD_CTRL) && !(SDL_GetModState() & KMOD_ALT))
			{
				shortcut(input.id);
				return true;
			}

			switch(input.id)
			{
				case SDLK_HOME:
					setCursor(0);
					return true;

				case SDLK_END:
					setCursor(std::string::npos);
					return true;

				case SDLK_DELETE:
					if (!hasSelection())
						mMark = (unsigned int)Utils::String::nextCursor(mText, mCursor);

					replaceSelection("", true);
					return true;
			}

			// All input on keyboard
			return true;
		}
	}

	return false;
}

void TextEditComponent::update(int deltaTime)
{
	if (mEditing && mDeferTextInputStart)
	{
		if (!hasAnyKeyPressed())
		{
			SDL_StartTextInput();
			mDeferTextInputStart = false;
		}
	}
	else if (mEditing && isInputClosed())
		stopEditing(); // (the keyboard of the system went away: its back button, or a touch out of the field)

	mBlinkTime += deltaTime;
	if (mBlinkTime >= BLINKTIME)
		mBlinkTime = 0;

	updateCursorRepeat(deltaTime);

	GuiComponent::update(deltaTime);
}

void TextEditComponent::updateCursorRepeat(int deltaTime)
{
	if(mCursorRepeatDir == 0)
		return;

	mCursorRepeatTimer += deltaTime;
	while(mCursorRepeatTimer >= CURSOR_REPEAT_SPEED)
	{
		moveCursor(mCursorRepeatDir);
		mCursorRepeatTimer -= CURSOR_REPEAT_SPEED;
	}
}

void TextEditComponent::moveCursor(int amt)
{
	const bool selecting = (SDL_GetModState() & KMOD_SHIFT) != 0;

	// (what was selected is left by the side it goes to)
	if (hasSelection() && !selecting && amt != 0)
		mCursor = amt < 0 ? std::min(mCursor, mMark) : std::max(mCursor, mMark);
	else
		mCursor = (unsigned int)Utils::String::moveCursor(mText, mCursor, amt);

	if (!selecting)
		mMark = mCursor;

	mTyping = false;
	onCursorChanged();
}

void TextEditComponent::setCursor(size_t pos)
{
	if(pos == std::string::npos)
		mCursor = (unsigned int)mText.length();
	else
		mCursor = (int)pos;

	moveCursor(0);
}

void TextEditComponent::onTextChanged()
{
	std::string wrappedText = (isMultiline() ? mFont->wrapText(mText, getTextAreaSize().x()) : mText);
	mTextCache = std::unique_ptr<TextCache>(mFont->buildTextCache(wrappedText, 0, 0, (ThemeData::getMenuTheme()->Text.color & 0xFFFFFF00) | getOpacity()));
	
	mCursor = std::min(mCursor, (unsigned int)mText.length());
	mMark = std::min(mMark, (unsigned int)mText.length());
}

Vector2f TextEditComponent::getCursorOffset(size_t pos)
{
	if (isMultiline())
		return mFont->getWrappedTextCursorOffset(mText, getTextAreaSize().x(), pos);

	return Vector2f(mFont->sizeText(mText.substr(0, pos)).x(), 0.0f);
}

void TextEditComponent::onCursorChanged()
{
	if(isMultiline())
	{
		Vector2f textSize = getCursorOffset(mCursor);

		if(mScrollOffset.y() + getTextAreaSize().y() < textSize.y() + mFont->getHeight()) //need to scroll down?
		{
			mScrollOffset[1] = textSize.y() - getTextAreaSize().y() + mFont->getHeight();
		}else if(mScrollOffset.y() > textSize.y()) //need to scroll up?
		{
			mScrollOffset[1] = textSize.y();
		}
	}else{
		Vector2f cursorPos = getCursorOffset(mCursor);

		if(mScrollOffset.x() + getTextAreaSize().x() < cursorPos.x())
		{
			mScrollOffset[0] = cursorPos.x() - getTextAreaSize().x();
		}else if(mScrollOffset.x() > cursorPos.x())
		{
			mScrollOffset[0] = cursorPos.x();
		}
	}
}

void TextEditComponent::render(const Transform4x4f& parentTrans)
{
	Transform4x4f trans = getTransform() * parentTrans;

	auto rect = Renderer::getScreenRect(trans, mSize);
	if (!Renderer::isVisibleOnScreen(rect))
		return;

	renderChildren(trans);

	// text + cursor rendering
	// offset into our "text area" (padding)
	trans.translation() += Vector3f(getTextAreaPos().x(), getTextAreaPos().y(), 0);

#ifdef __ANDROID__
	if (mSystemField && mEditing)
	{
		const Renderer::Rect place = Renderer::getScreenRect(trans, getTextAreaSize());
		if (place.x != mSystemFieldPlace.x || place.y != mSystemFieldPlace.y || place.w != mSystemFieldPlace.w || place.h != mSystemFieldPlace.h)
		{
			mSystemFieldPlace = place;
			const float width = (float)Renderer::getScreenWidth(), height = (float)Renderer::getScreenHeight();
			AndroidBridge::textFieldPlace(place.x / width, place.y / height, place.w / width, place.h / height, mFont->getSize() / height);
		}

		if (AndroidBridge::textFieldState() == AndroidBridge::TEXT_FIELD_SHOWN)
			return; // (the text is there)
	}
#endif

	Vector2i clipPos((int)trans.translation().x(), (int)trans.translation().y());
	Vector3f dimScaled = trans * Vector3f(getTextAreaSize().x(), getTextAreaSize().y(), 0); // use "text area" size for clipping
	Vector2i clipDim((int)(dimScaled.x() - trans.translation().x()), (int)(dimScaled.y() - trans.translation().y()));
	Renderer::pushClipRect(clipPos, clipDim);

	trans.translate(Vector3f(-mScrollOffset.x(), -mScrollOffset.y(), 0));
	Renderer::setMatrix(trans);

	if (hasSelection())
		renderSelection();

	if(mTextCache)
	{
		mFont->renderTextCache(mTextCache.get());
	}

	// pop the clip early to allow the cursor to be drawn outside of the "text area"
	Renderer::popClipRect();

	// draw cursor
	//if(mEditing)
	{
		const Vector2f cursorPos = getCursorOffset(mCursor);

		if (!mEditing || mBlinkTime < BLINKTIME / 2 || mCursorRepeatDir != 0)
		{
			float cursorHeight = mFont->getHeight() * 0.8f;

			auto cursorColor = (ThemeData::getMenuTheme()->Text.color & 0xFFFFFF00) | getOpacity();
			if (!mEditing)
				cursorColor = (ThemeData::getMenuTheme()->Text.color & 0xFFFFFF00) | (unsigned char) (getOpacity() * 0.25f);

			Renderer::drawRect(cursorPos.x(), cursorPos.y() + (mFont->getHeight() - cursorHeight) / 2, 2.0f, cursorHeight, cursorColor, cursorColor); // 0x000000FF
		}
	}
}

// Under the text: from one end to the other, and the whole width of the lines between them
void TextEditComponent::renderSelection()
{
	const Vector2f start = getCursorOffset(std::min(mCursor, mMark));
	const Vector2f end = getCursorOffset(std::max(mCursor, mMark));
	const unsigned int color = (ThemeData::getMenuTheme()->Text.color & 0xFFFFFF00) | (unsigned int)(getOpacity() * 0.3f);
	const float height = mFont->getHeight();

	for (float y = start.y(); y <= end.y(); y += height)
	{
		const float left = y == start.y() ? start.x() : 0.0f;
		const float right = y == end.y() ? end.x() : getTextAreaSize().x();
		Renderer::drawRect(left, y, right - left, height, color, color);
	}
}

bool TextEditComponent::isMultiline()
{
	return (getSize().y() > mFont->getHeight() * 1.25f);
}

Vector2f TextEditComponent::getTextAreaPos() const
{
	return Vector2f(TEXT_PADDING_HORIZ / 2.0f, TEXT_PADDING_VERT / 2.0f);
}

Vector2f TextEditComponent::getTextAreaSize() const
{
	return Vector2f(mSize.x() - TEXT_PADDING_HORIZ, mSize.y() - TEXT_PADDING_VERT);
}

std::vector<HelpPrompt> TextEditComponent::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;
	
	if(mEditing)
		prompts.push_back(HelpPrompt("up/down/left/right", _("MOVE CURSOR")));
	else
		prompts.push_back(HelpPrompt(BUTTON_OK, _("EDIT")));
	
	return prompts;
}
