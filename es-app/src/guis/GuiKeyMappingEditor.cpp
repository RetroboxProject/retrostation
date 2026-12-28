#include "guis/GuiKeyMappingEditor.h"

#include "ApiSystem.h"
#include "components/OptionListComponent.h"
#include "guis/GuiSettings.h"
#include "views/ViewController.h"
#include "utils/StringUtil.h"
#include "utils/FileSystemUtil.h"
#include "components/ButtonGlyph.h"
#include "components/ComponentGrid.h"
#include "components/ButtonComponent.h"
#include "components/MultiLineMenuEntry.h"
#include "LocaleES.h"
#include "guis/GuiMsgBox.h"
#include "ContentInstaller.h"
#include "GuiLoading.h"
#include "guis/GuiKeyboardLayout.h"
#include "guis/GuiTextEditPopup.h"
#include "views/UIModeController.h"

#include <unordered_set>
#include <algorithm>

void GuiKeyMappingEditor::initMappingNames()
{
	mMappingNames =
	{
		{ "up",      "D-PAD UP",           "dpad_up" },
		{ "down",    "D-PAD DOWN",         "dpad_down" },
		{ "left",    "D-PAD LEFT",         "dpad_left" },
		{ "right",   "D-PAD RIGHT",        "dpad_right" },
		{ "start",   "START",        "button_start" },
		{ "select",  "SELECT",       "button_select" },

		{ "a",				 InputConfig::buttonDisplayName("a"),    InputConfig::buttonImage("a") },
		{ "b",				 InputConfig::buttonDisplayName("b"),    InputConfig::buttonImage("b") },

		{ "x",               "NORTH",   "buttons_north" },
		{ "y",               "WEST",    "buttons_west" },

		{ "joystick1up",     "LEFT ANALOG UP",     "analog_up" },
		{ "joystick1down",   "LEFT ANALOG DOWN",     "analog_down" },
		{ "joystick1left",   "LEFT ANALOG LEFT",   "analog_left" },
		{ "joystick1right",  "LEFT ANALOG RIGHT",   "analog_right" },

		{ "joystick2up",     "RIGHT ANALOG UP",     "analog_up" },
		{ "joystick2down",   "RIGHT ANALOG DOWN",     "analog_down" },
		{ "joystick2left",   "RIGHT ANALOG LEFT",   "analog_left" },
		{ "joystick2right",  "RIGHT ANALOG RIGHT",   "analog_right" },
		{ "pageup",          "LEFT SHOULDER",      "button_l" },
		{ "pagedown",        "RIGHT SHOULDER",     "button_r" },
		{ "l2",              "LEFT TRIGGER",       "button_lt" },
		{ "r2",              "RIGHT TRIGGER",      "button_rt" },
		{ "l3",              "LEFT STICK PRESS",       "analog_thumb" },
		{ "r3",              "RIGHT STICK PRESS",      "analog_thumb" },

		//{ "hotkey",          "HOTKEY",      "button_hotkey" },

		{ "hotkey + start",          "HOTKEY + START",      "button_hotkey", "button_start" },

		{ "hotkey + a",       "HOTKEY + " + InputConfig::buttonDisplayName("a"),    "button_hotkey", InputConfig::buttonImage("a") },
		{ "hotkey + b",       "HOTKEY + " + InputConfig::buttonDisplayName("b"),   "button_hotkey", InputConfig::buttonImage("b") },
		{ "hotkey + x",       "HOTKEY + NORTH",    "button_hotkey", "buttons_north" },
		{ "hotkey + y",       "HOTKEY + WEST",   "button_hotkey", "buttons_west" }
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

			GuiTextEditPopup::open(mWindow, _("EDIT DESCRIPTION"), mappingDescription, updateVal);

			return true;
		}		

		if (config->isMappedTo("x", input) && input.value != 0)
		{
			mWindow->pushGui(new GuiMsgBox(mWindow, _("Are you sure you want to delete this item?"), _("YES"), [this, mappingName]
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

void GuiKeyMappingEditor::back()
{
	if (!mDirty)
	{
		GuiSettings::back();
		return;
	}
	
	mWindow->pushGui(new GuiMsgBox(mWindow,
		_("Save changes?"),
		_("YES"), [this] { save(); delete this; },
		_("NO"), [this] { delete this; }
	));	
}

void GuiKeyMappingEditor::deleteMapping()
{
	mWindow->pushGui(new GuiMsgBox(mWindow,
		_("Are you sure?"),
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

	const float glyphHeight = theme->Text.font->getHeight(1.5f) * 0.62f;
	const auto glyph = [&](const std::string& icon)
	{
		// (the house has more in it than a letter)
		const float scale = icon == "button_hotkey" ? 1.2f : 1.0f;
		auto image = std::make_shared<ButtonGlyph>(mWindow, icon, glyphHeight * scale, theme->Text.color);
		image->setOrigin(0.5f, 0.5f); // in the middle of its cell
		return image;
	};

	mImage = glyph(mMappingInfo.icon);
	if (!trigger.combination.empty())
		mImageCombi = glyph(mMappingInfo.combination);

	mText = std::make_shared<TextComponent>(mWindow, _(Utils::String::toUpper(mMappingInfo.dispName).c_str()), theme->Text.font, theme->Text.color);
	mText->setLineSpacing(1.5);

	mTargetText = std::make_shared<TextComponent>(mWindow, mTarget.toTargetString(), theme->Text.font, theme->Text.color);
	mTargetText->setLineSpacing(1.5);

//	if (!target.description.empty())
//		mTargetText->setText(mTarget.toTargetString() + _U("      \uF05A ") + target.description);

	mDescription = std::make_shared<TextComponent>(mWindow, mTarget.description.empty() ? "" : std::string(_U("\uF05A  ")) + pgettext("keys_files", mTarget.description.c_str()), theme->Text.font, theme->Text.color);
	mDescription->setLineSpacing(1.5);

	setEntry(mImage, Vector2i(0, 0), false, false);

	if (mImageCombi != nullptr)
	{
		setEntry(mImageCombi, Vector2i(1, 0), false, false);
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

	int titleCol = 2;
	const float gap = Renderer::getScreenHeight() * 0.015f;
	const float glyphWidth = glyphHeight * ButtonGlyph::WIDEST;
	setColWidth(0, glyphWidth, false);

	if (mImageCombi != nullptr)
	{
		setColWidth(1, glyphWidth, false);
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




