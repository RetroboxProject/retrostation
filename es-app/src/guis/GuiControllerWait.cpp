#include "guis/GuiControllerWait.h"

#include "ApiSystem.h"
#include "InputManager.h"
#include "LocaleES.h"
#include "Log.h"
#include "Settings.h"
#include "ThemeData.h"
#include "ThreadedBluetooth.h"
#include "UiMetrics.h"
#include "Window.h"
#include "WindowFocus.h"
#include "renderers/Renderer.h"
#include "views/ViewController.h"

#include <algorithm>

static const int CHECK_TIME = 500;    // ms between two looks at what is connected
static const int SCAN_TIME = 10000;   // ms, at least, from the start of a search of bluetooth controllers to the next one
static const float FADE_TIME = 400.0f; // ms

static bool hasController()
{
	return InputManager::getInstance()->getNumJoysticks() > 0;
}

void GuiControllerWait::openIfNeeded(Window* window)
{
	if (hasController() || InputManager::hasKeyboard() || !Settings::getInstance()->getBool("AskForController"))
		return;

	LOG(LogInfo) << "No controllers and no keyboard: waiting for one";
	ViewController::loadMenuTheme(); // (nothing of the theme is loaded yet)
	window->closeSplashScreen();
	window->pushGui(new GuiControllerWait(window, true));
}

void GuiControllerWait::openIfLost(Window* window)
{
	static bool had = false;
	if (hasController())
		had = true;
	else if (had && WindowFocus::hasFocus())
	{
		had = false;
		if (Settings::getInstance()->getBool("AskForController"))
			window->pushGui(new GuiControllerWait(window, false));
	}
}

GuiControllerWait::GuiControllerWait(Window* window, bool atStart)
	: GuiComponent(window), mAtStart(atStart), mIcon(window), mText(window), mHint(window), mSinceScan(SCAN_TIME)
{
	const auto theme = ThemeData::getMenuTheme();
	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());

	const float icon = std::round(UiMetrics::unit() * 0.32f);
	const float gap = std::round(UiMetrics::unit() * 0.03f);
	const float width = mSize.x() - 2.0f * UiMetrics::pageMargin();

	mText.setFont(theme->Title.font);
	mText.setColor(theme->Title.color);
	mText.setText(_("CONNECT A CONTROLLER"));

	mHint.setFont(theme->Text.font);
	mHint.setColor(theme->Text.color);

	std::string hint;
#ifdef __ANDROID__
	hint = _("OR TOUCH THE SCREEN TO GO ON WITHOUT ONE");
#else
	if (ApiSystem::getInstance()->isScriptingSupported(ApiSystem::BLUETOOTH))
		hint = _("THE BLUETOOTH ONES ARE PAIRED BY THEMSELVES: PUT THEM IN PAIRING MODE");
	if (!mAtStart && InputManager::hasKeyboard())
		hint += (hint.empty() ? "" : "\n") + _("OR PRESS ANY KEY TO GO ON WITHOUT ONE");
#endif
	mHint.setText(hint);

	for (TextComponent* text : { &mText, &mHint })
	{
		text->setHorizontalAlignment(ALIGN_CENTER);
		text->setSize(width, 0);
		addChild(text);
	}

	const float top = std::round((mSize.y() - icon - 2.0f * gap - mText.getSize().y() - mHint.getSize().y()) / 2.0f);
	mIcon.setOrigin(0.5f, 0.0f);
	mIcon.setPosition(mSize.x() / 2.0f, top);
	mIcon.setMaxSize(icon, icon);
	mIcon.setImage(":/dock/controller.svg");
	mIcon.setColorShift(theme->Text.color);
	addChild(&mIcon);

	mText.setPosition(UiMetrics::pageMargin(), top + icon + gap);
	mHint.setPosition(UiMetrics::pageMargin(), mText.getPosition().y() + mText.getSize().y() + gap);
}

// (whatever sends a button is something to use the frontend with, even if it did not look like it)
bool GuiControllerWait::input(InputConfig* config, Input input)
{
	mClosing = mClosing || input.value != 0;
	return true;
}

bool GuiControllerWait::onMouseClick(int button, bool pressed, int x, int y)
{
	mClosing = mClosing || pressed;
	return true;
}

// The same search as the one of the menu, again and again while someone may be looking. The bluetooth of the system may take a
// while to be there
void GuiControllerWait::pairControllers()
{
	if (mSinceScan < SCAN_TIME || ThreadedBluetooth::isRunning() || mWindow->isScreenSaverRendering())
		return;

	mSinceScan = 0;
	if (ApiSystem::getInstance()->isScriptingSupported(ApiSystem::BLUETOOTH))
		ThreadedBluetooth::start(mWindow);
}

void GuiControllerWait::update(int deltaTime)
{
	GuiComponent::update(deltaTime);

	if (mClosing)
	{
		if (mBlack < 1.0f)
		{
			mBlack = std::min(1.0f, mBlack + deltaTime / FADE_TIME);
			return;
		}

		// (once the last of the black was seen)
		if (!mAtStart)
			mWindow->fadeFromBlack();
		delete this;
		return;
	}

	mSinceScan += deltaTime;
	mSinceCheck += deltaTime;
	if (mSinceCheck < CHECK_TIME)
		return;

	mSinceCheck = 0;
	mClosing = hasController() || (mAtStart && InputManager::hasKeyboard());
	if (!mClosing)
		pairControllers();
}

void GuiControllerWait::render(const Transform4x4f& parentTrans)
{
	const Transform4x4f trans = parentTrans * getTransform();

	Renderer::setMatrix(trans);
	Renderer::drawRect(0.0f, 0.0f, mSize.x(), mSize.y(), ThemeData::getMenuTheme()->getPageColor());

	renderChildren(trans);

	if (mBlack > 0.0f)
	{
		Renderer::setMatrix(trans);
		Renderer::drawRect(0.0f, 0.0f, mSize.x(), mSize.y(), (unsigned int)(mBlack * 255.0f));
	}
}
