#include "guis/GuiConsolesAndEmulators.h"

#include "LocaleES.h"
#include "guis/GuiMsgBox.h"
#include "systems/SystemsConfigFiles.h"
#include "views/ViewController.h"

#include "ThemeData.h"
#include "Window.h"
#include "components/OptionListComponent.h"
#include "components/TextComponent.h"
#include "renderers/Renderer.h"
#include "utils/StringUtil.h"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <string>
#include <vector>

namespace
{
	// The words of a field, separated by commas, spaces or semicolons
	std::vector<std::string> words(const std::string& text)
	{
		std::vector<std::string> found;

		std::string one;
		for (char c : text + " ")
		{
			if (c == ',' || c == ';' || isspace(static_cast<unsigned char>(c)))
			{
				if (!one.empty())
					found.push_back(one);

				one.clear();
				continue;
			}

			one += c;
		}

		return found;
	}

	std::string joined(const std::vector<std::string>& values)
	{
		std::string text;
		for (const std::string& value : values)
			text += (text.empty() ? "" : " ") + value;

		return text;
	}

	// The list of the emulator that is used when nothing was chosen: the ones that the console offers, which are
	// the ones marked in the list below it. What is marked changes while the window is open, so the list is
	// filled again from them before it is used (see GuiConsoleForm::refreshDefault)
	class DefaultEmulatorList : public OptionListComponent<std::string>
	{
	public:
		DefaultEmulatorList(Window* window, const std::function<void()>& refresh)
			: OptionListComponent<std::string>(window, _("DEFAULT EMULATOR"), false), mRefresh(refresh)
		{
			setKeepCase();
		}

		bool accept() override
		{
			mRefresh();
			return OptionListComponent<std::string>::accept();
		}

		bool input(InputConfig* config, Input input) override
		{
			// (the arrows go through the list: it has to be the one of what is marked now)
			if (input.value != 0)
				mRefresh();

			return OptionListComponent<std::string>::input(config, input);
		}

	private:
		std::function<void()> mRefresh;
	};

	// What an emulator is called on the screen (its name is only what the files call it)
	std::string labelOf(const std::string& name)
	{
		const SystemsConfig::Emulator* emulator = SystemsConfigFiles::config().findEmulator(name);
		return emulator == nullptr || emulator->label.empty() ? name : emulator->label;
	}

	void nothingSaid(Window* window, const std::string& text)
	{
		window->pushGui(new GuiMsgBox(window, text, _("OK"), nullptr));
	}

	void askToRemove(Window* window, const std::string& name, const std::function<void()>& remove)
	{
		window->pushGui(new GuiMsgBox(window, Utils::String::replace(_("Are you sure you want to remove '%s'?"), "%s", name),
			_("YES"), remove, _("NO"), nullptr));
	}

	// ---------------------------------------------------------------------------------------------
	// The window of one console: its fields, and what to do with it

	class GuiConsoleForm : public GuiSettings
	{
	public:
		GuiConsoleForm(Window* window, const SystemsConfig::Console& console, bool isNew,
			const std::function<void(const SystemsConfig::Console&)>& onSave, const std::function<void()>& onDelete)
			: GuiSettings(window, isNew ? _("NEW CONSOLE") : _("CONSOLE"), "-----", nullptr, true), mConsole(console), mIsNew(isNew),
				mOriginalName(console.name), mOnSave(onSave), mOnDelete(onDelete)
		{
			setSubTitle(mConsole.name);

			// (the name of a console is the folder of its games: with another one they are read from that folder)
			addInputTextRow(_("GAMES FOLDER"), mConsole.name, false, nullptr,
				[this](const std::string& value) { mConsole.name = value; });

			addInputTextRow(_("NAME"), mConsole.fullName, false, nullptr,
				[this](const std::string& value) { mConsole.fullName = value; });

			addInputTextRow(_("MANUFACTURER"), mConsole.manufacturer, false, nullptr,
				[this](const std::string& value) { mConsole.manufacturer = value; });

			addInputTextRow(_("YEAR"), mConsole.release > 0 ? std::to_string(mConsole.release) : "", false, nullptr,
				[this](const std::string& value) { mConsole.release = atoi(value.c_str()); });

			// (one of the list; what a file written by hand says and is not in it is offered too, not to lose it)
			std::vector<std::string> types = SystemsConfigFiles::config().types;
			if (!mConsole.type.empty() && std::find(types.cbegin(), types.cend(), mConsole.type) == types.cend())
				types.push_back(mConsole.type);

			mType = std::make_shared<OptionListComponent<std::string>>(mWindow, _("CONSOLE TYPE"), false);
			for (const std::string& type : types)
				mType->add(_(Utils::String::toUpper(type)), type, type == mConsole.type);

			if (!mType->hasSelection() && !types.empty())
				mType->selectFirstItem();

			addWithLabel(_("CONSOLE TYPE"), mType);

			addInputTextRow(_("EXTENSIONS"), joined(mConsole.extensions), false, nullptr,
				[this](const std::string& value) { mConsole.extensions = words(value); });

			addInputTextRow(_("PLATFORM"), mConsole.platform, false, nullptr,
				[this](const std::string& value) { mConsole.platform = value; });

			addInputTextRow(_("THEME"), mConsole.theme, false, nullptr,
				[this](const std::string& value) { mConsole.theme = value; });

			// (the emulators that the console offers are the ones marked in this list, and the default one is chosen
			// from those: it goes first, and it is filled again from them when it is used)
			mEmulators = std::make_shared<OptionListComponent<std::string>>(mWindow, _("EMULATORS"), true, true);
			mEmulators->setKeepCase();
			for (const SystemsConfig::Emulator& emulator : SystemsConfigFiles::config().emulators)
			{
				const bool marked = std::find(mConsole.emulators.cbegin(), mConsole.emulators.cend(), emulator.name) != mConsole.emulators.cend();
				mEmulators->add(labelOf(emulator.name), emulator.name, marked);
			}

			mOffered = mConsole.emulators;

			mDefault = std::make_shared<DefaultEmulatorList>(mWindow, [this] { refreshDefault(); });
			refreshDefault(true);

			addWithLabel(_("DEFAULT EMULATOR"), mDefault);
			addWithLabel(_("EMULATORS"), mEmulators);

			mMenu.addButton(_("ACCEPT"), _("accept"), [this] { saveEntry(); });
			mMenu.addButton(_("CANCEL"), _("CANCEL"), [this] { delete this; });

			if (!mIsNew)
				mMenu.addButton(_("DELETE"), _("DELETE"), [this] { takeOut(); });
		}

		bool input(InputConfig* config, Input input) override
		{
			// (the X of the gamepad takes it out, as in the list)
			if (!mIsNew && input.value != 0 && config->isMappedTo("x", input))
			{
				takeOut();
				return true;
			}

			return GuiSettings::input(config, input);
		}

		std::vector<HelpPrompt> getHelpPrompts() override
		{
			std::vector<HelpPrompt> prompts = GuiSettings::getHelpPrompts();

			if (!mIsNew)
				prompts.push_back(HelpPrompt("x", _("DELETE")));

			return prompts;
		}

	private:
		// What the console offers now: the emulators that are marked
		std::vector<std::string> marked()
		{
			return mEmulators->getSelectedObjects();
		}

		// The list of the default one: the ones that are marked, with the one that is chosen now (the first of them
		// when there is none marked any more, and the one of the console when it is filled for the first time)
		void refreshDefault(bool force = false)
		{
			const std::vector<std::string> offered = marked();

			if (!force && offered == mOffered && mDefault->size() > 0)
				return;

			const std::string wanted = mDefault->hasSelection() ? mDefault->getSelected() : mConsole.defaultEmulator;

			mDefault->clear();
			for (const std::string& name : offered)
				mDefault->add(labelOf(name), name, name == wanted);

			if (!mDefault->hasSelection() && !offered.empty())
				mDefault->selectFirstItem();

			mOffered = offered;
		}

		void saveEntry()
		{
			// (it is read when it is saved: a console that names an emulator that is not there does nothing)
			if (mConsole.name.empty())
			{
				nothingSaid(mWindow, _("THE GAMES FOLDER IS MISSING"));
				return;
			}

			if (mConsole.name != mOriginalName && SystemsConfigFiles::config().findConsole(mConsole.name) != nullptr)
			{
				nothingSaid(mWindow, _("THERE IS ALREADY A CONSOLE WITH THAT NAME"));
				return;
			}

			if (mConsole.fullName.empty())
				mConsole.fullName = mConsole.name;

			if (mType->hasSelection())
				mConsole.type = mType->getSelected();

			// (the ones that are marked in the list are the ones that the console offers)
			mConsole.emulators = marked();

			if (mConsole.emulators.empty())
			{
				nothingSaid(mWindow, _("A CONSOLE NEEDS AT LEAST ONE EMULATOR"));
				return;
			}

			// (the default one is one of them: the first when none was chosen)
			const std::string chosen = mDefault->hasSelection() ? mDefault->getSelected() : "";
			const bool known = std::find(mConsole.emulators.cbegin(), mConsole.emulators.cend(), chosen) != mConsole.emulators.cend();
			mConsole.defaultEmulator = known ? chosen : mConsole.emulators.front();

			if (mConsole.extensions.empty())
			{
				nothingSaid(mWindow, _("A CONSOLE NEEDS ITS EXTENSIONS"));
				return;
			}

			mOnSave(mConsole);
			delete this;
		}

		void takeOut()
		{
			askToRemove(mWindow, mOriginalName, [this] { mOnDelete(); delete this; });
		}

		SystemsConfig::Console mConsole;
		bool mIsNew;
		std::string mOriginalName;
		std::shared_ptr<OptionListComponent<std::string>> mEmulators;
		std::shared_ptr<DefaultEmulatorList> mDefault;
		std::shared_ptr<OptionListComponent<std::string>> mType;
		std::vector<std::string> mOffered; // (the ones that the list of the default one has now)
		std::function<void(const SystemsConfig::Console&)> mOnSave;
		std::function<void()> mOnDelete;
	};

	// ---------------------------------------------------------------------------------------------
	// The window of one emulator: its fields, and what to do with it

	class GuiEmulatorForm : public GuiSettings
	{
	public:
		GuiEmulatorForm(Window* window, const SystemsConfig::Emulator& emulator, bool isNew,
			const std::function<void(const SystemsConfig::Emulator&)>& onSave, const std::function<void()>& onDelete)
			: GuiSettings(window, isNew ? _("NEW EMULATOR") : _("EMULATOR"), "-----", nullptr, true), mEmulator(emulator), mIsNew(isNew),
				mOnSave(onSave), mOnDelete(onDelete)
		{
			setSubTitle(mEmulator.name);

			if (mIsNew)
				addInputTextRow(_("NAME"), mEmulator.name, false, nullptr,
					[this](const std::string& value) { mEmulator.name = value; });

			addInputTextRow(_("LABEL"), mEmulator.label, false, nullptr,
				[this](const std::string& value) { mEmulator.label = value; });

			// (the core is what %CORE% says in the command: an empty command with a core is the one of RetroArch)
			addInputTextRow(Utils::String::toUpper(_("Core")), mEmulator.core, false, nullptr,
				[this](const std::string& value) { mEmulator.core = value; });

			addInputTextRow(_("COMMAND"), mEmulator.command, false, nullptr,
				[this](const std::string& value) { mEmulator.command = value; });

			mMenu.addButton(_("ACCEPT"), _("accept"), [this] { saveEntry(); });
			mMenu.addButton(_("CANCEL"), _("CANCEL"), [this] { delete this; });

			if (!mIsNew)
				mMenu.addButton(_("DELETE"), _("DELETE"), [this] { takeOut(); });
		}

		bool input(InputConfig* config, Input input) override
		{
			if (!mIsNew && input.value != 0 && config->isMappedTo("x", input))
			{
				takeOut();
				return true;
			}

			return GuiSettings::input(config, input);
		}

		std::vector<HelpPrompt> getHelpPrompts() override
		{
			std::vector<HelpPrompt> prompts = GuiSettings::getHelpPrompts();

			if (!mIsNew)
				prompts.push_back(HelpPrompt("x", _("DELETE")));

			return prompts;
		}

	private:
		void saveEntry()
		{
			if (mEmulator.name.empty())
			{
				nothingSaid(mWindow, _("THE NAME IS MISSING"));
				return;
			}

			if (mEmulator.label.empty())
				mEmulator.label = mEmulator.name;

			if (mEmulator.command.empty() && mEmulator.core.empty())
			{
				nothingSaid(mWindow, _("THE COMMAND IS MISSING") + std::string("\n\n") + _("Write what am start needs to open the emulator"));
				return;
			}

			if (mEmulator.core.empty() && mEmulator.command.find("%CORE%") != std::string::npos)
			{
				nothingSaid(mWindow, _("CORE IS MISSING") + std::string(" (%CORE%)"));
				return;
			}

			mOnSave(mEmulator);
			delete this;
		}

		void takeOut()
		{
			askToRemove(mWindow, labelOf(mEmulator.name), [this] { mOnDelete(); delete this; });
		}

		SystemsConfig::Emulator mEmulator;
		bool mIsNew;
		std::function<void(const SystemsConfig::Emulator&)> mOnSave;
		std::function<void()> mOnDelete;
	};
}

// ------------------------------------------------------------------------------------------------

GuiConsolesAndEmulators::GuiConsolesAndEmulators(Window* window)
	: GuiSettings(window, _("CONSOLES AND EMULATORS"), "-----", nullptr, false, true)
{
	mMenu.setUpdateType(ComponentListFlags::UpdateType::UPDATE_ALWAYS);

	addTab(_("CONSOLES"));
	addTab(_("EMULATORS"));

	mMenu.addButton(_("ADD"), _("ADD"), [this] { addEntry(); });

	// (what makes the tab of the emulators show the emulators)
	setOnTabIndexChanged([this] { loadList(); });

	// (the lists of games are made again when it is left, in any way, and not on every entry: it is what makes the
	// changes apply)
	onFinalize([this, window]
	{
		if (mChanged)
			ViewController::reloadAllGamesBehind(window);
	});

	loadList();
}

void GuiConsolesAndEmulators::show(Window* window)
{
	window->pushGui(new GuiConsolesAndEmulators(window));
}

void GuiConsolesAndEmulators::loadList()
{
	mTab = getTabIndex();
	if (mTab < 0)
		mTab = 0;

	auto theme = ThemeData::getMenuTheme();
	const std::shared_ptr<Font>& font = theme->Text.font;
	const unsigned int color = theme->Text.color;

	mMenu.clear();

	const SystemsConfig::Config& config = SystemsConfigFiles::config();

	if (mTab == 0)
	{
		// (in the order of the files: the consoles of the app first, the ones that were added after them)
		for (const SystemsConfig::Console& console : config.consoles)
		{
			std::string emulator = console.defaultEmulator;
			if (emulator.empty())
				emulator = console.emulators.empty() ? "" : console.emulators.front();

			auto right = std::make_shared<TextComponent>(mWindow, labelOf(emulator), theme->TextSmall.font, theme->Text.color, ALIGN_RIGHT);
			right->setSize(Renderer::getScreenWidth() * 0.4f, theme->Text.font->getHeight());

			ComponentListRow row;
			row.addElement(std::make_shared<TextComponent>(mWindow, Utils::String::toUpper(console.fullName), font, color), true);
			row.addElement(right, false);
			row.makeAcceptInputHandler([this, console] { editConsole(console); });

			mMenu.addRow(row, false, true, console.name);
		}
	}
	else
	{
		for (const SystemsConfig::Emulator& emulator : config.emulators)
		{
			auto right = std::make_shared<TextComponent>(mWindow, emulator.name, theme->TextSmall.font, theme->Text.color, ALIGN_RIGHT);
			right->setSize(Renderer::getScreenWidth() * 0.4f, theme->Text.font->getHeight());

			ComponentListRow row;
			row.addElement(std::make_shared<TextComponent>(mWindow, emulator.label, font, color), true);
			row.addElement(right, false);
			row.makeAcceptInputHandler([this, emulator] { editEmulator(emulator); });

			mMenu.addRow(row, false, true, emulator.name);
		}
	}

	updateSize();
}

void GuiConsolesAndEmulators::addEntry()
{
	if (mTab == 0)
	{
		SystemsConfig::Console console;
		console.type = "console";
		editConsole(console);

		return;
	}

	SystemsConfig::Emulator emulator;
	editEmulator(emulator);
}

void GuiConsolesAndEmulators::editConsole(const SystemsConfig::Console& console)
{
	const bool isNew = console.name.empty();

	mWindow->pushGui(new GuiConsoleForm(mWindow, console, isNew,
		[this, name = console.name](const SystemsConfig::Console& saved) { save(saved, name); },
		[this, name = console.name] { remove(name, true); }));
}

void GuiConsolesAndEmulators::editEmulator(const SystemsConfig::Emulator& emulator)
{
	const bool isNew = emulator.name.empty();

	mWindow->pushGui(new GuiEmulatorForm(mWindow, emulator, isNew,
		[this](const SystemsConfig::Emulator& saved) { save(saved); },
		[this, name = emulator.name] { remove(name, false); }));
}

void GuiConsolesAndEmulators::save(const SystemsConfig::Console& console, const std::string& previousName)
{
	std::string error;
	const bool renamed = !previousName.empty() && previousName != console.name;
	if (renamed ? !SystemsConfigFiles::rename(previousName, console, error) : !SystemsConfigFiles::save(console, error))
	{
		nothingSaid(mWindow, _("IT COULD NOT BE SAVED:") + "\n" + error);
		return;
	}

	mChanged = true;
	loadList();
}

void GuiConsolesAndEmulators::save(const SystemsConfig::Emulator& emulator)
{
	std::string error;
	if (!SystemsConfigFiles::save(emulator, error))
	{
		nothingSaid(mWindow, _("IT COULD NOT BE SAVED:") + "\n" + error);
		return;
	}

	mChanged = true;
	loadList();
}

void GuiConsolesAndEmulators::remove(const std::string& name, bool console)
{
	std::string error;
	if (!SystemsConfigFiles::remove(name, console, error))
	{
		nothingSaid(mWindow, _("IT COULD NOT BE SAVED:") + "\n" + error);
		return;
	}

	mChanged = true;
	loadList();
}

bool GuiConsolesAndEmulators::input(InputConfig* config, Input input)
{
	// (the X of the gamepad takes out what is selected: it asks first)
	if (input.value != 0 && config->isMappedTo("x", input) && !mMenu.isCursorToButtons())
	{
		const std::string selected = mMenu.getSelected();
		if (!selected.empty())
		{
			askToRemove(mWindow, mTab == 0 ? selected : labelOf(selected), [this, selected] { remove(selected, mTab == 0); });
			return true;
		}
	}

	return GuiSettings::input(config, input);
}

std::vector<HelpPrompt> GuiConsolesAndEmulators::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts = GuiSettings::getHelpPrompts();
	prompts.push_back(HelpPrompt("x", _("DELETE")));
	prompts.push_back(HelpPrompt(BUTTON_OK, _("EDIT")));

	return prompts;
}
