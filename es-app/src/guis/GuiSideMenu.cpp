#include "guis/GuiSideMenu.h"

#include "LocaleES.h"
#include "ThemeData.h"
#include "Window.h"
#include "renderers/Renderer.h"

int GuiSideMenu::sOpen = 0;

GuiSideMenu::GuiSideMenu(Window* window, const std::string& title)
	: GuiComponent(window), mMenu(window, title)
{
	sOpen++;
	mMenu.setFooter(false);
	addChild(&mMenu);
}

GuiSideMenu::~GuiSideMenu()
{
	sOpen--;
}

void GuiSideMenu::addEntry(const std::string& label, const std::function<void()>& action, const std::string& iconName)
{
	mMenu.addEntry(label, false, [this, action]
	{
		// the entry (and so `action`) dies with the menu: what runs afterwards is a copy
		const std::function<void()> run = action;
		close();

		if (run != nullptr)
			run();
	}, iconName);
}

void GuiSideMenu::layout()
{
	const float screenWidth = (float)Renderer::getScreenWidth();
	const float screenHeight = (float)Renderer::getScreenHeight();
	float width = Math::min(screenWidth * 0.5f, ThemeData::getMenuTheme()->Text.font->sizeText("S").x() * 33.0f);
	width = Math::max(width, screenWidth / 3.0f);

	setSize(screenWidth, screenHeight);
	// (under the bar of Android, when that is what is at the top)
	const float top = (float)Renderer::getTopInset() - 1;
	mMenu.setSize(width, screenHeight + 1 - top);
	mMenu.animateTo(Vector2f(screenWidth, top), Vector2f(screenWidth - width - 1, top), AnimateFlags::OPACITY | AnimateFlags::POSITION);
}

void GuiSideMenu::open()
{
	layout();
	mWindow->pushGui(this);
}

void GuiSideMenu::close()
{
	if (mClosing)
		return;
	mClosing = true;
	delete this;
}

float GuiSideMenu::getRightPanelWidth() const
{
	return Renderer::getScreenWidth() - mMenu.getPosition().x();
}

bool GuiSideMenu::input(InputConfig* config, Input input)
{
	if (input.value != 0 && (config->isMappedTo(BUTTON_BACK, input) || config->isMappedTo(BUTTON_OPTIONS, input)))
	{
		close();
		return true;
	}

	return mMenu.input(config, input);
}

std::vector<HelpPrompt> GuiSideMenu::getHelpPrompts()
{
	auto prompts = mMenu.getHelpPrompts();
	prompts.push_back(HelpPrompt(BUTTON_BACK, _("CLOSE")));
	return prompts;
}

bool GuiSideMenu::hitTest(int x, int y, Transform4x4f& parentTransform, std::vector<GuiComponent*>* pResult)
{
	if (pResult)
		pResult->push_back(this);

	GuiComponent::hitTest(x, y, parentTransform, pResult);
	return true;
}

// a tap outside the menu closes it
bool GuiSideMenu::onMouseClick(int button, bool pressed, int x, int y)
{
	if (pressed && button == 1 && !mMenu.isMouseOver())
	{
		close();
		return true;
	}

	return button == 1;
}
