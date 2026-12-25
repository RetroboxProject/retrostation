#include "guis/GuiDetectDevice.h"

#include "InputManager.h"
#include "LocaleES.h"
#include "PowerSaver.h"
#include "ThemeData.h"
#include "UiMetrics.h"
#include "Window.h"
#include "guis/GuiInputConfig.h"
#include "utils/StringUtil.h"
#include "views/MainTabs.h"

static const int HOLD_TIME = 1000; // ms

static std::string detected()
{
	const int count = InputManager::getInstance()->getNumJoysticks();
	return count == 0 ? _("NO GAMEPADS DETECTED") : Utils::String::format(ngettext("%i GAMEPAD DETECTED", "%i GAMEPADS DETECTED", count), count);
}

GuiDetectDevice::GuiDetectDevice(Window* window, const std::function<void()>& doneCallback)
	: GuiComponent(window), mHeader(window, _("CONTROLLER MAPPING"), [this] { delete this; }),
	mMessage(window, ":/icons/retrobox-controller.svg", _("HOLD A BUTTON ON YOUR DEVICE TO CONFIGURE IT.")), mDoneCallback(doneCallback)
{
	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());

	mHint = detected();
#ifndef __ANDROID__
	mHint += "\n" + _("PRESS ESC OR A HOTKEY TO CANCEL.");
#endif
	mMessage.setHint(mHint);

	addChild(&mHeader);
	addChild(&mMessage);
}

void GuiDetectDevice::hold(InputConfig* config)
{
	if (config != nullptr)
		PowerSaver::pause();
	else
		PowerSaver::resume();

	mHoldingConfig = config;
	mHoldingDevice = config != nullptr ? config->getDeviceId() : 0;
	mHeldTime = 0;
	mMessage.setHint(config != nullptr ? Utils::String::toUpper(config->getDeviceName()) : mHint);
}

bool GuiDetectDevice::input(InputConfig* config, Input input)
{
	const bool down = input.value != 0;
	const bool back = config->isMappedTo(BUTTON_BACK, input);

	// (what is not a device: a click on the help, a right click, the back of Android)
	if (input.device == DEVICE_MOUSE ? down && back :
		input.device == DEVICE_KEYBOARD ? down && input.id == SDLK_ESCAPE : down && config->isMappedTo("hotkey", input))
	{
		if (mHoldingConfig != nullptr)
			hold(nullptr);
		delete this;
		return true;
	}

	if (input.type != TYPE_BUTTON && input.type != TYPE_KEY && input.type != TYPE_CEC_BUTTON)
		return true;

	if (down && mHoldingConfig == nullptr)
		hold(config);
	else if (!down && mHoldingConfig == config)
	{
		hold(nullptr);
		if (back)
			delete this;
	}

	return true;
}

void GuiDetectDevice::update(int deltaTime)
{
	GuiComponent::update(deltaTime);

	if (mHoldingConfig == nullptr)
		return;

	if (InputManager::getInstance()->getInputConfigByDevice(mHoldingDevice) != mHoldingConfig)
	{
		hold(nullptr);
		return;
	}

	mHeldTime += deltaTime;
	if (mHeldTime < HOLD_TIME)
		return;

	mWindow->pushGui(new GuiInputConfig(mWindow, mHoldingConfig, mDoneCallback));
	hold(nullptr);
	delete this;
}

void GuiDetectDevice::render(const Transform4x4f& parentTrans)
{
	GuiComponent::render(parentTrans);

	if (mHoldingConfig == nullptr)
		return;

	// how long it was held
	const auto theme = ThemeData::getMenuTheme();
	const float w = std::round(UiMetrics::unit() * 0.4f), h = std::round(UiMetrics::unit() * 0.012f);
	const float x = std::round((mSize.x() - w) / 2.0f), y = std::round(mMessage.bottom() + 2.0f * h);

	Renderer::setMatrix(parentTrans * getTransform());
	drawPanel(x, y, w, h, faintText(0x40), h / 2.0f);
	drawPanel(x, y, std::max(h, w * std::min(1.0f, mHeldTime / (float)HOLD_TIME)), h, theme->Text.selectorColor, h / 2.0f);
}

std::vector<HelpPrompt> GuiDetectDevice::getHelpPrompts()
{
	return { HelpPrompt(BUTTON_BACK, _("BACK")) };
}
