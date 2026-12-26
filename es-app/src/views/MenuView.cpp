#include "views/MenuView.h"

#include "Window.h"
#include "guis/GuiMenu.h"
#include "renderers/Renderer.h"
#include "views/ViewController.h"

#include <vector>

MenuView::MenuView(Window* window) : GuiComponent(window), mRebuild(false)
{
	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());
}

MenuView::~MenuView()
{
	releaseMenu();
}

// The pages that the menu opened call it: with one of them still open, as the one that asked for another theme, it is kept until
// a menu is made with none
void MenuView::releaseMenu()
{
	static auto& kept = *new std::vector<std::unique_ptr<GuiMenu>>(); // (never destroyed: the end of the program has nothing to draw with)

	const GuiComponent* top = mWindow->peekGui();
	if (top != nullptr && !(ViewController::hasInstance() && top == ViewController::get()))
	{
		if (mMenu != nullptr)
			kept.push_back(std::move(mMenu));
		return;
	}

	kept.clear();
	mMenu.reset();
}

void MenuView::build()
{
	mRebuild = false;
	releaseMenu();
	mMenu.reset(new GuiMenu(mWindow, false, true));
}

void MenuView::onShow()
{
	GuiComponent::onShow();
	build();
}

// What was changed in the settings that are open is kept when the menu goes away
void MenuView::onHide()
{
	if (mMenu != nullptr)
		mMenu->suspend();

	GuiComponent::onHide();
}

void MenuView::update(int deltaTime)
{
	if (mRebuild || mMenu == nullptr)
	{
		build();
		ViewController::get()->updateHelpPrompts();
	}

	mMenu->update(deltaTime);
}

void MenuView::render(const Transform4x4f& parentTrans)
{
	if (mMenu != nullptr)
		mMenu->render(parentTrans * getTransform());
}

std::vector<HelpPrompt> MenuView::getHelpPrompts()
{
	return mMenu ? mMenu->getHelpPrompts() : std::vector<HelpPrompt>();
}

bool MenuView::input(InputConfig* config, Input input)
{
	if (mMenu == nullptr)
		return false;

	return mMenu->input(config, input);
}

bool MenuView::hitTest(int x, int y, Transform4x4f& parentTransform, std::vector<GuiComponent*>* pResult)
{
	if (mMenu == nullptr)
		return false;

	Transform4x4f transform = getTransform() * parentTransform;
	return mMenu->hitTest(x, y, transform, pResult);
}
