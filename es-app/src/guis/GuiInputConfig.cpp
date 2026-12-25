#include "guis/GuiInputConfig.h"

#include "InputManager.h"
#include "LocaleES.h"
#include "Log.h"
#include "ThemeData.h"
#include "UiMetrics.h"
#include "Window.h"
#include "components/ButtonGlyph.h"
#include "guis/GuiMsgBox.h"

#define fake_gettext_north pgettext("joystick", "NORTH")
#define fake_gettext_south pgettext("joystick", "SOUTH")
#define fake_gettext_east  pgettext("joystick", "EAST")
#define fake_gettext_west  pgettext("joystick", "WEST")

#define fake_gettext_start  pgettext("joystick", "START")
#define fake_gettext_select pgettext("joystick", "SELECT")

#define fake_gettext_up    pgettext("joystick", "D-PAD UP")
#define fake_gettext_down  pgettext("joystick", "D-PAD DOWN")
#define fake_gettext_left  pgettext("joystick", "D-PAD LEFT")
#define fake_gettext_right pgettext("joystick", "D-PAD RIGHT")

#define fake_gettext_left_a_up     pgettext("joystick", "LEFT ANALOG UP")
#define fake_gettext_left_a_down   pgettext("joystick", "LEFT ANALOG DOWN")
#define fake_gettext_left_a_left   pgettext("joystick", "LEFT ANALOG LEFT")
#define fake_gettext_left_a_right  pgettext("joystick", "LEFT ANALOG RIGHT")
#define fake_gettext_right_a_up    pgettext("joystick", "RIGHT ANALOG UP")
#define fake_gettext_right_a_down  pgettext("joystick", "RIGHT ANALOG DOWN")
#define fake_gettext_right_a_left  pgettext("joystick", "RIGHT ANALOG LEFT")
#define fake_gettext_right_a_right pgettext("joystick", "RIGHT ANALOG RIGHT")

#define fake_gettext_pageup   pgettext("joystick", "LEFT SHOULDER")
#define fake_gettext_pagedown pgettext("joystick", "RIGHT SHOULDER")
#define fake_gettext_l2       pgettext("joystick", "LEFT TRIGGER")
#define fake_gettext_r2       pgettext("joystick", "RIGHT TRIGGER")
#define fake_gettext_l3       pgettext("joystick", "LEFT STICK PRESS")
#define fake_gettext_r3       pgettext("joystick", "RIGHT STICK PRESS")

#define fake_gettext_hotkey        pgettext("joystick", "HOTKEY")

//MasterVolUp and MasterVolDown are also hooked up, but do not appear on this screen.
//If you want, you can manually add them to es_input.cfg.

#define HOLD_TO_SKIP_MS 1000

void GuiInputConfig::initInputConfigStructure(InputConfig* target)
{
	// (where each button is, and not the glyphs that are chosen: it is what the person has to go by here. The hotkey is
	// the one of the house or of the logo, wherever it is)
	GUI_INPUT_CONFIG_LIST =
	{
		{ "b",               false, "SOUTH",			  ":/help/buttons_south.svg" },
		{ "a",               false, "EAST",			      ":/help/buttons_east.svg" },
		{ "x",               true,  "NORTH",              ":/help/buttons_north.svg" },
		{ "y",               true,  "WEST",               ":/help/buttons_west.svg" },

		{ "start",           true,  "START",              ":/help/button_start.svg" },
		{ "select",          true,  "SELECT",             ":/help/button_select.svg" },

		{ "up",              false, "D-PAD UP",           ":/help/dpad_up.svg" },
		{ "down",            false, "D-PAD DOWN",         ":/help/dpad_down.svg" },
		{ "left",            false, "D-PAD LEFT",         ":/help/dpad_left.svg" },
		{ "right",           false, "D-PAD RIGHT",        ":/help/dpad_right.svg" },

		{ "pageup",          true,  "LEFT SHOULDER",      ":/help/button_l.svg" },
		{ "pagedown",        true,  "RIGHT SHOULDER",     ":/help/button_r.svg" },

		{ "joystick1up",     true,  "LEFT ANALOG UP",     ":/help/analog_up.svg" },
		{ "joystick1left",   true,  "LEFT ANALOG LEFT",   ":/help/analog_left.svg" },
		{ "joystick2up",     true,  "RIGHT ANALOG UP",    ":/help/analog_up.svg" },
		{ "joystick2left",   true,  "RIGHT ANALOG LEFT",  ":/help/analog_left.svg" },

		{ "l2",              true,  "LEFT TRIGGER",       ":/help/button_lt.svg" },
		{ "r2",              true,  "RIGHT TRIGGER",      ":/help/button_rt.svg" },
		{ "l3",              true,  "LEFT STICK PRESS",   ":/help/analog_thumb.svg" },
		{ "r3",              true,  "RIGHT STICK PRESS",  ":/help/analog_thumb.svg" },

		{ "hotkey",          false, "HOTKEY",             "button_hotkey" }
	};

#ifdef INVERTEDINPUTCONFIG
	GUI_INPUT_CONFIG_LIST[0].name = "a";
	GUI_INPUT_CONFIG_LIST[1].name = "b";
#endif

	if (target->getDeviceId() >= 0)
	{
		GUI_INPUT_CONFIG_LIST[1].skippable = (target->getDeviceNbButtons() <= 1) || (target->getDeviceNbButtons() == 5 && target->getDeviceNbAxes() == 0 && target->getDeviceNbHats() == 0);

		GUI_INPUT_CONFIG_LIST[6].skippable =
		GUI_INPUT_CONFIG_LIST[7].skippable =
		GUI_INPUT_CONFIG_LIST[8].skippable =
		GUI_INPUT_CONFIG_LIST[9].skippable = target->getDeviceNbHats() == 0;
	}
}

static std::string deviceName(InputConfig* target)
{
	if (target->getDeviceId() == DEVICE_KEYBOARD)
		return _("KEYBOARD");
	if (target->getDeviceId() == DEVICE_CEC)
		return _("CEC");

	return target->getDeviceName();
}

GuiInputConfig::GuiInputConfig(Window* window, InputConfig* target, const std::function<void()>& okCallback)
	: GuiSettings(window, Utils::String::format(_("CONFIGURE %s").c_str(), deviceName(target).c_str()), "-----"), mTargetConfig(target), mTargetDevice(target->getDeviceId())
{
	LOG(LogInfo) << "Configuring device " << target->getDeviceId() << " (" << target->getDeviceName() << ").";

	initInputConfigStructure(target);
	target->clear();

	auto theme = ThemeData::getMenuTheme();
	const float iconHeight = std::round(theme->Text.font->getLetterHeight() * 1.8f);

	if (target->getDeviceId() >= 0)
		addGroup(Utils::String::format(_("GAMEPAD %i").c_str(), target->getDeviceId() + 1));
	for (int i = 0; i < (int)GUI_INPUT_CONFIG_LIST.size(); i++)
	{
		ComponentListRow row;

		auto icon = std::make_shared<ButtonGlyph>(mWindow, GUI_INPUT_CONFIG_LIST[i].icon, iconHeight, theme->Text.color);
		row.addElement(icon, false);

		// between the icon and the text (the icons are not all as wide)
		auto spacer = std::make_shared<GuiComponent>(mWindow);
		spacer->setSize(ButtonGlyph::WIDEST * iconHeight - icon->getSize().x() + UiMetrics::rowPadding(), 0);
		row.addElement(spacer, false);

		row.addElement(std::make_shared<TextComponent>(mWindow, pgettext("joystick", GUI_INPUT_CONFIG_LIST[i].dispName.c_str()), theme->Text.font, theme->Text.color), true);

		mMappings.push_back(std::make_shared<TextComponent>(mWindow, "", theme->Text.font, theme->Text.color, ALIGN_RIGHT));
		row.addElement(mMappings.back(), true);
		setNotDefined(i);

		row.makeAcceptInputHandler([this, i] { setPress(i); }, true); // (when it is let go: it is not the button that is wanted)
		addRow(row);
	}

	mMenu.addButton(_("OK"), _("OK"), [this, okCallback] { accept(okCallback); });
	addBackButton();

	setPress(0);
}

void GuiInputConfig::accept(const std::function<void()>& okCallback)
{
	auto keep = [this, okCallback]
	{
		InputManager::getInstance()->writeDeviceConfig(mTargetConfig);
		if (okCallback)
			okCallback();
		delete this;
	};

	Input hotkey;
	if (mTargetConfig->getInputByName("hotkey", &hotkey))
	{
		keep();
		return;
	}

	mWindow->pushGui(new GuiMsgBox(mWindow,
		_("No Hotkey button has been assigned. This is required for exiting games with a controller. Do you want to use the Select button as your Hotkey?"),
		_("SET SELECT AS HOTKEY"), [this, keep]
		{
			Input select;
			mTargetConfig->getInputByName("select", &select);
			mTargetConfig->mapInput("hotkey", select);
			keep();
		},
		_("DO NOT ASSIGN HOTKEY"), [this, keep]
		{
			// a disabled one is a key with id 0, so that the input configuration script can be backwards compatible
			mTargetConfig->mapInput("hotkey", Input(DEVICE_KEYBOARD, TYPE_KEY, 0, 1, true));
			keep();
		}));
}

void GuiInputConfig::goBack()
{
	mRow = -1;
	InputManager::getInstance()->restoreDeviceConfig(mTargetConfig);
	GuiSettings::goBack();
}

bool GuiInputConfig::input(InputConfig* config, Input input)
{
	if (mRow < 0 || isClosing() || config != mTargetConfig)
		return GuiSettings::input(config, input);

	takeInput(input);
	return true;
}

void GuiInputConfig::takeInput(Input input)
{
	if (mHoldingInput)
		mAllInputs.push_back(input);

	if (input.value != 0)
	{
		// (while something is held, the rest is not for this)
		if (mHoldingInput)
			return;

		mHoldingInput = true;
		mHeldInput = input;
		mHeldTime = 0;
		mAllInputs.clear();
		mAllInputs.push_back(input);
		return;
	}

	// it is taken when it is let go
	if (!mHoldingInput || mHeldInput.device != input.device || mHeldInput.id != input.id || mHeldInput.type != input.type)
		return;

	mHoldingInput = false;

	// (the triggers that are a button and an axis: the axis)
	if (mHeldInput.type == InputType::TYPE_BUTTON)
	{
		auto altAxis = mAllInputs.where([&](auto x) { return x.device == mHeldInput.device && x.type == InputType::TYPE_AXIS; });
		if (altAxis.size() >= 2 && altAxis.groupBy([](auto x) { return x.id; }).size() == 1)
			mHeldInput = altAxis[0];
	}

	if (assign(mHeldInput, mRow))
		rowDone();
}

void GuiInputConfig::update(int deltaTime)
{
	// (it is not connected any more)
	if (InputManager::getInstance()->getInputConfigByDevice(mTargetDevice) != mTargetConfig)
	{
		delete this;
		return;
	}

	if (mRow >= 0 && mHoldingInput && GUI_INPUT_CONFIG_LIST[mRow].skippable)
	{
		mHeldTime += deltaTime;
		if (mHeldTime >= HOLD_TO_SKIP_MS)
		{
			setNotDefined(mRow);
			mTargetConfig->unmapInput(GUI_INPUT_CONFIG_LIST[mRow].name);
			mHoldingInput = false;
			rowDone();
		}
	}

	GuiSettings::update(deltaTime);
}

// On to the next button, or out of it if only this one was wanted
void GuiInputConfig::rowDone()
{
	if (mAll && mRow + 1 < (int)mMappings.size())
	{
		setPress(mRow + 1);
		return;
	}

	if (mAll)
		mMenu.setCursorToButtons();

	mAll = false;
	mRow = -1;
	updateHelpPrompts();
}

void GuiInputConfig::setText(int row, const std::string& text, bool faint)
{
	auto theme = ThemeData::getMenuTheme();
	mMappings[row]->setText(text);
	mMappings[row]->setColor(faint ? theme->TextSmall.color : theme->Text.color);
}

void GuiInputConfig::setPress(int row)
{
	mRow = row;
	mMenu.getList()->setCursorIndex(mMenu.size() - (int)mMappings.size() + row); // (what is before is the name of the controller)
	setText(row, GUI_INPUT_CONFIG_LIST[row].skippable ? _("PRESS ANYTHING (HOLD TO SKIP)") : _("PRESS ANYTHING"), false);
	updateHelpPrompts();
}

void GuiInputConfig::setNotDefined(int row)
{
	setText(row, _("-NOT DEFINED-"), true);
}

bool GuiInputConfig::assign(Input input, int row)
{
	const std::string& name = GUI_INPUT_CONFIG_LIST[row].name;

	// (only the hotkey can be another button too)
	if (mTargetConfig->getMappedTo(input).size() > 0 && !mTargetConfig->isMappedTo(name, input) && name != "hotkey")
	{
		setText(row, _("ALREADY TAKEN"), false);
		return false;
	}

	setText(row, Utils::String::toUpper(input.string()), true);

	input.configured = true;
	mTargetConfig->mapInput(name, input);

	LOG(LogInfo) << "  Mapping [" << input.string() << "] -> " << name;
	return true;
}

std::vector<HelpPrompt> GuiInputConfig::getHelpPrompts()
{
	// (while a button is waited for, none of them does anything else)
	return mRow >= 0 ? std::vector<HelpPrompt>() : GuiSettings::getHelpPrompts();
}
