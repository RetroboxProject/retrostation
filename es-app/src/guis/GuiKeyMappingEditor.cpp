#include "guis/GuiKeyMappingEditor.h"

#include "ApiSystem.h"
#include "components/OptionListComponent.h"
#include "guis/GuiSettings.h"
#include "views/ViewController.h"
#include "utils/StringUtil.h"
#include "utils/FileSystemUtil.h"
#include "components/ComponentGrid.h"
#include "components/ButtonComponent.h"
#include "components/MultiLineMenuEntry.h"
#include "LocaleES.h"
#include "guis/GuiMsgBox.h"
#include "ContentInstaller.h"
#include "GuiLoading.h"
#include "guis/GuiKeyboardLayout.h"
#include "guis/GuiTextEditPopup.h"
#include "guis/GuiTextEditPopupKeyboard.h"
#include "views/UIModeController.h"

#include <unordered_set>
#include <algorithm>

void GuiKeyMappingEditor::initMappingNames()
{
	mMappingNames =
	{
		{ "up",      "D-PAD UP",           ":/help/dpad_up.svg" },
		{ "down",    "D-PAD DOWN",         ":/help/dpad_down.svg" },
		{ "left",    "D-PAD LEFT",         ":/help/dpad_left.svg" },
		{ "right",   "D-PAD RIGHT",        ":/help/dpad_right.svg" },
		{ "start",   "START",        ":/help/button_start.svg" },
		{ "select",  "SELECT",       ":/help/button_select.svg" },

		{ "a",				 InputConfig::buttonDisplayName("a"),    InputConfig::buttonImage("a") },
		{ "b",				 InputConfig::buttonDisplayName("b"),    InputConfig::buttonImage("b") },

		{ "x",               "NORTH",   ":/help/buttons_north.svg" },
		{ "y",               "WEST",    ":/help/buttons_west.svg" },

		{ "joystick1up",     "LEFT ANALOG UP",     ":/help/analog_up.svg" },
		{ "joystick1down",   "LEFT ANALOG DOWN",     ":/help/analog_down.svg" },
		{ "joystick1left",   "LEFT ANALOG LEFT",   ":/help/analog_left.svg" },
		{ "joystick1right",  "LEFT ANALOG RIGHT",   ":/help/analog_right.svg" },

		{ "joystick2up",     "RIGHT ANALOG UP",     ":/help/analog_up.svg" },
		{ "joystick2down",   "RIGHT ANALOG DOWN",     ":/help/analog_down.svg" },
		{ "joystick2left",   "RIGHT ANALOG LEFT",   ":/help/analog_left.svg" },
		{ "joystick2right",  "RIGHT ANALOG RIGHT",   ":/help/analog_right.svg" },
		{ "pageup",          "LEFT SHOULDER",      ":/help/button_l.svg" },
		{ "pagedown",        "RIGHT SHOULDER",     ":/help/button_r.svg" },
		{ "l2",              "LEFT TRIGGER",       ":/help/button_lt.svg" },
		{ "r2",              "RIGHT TRIGGER",      ":/help/button_rt.svg" },
		{ "l3",              "LEFT STICK PRESS",       ":/help/analog_thumb.svg" },
		{ "r3",              "RIGHT STICK PRESS",      ":/help/analog_thumb.svg" },

		//{ "hotkey",          "HOTKEY",      ":/help/button_hotkey.svg" },

		{ "hotkey + start",          "HOTKEY + START",      ":/help/button_hotkey.svg", ":/help/button_start.svg" },

		{ "hotkey + a",       "HOTKEY + " + InputConfig::buttonDisplayName("a"),    ":/help/button_hotkey.svg", InputConfig::buttonImage("a") },
		{ "hotkey + b",       "HOTKEY + " + InputConfig::buttonDisplayName("b"),   ":/help/button_hotkey.svg", InputConfig::buttonImage("b") },
		{ "hotkey + x",       "HOTKEY + NORTH",    ":/help/button_hotkey.svg", ":/help/buttons_north.svg" },
		{ "hotkey + y",       "HOTKEY + WEST",   ":/help/button_hotkey.svg", ":/help/buttons_west.svg" }
	};
}

GuiKeyMappingEditor::GuiKeyMappingEditor(Window* window, IKeyboardMapContainer* mapping, bool editable)
	: GuiSettings(window, _("PAD TO KEYBOARD CONFIGURATION"), "-----", nullptr, false, true)
{
	initMappingNames();

	mEditable = editable;
	if (!UIModeController::getInstance()->isUIModeFull())
		mEditable = false;

	mPlayer = 0;
	mMapping = mapping->getKeyboardMapping();
	mDirty = false;

	//mMapping.players[0].mappings

	if (mEditable)
	{
		mMenu.setSubTitle(_("SELECT ACTIONS TO CHANGE"));
		mMenu.addButton(_("SAVE"), _("SAVE"), [this] { save(); delete this; });
		if (mMapping.isValid())
			mMenu.addButton(_("DELETE"), _("DELETE"), [this] { deleteMapping(); });
	}
	addBackButton();

	const std::string names[] = { _("PLAYER 1"), _("PLAYER 2"), _("PLAYER 3"), _("PLAYER 4") };
	for (int player = 0; player < 4; player++)
		if (player == 0 || mEditable || mMapping.getPlayerMappings(player).size() > 0)
		{
			mPlayers.push_back(player);
			addTab(names[player]);
		}

	mMenu.getList()->setCursorChangedCallback([this](const CursorState& /*state*/) { updateHelpPrompts(); });

	loadList(false);
}

void GuiKeyMappingEditor::OnTabChanged(int newIndex)
{
	mPlayer = mPlayers[newIndex];
	loadList(false);
}

void GuiKeyMappingEditor::loadList(bool restoreIndex)
{
	const auto list = mMenu.getList();
	int idx = !restoreIndex ? -1 : list->getCursorIndex();
	bool last = (idx == list->size() - 1);
	list->clear();

	int i = 0;
	bool gp = false;
	std::string mouseMapping = mMapping.getMouseMapping(mPlayer);


	//	list->addGroup(_("JOYSTICK MAPPING"));
	//	i++;

	for (auto mappingName : mMappingNames)
	{
		if (!mouseMapping.empty() && Utils::String::startsWith(mappingName.name, mouseMapping))
			continue;

		ComponentListRow row;

		KeyMappingFile::KeyMapping km = mMapping.getKeyMapping(mPlayer, mappingName.name);
		if (!mEditable && km.targets.size() == 0)
			continue;

		if (!gp && mappingName.name.find("+") != std::string::npos && mEditable)
		{
			list->addGroup(_("COMBINATIONS"));
			gp = true;
			i++;
		}

		auto accept = [this, mappingName](const std::set<std::string>& target)
		{
			if (mMapping.updateMapping(mPlayer, mappingName.name, target))
			{
				mDirty = true;
				loadList(true);
			}
		};

		auto grid = std::make_shared<GuiKeyMappingEditorEntry>(mWindow, mappingName, km);
		row.addElement(grid, true);

		if (mEditable)
		{
			row.makeAcceptInputHandler([this, km, mappingName, accept]
			{
				if (GuiKeyboardLayout::isEnabled())
				{
					std::set<std::string> tgs = km.targets;
					mWindow->pushGui(new GuiKeyboardLayout(mWindow, accept, &tgs));
				}
			});
		}

		list->addRow(row, i == idx, false, km.targets.size() == 0 ? "" : mappingName.name);
		i++;
	}

	// Show alternative unknown combinations ( with 2 triggers )
	for (auto extraMapping : mMapping.getPlayerMappings(mPlayer))
	{
		if (extraMapping.triggers.size() < 2)
			continue;

		bool known = false;

		for (auto mappingName : mMappingNames)
			known |= extraMapping.triggerEquals(mappingName.name);

		if (!known)
		{
			MappingInfo ifo;

			for (auto trigger : extraMapping.triggers)
			{
				for (auto mappingName : mMappingNames)
				{
					if (mappingName.name == trigger)
					{
						if (ifo.icon.empty())
							ifo.icon = mappingName.icon;
						else
							ifo.combination = mappingName.icon;

						if (ifo.dispName.empty())
							ifo.dispName = mappingName.dispName;
						else
							ifo.dispName = ifo.dispName + " + " + mappingName.dispName;

						if (ifo.name.empty())
							ifo.name = mappingName.name;
						else
							ifo.name = ifo.name + " + " + mappingName.name;

						break;
					}
				}
			}

			if (ifo.dispName.empty())
				continue;

			if (!gp && mEditable)
			{
				list->addGroup(_("COMBINATIONS"));
				gp = true;
			}

			ComponentListRow row;

			auto grid = std::make_shared<GuiKeyMappingEditorEntry>(mWindow, ifo, extraMapping);
			row.addElement(grid, true);

			if (mEditable)
			{
				auto accept = [this, ifo](const std::set<std::string>& target)
				{
					if (mMapping.updateMapping(mPlayer, ifo.name, target))
					{
						mDirty = true;
						loadList(true);
					}
				};

				row.makeAcceptInputHandler([this, extraMapping, accept]
				{
					if (GuiKeyboardLayout::isEnabled())
					{
						std::set<std::string> tgs = extraMapping.targets;
						mWindow->pushGui(new GuiKeyboardLayout(mWindow, accept, &tgs));
					}
				});
			}


			list->addRow(row, idx > 0 && last);
		}
	}


	if (mEditable || !mouseMapping.empty())
	{
		list->addGroup(_("MOUSE CURSOR"));
		i++;

		ComponentListRow mouseRow;

		auto theme = ThemeData::getMenuTheme();

		auto text = std::make_shared<TextComponent>(mWindow, _("EMULATE MOUSE CURSOR"), theme->Text.font, theme->Text.color);
		mouseRow.addElement(text, true);

		if (mEditable)
		{
			auto imageSource = std::make_shared< OptionListComponent<std::string> >(mWindow, _("EMULATE MOUSE CURSOR"));

			imageSource->addRange({
				{ _("NO"), "" },
				{ _("LEFT ANALOG STICK") , "joystick1" },
				{ _("RIGHT ANALOG STICK") , "joystick2" } }, mouseMapping);

			mouseRow.addElement(imageSource, false);

			list->addRow(mouseRow, idx > 0 && last);

			imageSource->setSelectedChangedCallback([this](const std::string& name)
			{
				if (mMapping.setMouseMapping(mPlayer, name))
				{
					mDirty = true;
					loadList(true);
				}
			});
		}
		else
		{
			auto info = std::make_shared<TextComponent>(mWindow, mouseMapping == "joystick1" ? _("LEFT ANALOG STICK") : _("RIGHT ANALOG STICK"), theme->Text.font, theme->Text.color);
			info->setPadding(Vector4f(0, 0, Renderer::getScreenWidth() * 0.01f, 0));
			mouseRow.addElement(info, false);
			list->addRow(mouseRow, idx > 0 && last);
		}

		i++;
	}

	mMenu.updateSize();
}

bool GuiKeyMappingEditor::input(InputConfig* config, Input input)
{
	const auto list = mMenu.getList();

	if(config->isMappedTo("start", input) && input.value != 0)
	{
		save();

		// close everything
		Window* window = mWindow;
		while (window->peekGui() && window->peekGui() != ViewController::get())
			delete window->peekGui();

		return true;
	}

	if (list->size() > 0 && !list->getSelected().empty())
	{
		std::string mappingName = list->getSelected();
		std::string mappingDescription = mMapping.getMappingDescription(mPlayer, mappingName);

		if (config->isMappedTo("y", input) && input.value != 0)
		{
			auto updateVal = [this, mappingName](const std::string& newVal)
			{
				if (mMapping.updateMappingDescription(mPlayer, mappingName, newVal))
				{
					mDirty = true;
					loadList(true);
				}
			};

			if (Settings::getInstance()->getBool("UseOSK"))
				mWindow->pushGui(new GuiTextEditPopupKeyboard(mWindow, _("EDIT DESCRIPTION"), mappingDescription, updateVal, false));
			else
				mWindow->pushGui(new GuiTextEditPopup(mWindow, _("EDIT DESCRIPTION"), mappingDescription, updateVal, false));

			return true;
		}		

		if (config->isMappedTo("x", input) && input.value != 0)
		{
			mWindow->pushGui(new GuiMsgBox(mWindow, _("ARE YOU SURE YOU WANT TO DELETE THIS ITEM?"), _("YES"), [this, mappingName]
			{
				if (mMapping.removeMapping(mPlayer, mappingName))
				{
					mDirty = true;
					loadList(true);
				}
			}, _("NO"), nullptr));

			return true;
		}
	}

	return GuiSettings::input(config, input);
}

std::vector<HelpPrompt> GuiKeyMappingEditor::getHelpPrompts()
{
	const auto list = mMenu.getList();
	std::vector<HelpPrompt> prompts;
	prompts.push_back(HelpPrompt(BUTTON_BACK, _("BACK")));
	prompts.push_back(HelpPrompt("start", _("SAVE")));

	if (list->size() > 0 && !list->getSelected().empty())
	{
		prompts.push_back(HelpPrompt("x", _("DELETE MAPPING")));
		prompts.push_back(HelpPrompt("y", _("EDIT DESCRIPTION")));
	}

	return prompts;
}

void GuiKeyMappingEditor::goBack()
{
	if (!mDirty)
	{
		GuiSettings::goBack();
		return;
	}
	
	mWindow->pushGui(new GuiMsgBox(mWindow,
		_("SAVE CHANGES?"),
		_("YES"), [this] { save(); delete this; },
		_("NO"), [this] { delete this; }
	));	
}

void GuiKeyMappingEditor::deleteMapping()
{
	mWindow->pushGui(new GuiMsgBox(mWindow,
		_("ARE YOU SURE?"),
		_("YES"), [this] { mMapping.deleteFile(); delete this; },
		_("NO"), [this] { }
	));
}

void GuiKeyMappingEditor::save()
{
	if (!mDirty)
		return;

	mMapping.save();
	mDirty = false;
}

void GuiKeyMappingEditor::updateHelpPrompts()
{
	if (mWindow->peekGui() != this)
		return;

	std::vector<HelpPrompt> prompts = getHelpPrompts();
	setWindowHelpPrompts(prompts, getHelpStyle());
}

//////////////////////////////////////////////////////////////
// GuiKeyMappingEditorEntry
//////////////////////////////////////////////////////////////

GuiKeyMappingEditorEntry::GuiKeyMappingEditorEntry(Window* window, MappingInfo& trigger, KeyMappingFile::KeyMapping& target) :
	ComponentGrid(window, Vector2i(trigger.combination.empty()? 5 : 6, 1))
{	
	mMappingInfo = trigger;
	mTarget = target;

	auto theme = ThemeData::getMenuTheme();

	mImage = std::make_shared<ImageComponent>(mWindow);
	mImage->setColor(theme->Text.color);
	mImage->setImage(mMappingInfo.icon);

	if (!trigger.combination.empty())
	{
		mImageCombi = std::make_shared<ImageComponent>(mWindow);
		mImageCombi->setColor(theme->Text.color);
		mImageCombi->setImage(mMappingInfo.combination);
	}

	mText = std::make_shared<TextComponent>(mWindow, _(Utils::String::toUpper(mMappingInfo.dispName).c_str()), theme->Text.font, theme->Text.color);
	mText->setLineSpacing(1.5);

	mTargetText = std::make_shared<TextComponent>(mWindow, mTarget.toTargetString(), theme->Text.font, theme->Text.color);
	mTargetText->setLineSpacing(1.5);

//	if (!target.description.empty())
//		mTargetText->setText(mTarget.toTargetString() + _U("      \uF05A ") + target.description);

	mDescription = std::make_shared<TextComponent>(mWindow, mTarget.description.empty() ? "" : std::string(_U("\uF05A  ")) + pgettext("keys_files", mTarget.description.c_str()), theme->Text.font, theme->Text.color);
	mDescription->setLineSpacing(1.5);

	setEntry(mImage, Vector2i(0, 0), false, true);

	if (mImageCombi != nullptr)
	{
		setEntry(mImageCombi, Vector2i(1, 0), false, true);
		setEntry(mText, Vector2i(3, 0), false, true);
		setEntry(mTargetText, Vector2i(4, 0), false, true);
		setEntry(mDescription, Vector2i(5, 0), false, true);
	}
	else
	{
		setEntry(mText, Vector2i(2, 0), false, true);
		setEntry(mTargetText, Vector2i(3, 0), false, true);
		setEntry(mDescription, Vector2i(4, 0), false, true);
	}

	float h = mText->getSize().y();
	mImage->setMaxSize(h, h * 0.80f);
	mImage->setPadding(Vector4f(8, 8, 8, 8));

	int titleCol = 2;
	const float gap = Renderer::getScreenHeight() * 0.015f;
	setColWidth(0, h * 1.15f, false);

	if (mImageCombi != nullptr)
	{
		mImageCombi->setMaxSize(h, h * 0.80f);
		mImageCombi->setPadding(Vector4f(8, 8, 8, 8));
		setColWidth(1, h * 1.15f, false);
		titleCol++;
	}

	setColWidth(titleCol - 1, gap, false);
	setColWidthPerc(titleCol, 0.34f, false);
	setColWidthPerc(titleCol+2, 0.32f, false);
	
	setSize(0, mText->getSize().y() * 1.0f);
}

void GuiKeyMappingEditorEntry::setColor(unsigned int color)
{
	mImage->setColor(color);

	if (mImageCombi)
		mImageCombi->setColor(color);

	mText->setColor(color);
	mTargetText->setColor(color);
	mDescription->setColor(color);
}




