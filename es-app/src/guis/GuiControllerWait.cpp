#include "guis/GuiControllerWait.h"

#include "ApiSystem.h"
#include "InputManager.h"
#include "LocaleES.h"
#include "Log.h"
#include "Settings.h"
#include "ThemeData.h"
#include "ThreadedBluetooth.h"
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

static bool hasBluetooth()
{
	return ApiSystem::getInstance()->isScriptingSupported(ApiSystem::BLUETOOTH);
}

void GuiControllerWait::openIfNeeded(Window* window)
{
	if (hasController() || !Settings::getInstance()->getBool("AskForController"))
		return;

	LOG(LogInfo) << "No controllers: waiting for one, or for what is used instead";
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
	: GuiComponent(window), mAtStart(atStart), mMessage(window, ":/controller_setup.svg", _("Connect a controller")), mBluetooth(hasBluetooth()), mSinceScan(SCAN_TIME)
{
	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());
	addChild(&mMessage);
	updateHint();
}

// What there is to go on with instead of a controller: it may be connected while this is on the screen
void GuiControllerWait::updateHint()
{
	const int offered = (InputManager::hasKeyboard() ? 1 : 0) | (SDL_GetNumTouchDevices() > 0 ? 2 : 0) | (mBluetooth ? 4 : 0);
	if (offered == mOffered)
		return;

	mOffered = offered;

	std::string hint;
	if (offered & 4)
		hint = _("The Bluetooth ones are paired by themselves: put them in pairing mode");
	if (offered & 3)
		hint += (hint.empty() ? "" : "\n") + (offered & 2 ? _("Or touch the screen to go on without one") : _("Or press any key to go on without one"));
	mMessage.setHint(hint);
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
// while to be there, and its adapter may come and go
void GuiControllerWait::pairControllers()
{
	if (mSinceScan < SCAN_TIME || ThreadedBluetooth::isRunning() || mWindow->isScreenSaverRendering())
		return;

	mSinceScan = 0;
	mBluetooth = hasBluetooth();
	if (mBluetooth)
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
	mClosing = hasController();
	if (!mClosing)
	{
		pairControllers();
		updateHint();
	}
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
