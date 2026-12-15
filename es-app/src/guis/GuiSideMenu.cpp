#include "guis/GuiSideMenu.h"

#include "LocaleES.h"
#include "ThemeData.h"
#include "Window.h"
#include "renderers/Renderer.h"

GuiSideMenu::GuiSideMenu(Window* window, const std::string& title)
	: GuiComponent(window), mMenu(window, title)
{
	addChild(&mMenu);
}

void GuiSideMenu::addEntry(const std::string& label, const std::function<void()>& action)
{
	mMenu.addEntry(label, false, [this, action]
	{
		// the entry (and so `action`) dies with the menu: what runs afterwards is a copy
		const std::function<void()> run = action;
		close();

		if (run != nullptr)
			run();
	});
}

void GuiSideMenu::layout()
{
	if (Renderer::ScreenSettings::fullScreenMenus())
	{
		mMenu.addButton(_("BACK"), _("go back"), [this] { close(); });

		mMenu.setMaxHeight(Renderer::getScreenHeight() * 0.85f);
		setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());
		mMenu.animateTo(Vector2f((Renderer::getScreenWidth() - mMenu.getSize().x()) / 2, (Renderer::getScreenHeight() - mMenu.getSize().y()) / 2));
		return;
	}

	float w = Math::min(Renderer::getScreenWidth() * 0.5, ThemeData::getMenuTheme()->Text.font->sizeText("S").x() * 33.0f);
	w = Math::max(w, Renderer::getScreenWidth() / 3.0f);

	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());
	mMenu.setSize(w, Renderer::getScreenHeight() + 2);
	mMenu.animateTo(Vector2f(Renderer::getScreenWidth(), -1), Vector2f(Renderer::getScreenWidth() - w - 1, -1), AnimateFlags::OPACITY | AnimateFlags::POSITION);
}

void GuiSideMenu::open()
{
	layout();
	mWindow->pushGui(this);
}

void GuiSideMenu::close()
{
	delete this;
}

bool GuiSideMenu::input(InputConfig* config, Input input)
{
	if (input.value != 0 && (config->isMappedTo(BUTTON_BACK, input) || config->isMappedTo("select", input)))
	{
		close();
		return true;
	}

	return mMenu.input(config, input);
}

std::vector<HelpPrompt> GuiSideMenu::getHelpPrompts()
{
	auto prompts = mMenu.getHelpPrompts();
	prompts.push_back(HelpPrompt(BUTTON_BACK, _("CLOSE"), [this] { close(); }));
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
