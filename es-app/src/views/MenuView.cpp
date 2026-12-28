#include "views/MenuView.h"

#include "Window.h"
#include "guis/GuiMenu.h"
#include "renderers/Renderer.h"
#include "views/ViewController.h"

MenuView::MenuView(Window* window) : GuiComponent(window), mRebuild(false)
{
	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());
}

MenuView::~MenuView()
{
	mMenu.reset();
}

// Rebuilding while a page opened by the menu is still on top defers replacing mMenu instead of leaking old trees
void MenuView::releaseMenu()
{
	const GuiComponent* top = mWindow->peekGui();
	if (top != nullptr && !(ViewController::hasInstance() && top == ViewController::get()))
	{
		mRebuild = true;
		return;
	}

	mMenu.reset();
}

bool MenuView::build()
{
	mRebuild = false;
	const GuiComponent* top = mWindow->peekGui();
	if (top != nullptr && !(ViewController::hasInstance() && top == ViewController::get()) && mMenu != nullptr)
	{
		mRebuild = true;
		return false;
	}

	mMenu.reset(new GuiMenu(mWindow, false, true));
	return true;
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
	if ((mRebuild || mMenu == nullptr) && build())
		ViewController::get()->updateHelpPrompts();

	if (mMenu != nullptr)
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
