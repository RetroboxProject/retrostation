#include "guis/GuiTextEditPopup.h"

#include "components/ButtonComponent.h"
#include "components/MenuComponent.h"
#include "LocaleES.h"
#include "components/TextEditComponent.h"
#include "UiMetrics.h"

#include <SDL_hints.h>
#include <SDL_keyboard.h>

// Whether it is written with a keyboard that comes over the screen
#ifdef __ANDROID__
static const bool SOFT_KEYBOARD = true;
#else
static const bool SOFT_KEYBOARD = false;
#endif

GuiTextEditPopup::GuiTextEditPopup(Window* window, const std::string& title, const std::string& initValue, 
	const std::function<void(const std::string&)>& okCallback, bool multiLine, const char* acceptBtnText)
	: GuiTextEditPopupBase(window, title, initValue, multiLine, 3)
{
	SDL_SetHint(SDL_HINT_ENABLE_SCREEN_KEYBOARD, "1");

	std::vector< std::shared_ptr<ButtonComponent> > buttons;
	buttons.push_back(std::make_shared<ButtonComponent>(mWindow, acceptBtnText, acceptBtnText, [this, okCallback] { okCallback(mText->getValue()); delete this; }));
	buttons.push_back(std::make_shared<ButtonComponent>(mWindow, _("RESET"), _("RESET"), [this, okCallback] { okCallback(""); delete this; }));
	buttons.push_back(std::make_shared<ButtonComponent>(mWindow, _("CANCEL"), _("DISCARD CHANGES"), [this] { delete this; })); 

	mButtonGrid = makeButtonGrid(mWindow, buttons);

	mGrid.setEntry(mTitle, Vector2i(0, 0), false, true);
	mGrid.setEntry(mText, Vector2i(0, 1), true, false, Vector2i(1, 1), GridFlags::BORDER_TOP | GridFlags::BORDER_BOTTOM);
	mGrid.setEntry(mButtonGrid, Vector2i(0, 2), true, false);

	float textHeight = mText->getFont()->getHeight();
	if(multiLine)
		textHeight *= 6;
	mText->setSize(0, textHeight);

	setSize(Renderer::getScreenWidth() * 0.5f, mTitle->getFont()->getHeight() + textHeight + mButtonGrid->getSize().y() + 40);
	setPosition((Renderer::getScreenWidth() - mSize.x()) / 2, (Renderer::getScreenHeight() - mSize.y()) / 2);
}

void GuiTextEditPopup::onSizeChanged()
{
	GuiComponent::onSizeChanged();

	mBackground.fitTo(mSize, Vector3f::Zero(), Vector2f(-32, -32));

	mText->setSize(mSize.x() - 40, mText->getSize().y());

	// update grid
	mGrid.setRowHeightPerc(0, mTitle->getFont()->getHeight() / mSize.y());
	mGrid.setRowHeightPerc(2, mButtonGrid->getSize().y() / mSize.y());
	mGrid.setSize(mSize);
}

// It goes up to the top while the soft keyboard is open, not to be under it, and comes back when it is closed
void GuiTextEditPopup::update(int deltaTime)
{
	GuiComponent::update(deltaTime);

	if (!SOFT_KEYBOARD)
		return;

	const float center = (Renderer::getScreenHeight() - mSize.y()) / 2.0f;
	const float target = SDL_IsTextInputActive() ? std::min(center, UiMetrics::titleTop()) : center;
	const float distance = target - mPosition.y();
	if (distance != 0.0f)
		setPosition(mPosition.x(), std::fabs(distance) < 0.5f ? target : mPosition.y() + distance * (1.0f - std::exp(-(float)deltaTime / 60.0f)));
}

// With the soft keyboard, the touches out of the window are for it too
bool GuiTextEditPopup::hitTest(int x, int y, Transform4x4f& parentTransform, std::vector<GuiComponent*>* pResult)
{
	if (SOFT_KEYBOARD && pResult != nullptr)
		pResult->push_back(this);

	return GuiComponent::hitTest(x, y, parentTransform, pResult) || SOFT_KEYBOARD;
}

// A touch out of the window closes the soft keyboard, and the window when there is none. One in the field opens it
bool GuiTextEditPopup::onMouseClick(int button, bool pressed, int, int)
{
	if (!SOFT_KEYBOARD || button != 1)
		return false;

	if (pressed && mText->isMouseOver())
	{
		mGrid.setCursorTo(mText);
		mText->startEditing();
	}
	else if (pressed && !mIsMouseOver)
	{
		if (SDL_IsTextInputActive())
			SDL_StopTextInput();
		else
			delete this;
	}

	return true;
}

bool GuiTextEditPopup::input(InputConfig* config, Input input)
{
	if(GuiComponent::input(config, input))
		return true;

	// pressing back when not text editing closes us
	if(config->isMappedTo(BUTTON_BACK, input) && input.value)
	{
		delete this;
		return true;
	}

	return false;
}

std::vector<HelpPrompt> GuiTextEditPopup::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts = mGrid.getHelpPrompts();
	prompts.push_back(HelpPrompt(BUTTON_BACK, _("BACK")));
	return prompts;
}
