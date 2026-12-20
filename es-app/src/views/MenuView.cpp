#include "views/MenuView.h"

#include "guis/GuiMenu.h"
#include "renderers/Renderer.h"

MenuView::MenuView(Window* window) : GuiComponent(window), mRebuild(false)
{
	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());
}

MenuView::~MenuView()
{
}

void MenuView::build()
{
	mRebuild = false;
	mMenu.reset();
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
		build();

	mMenu->update(deltaTime);
}

void MenuView::render(const Transform4x4f& parentTrans)
{
	if (mMenu != nullptr)
		mMenu->render(parentTrans * getTransform());
}

bool MenuView::input(InputConfig* config, Input input)
{
	if (mMenu == nullptr)
		return false;

	return mMenu->input(config, input);
}
