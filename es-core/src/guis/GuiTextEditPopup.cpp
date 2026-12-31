#include "guis/GuiTextEditPopup.h"

#include "components/ButtonComponent.h"
#include "guis/GuiTextEditPopupKeyboard.h"
#include "Settings.h"
#include "Window.h"
#include "components/MenuComponent.h"
#include "LocaleES.h"
#include "components/TextEditComponent.h"
#include "UiMetrics.h"

// Whether it is written with a keyboard that comes over the screen
#ifdef __ANDROID__
static const bool SOFT_KEYBOARD = true;
#else
static const bool SOFT_KEYBOARD = false;
#endif

void GuiTextEditPopup::open(Window* window, const std::string& title, const std::string& initValue,
	const std::function<void(const std::string&)>& okCallback, bool multiLine, const char* acceptBtnText)
{
	if (Settings::getInstance()->getBool("UseOSK"))
		window->pushGui(new GuiTextEditPopupKeyboard(window, title, initValue, okCallback, multiLine, acceptBtnText));
	else
		window->pushGui(new GuiTextEditPopup(window, title, initValue, okCallback, multiLine, acceptBtnText));
}

GuiTextEditPopup::GuiTextEditPopup(Window* window, const std::string& title, const std::string& initValue, 
	const std::function<void(const std::string&)>& okCallback, bool multiLine, const char* acceptBtnText)
	: GuiTextEditPopupBase(window, title, initValue, multiLine, 3, false)
{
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

	// half of the screen, or as wide as its buttons need
	const float screen = (float)Renderer::getScreenWidth();
	const float width = std::min(screen, std::max(screen * 0.5f, mButtonGrid->getSize().x() + 40));
	setSize(width, titleHeight() + textHeight + mButtonGrid->getSize().y() + 40);
	setPosition((Renderer::getScreenWidth() - mSize.x()) / 2, (Renderer::getScreenHeight() - mSize.y()) / 2);
}

float GuiTextEditPopup::titleHeight() const
{
	return std::round(mTitle->getFont()->getHeight() * 1.5f); // (the title does not touch the edge)
}

void GuiTextEditPopup::onSizeChanged()
{
	GuiComponent::onSizeChanged();

	mBackground.fitTo(mSize, Vector3f::Zero(), Vector2f(-32, -32));

	mText->setSize(mSize.x() - 40, mText->getSize().y());

	// update grid
	mGrid.setRowHeightPerc(0, titleHeight() / mSize.y());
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
	const float target = mText->isEditing() ? std::min(center, UiMetrics::titleTop()) : center;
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

// A touch out of the field closes the soft keyboard; one out of the window, the window when there is none
bool GuiTextEditPopup::onMouseClick(int button, bool pressed, int x, int y)
{
	if (!SOFT_KEYBOARD || button != 1 || !pressed || mText->isMouseOver())
		return GuiTextEditPopupBase::onMouseClick(button, pressed, x, y);

	if (mText->isEditing())
		mText->stopEditing();
	else if (!mIsMouseOver)
		delete this;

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
