#include "guis/GuiSettings.h"

#include "views/ViewController.h"
#include "Settings.h"
#include "SystemData.h"
#include "Window.h"
#include "LocaleES.h"
#include "SystemConf.h"
#include "guis/GuiSwitchLayout.h"
#include "guis/GuiTextEditPopup.h"
#include "guis/GuiTextEditPopupKeyboard.h"
#include "guis/GuiMsgBox.h"
#include "components/SwitchComponent.h"
#include "components/OptionListComponent.h"

GuiSettings::GuiSettings(Window* window, const std::string& title, bool tabbedUI) : GuiSettings(window, title, "", nullptr, false, tabbedUI) { }

GuiSettings::GuiSettings(Window* window, 
	const std::string& title,
	const std::string& customButton,
	const std::function<void(GuiSettings*)>& func,
	bool animate,
	bool tabbedUI) : GuiComponent(window), mMenu(window, title, Font::get(FONT_SIZE_LARGE), "", tabbedUI)
{
	addChild(&mMenu);

	mTitleText = title;
	mPlainPage = tabbedUI || (!customButton.empty() && func != nullptr && customButton != "-----");

	if (tabbedUI)
		mMenu.setOnTabIndexChanged([this] { OnTabChanged(mMenu.getTabIndex()); });

	mCloseButton = "start";

	if (!customButton.empty() && func != nullptr && customButton != "-----")
		mMenu.addButton(customButton, customButton, [this, func] { func(this); });

	if (customButton != "-----")
		mMenu.addButton(_("BACK"), _("go back"), [this] { close(); });

	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());
	
	if (animate)
	{
		// placed like the others for now; the animation starts with the first frame, when the entries are in
		mPendingAnimation = true;
	}
	if (Renderer::ScreenSettings::fullScreenMenus())
		mMenu.setPosition((Renderer::getScreenWidth() - mMenu.getSize().x()) / 2, (Renderer::getScreenHeight() - mMenu.getSize().y()) / 2);
	else
		mMenu.setPosition((mSize.x() - mMenu.getSize().x()) / 2, Renderer::getScreenHeight() * 0.15f);
}

void GuiSettings::update(int deltaTime)
{
	if (mPendingAnimation)
	{
		mPendingAnimation = false;

		// the same as the main menu comes in with
		if (Renderer::ScreenSettings::fullScreenMenus())
			mMenu.animateTo(Vector2f((Renderer::getScreenWidth() - mMenu.getSize().x()) / 2, (Renderer::getScreenHeight() - mMenu.getSize().y()) / 2));
		else
			mMenu.animateTo(Vector2f((Renderer::getScreenWidth() - mMenu.getSize().x()) / 2, Renderer::getScreenHeight() * 0.15f));
	}

	GuiComponent::update(deltaTime);
}

void GuiSettings::setOnTabIndexChanged(const std::function<void()>& callback)
{
	mMenu.setOnTabIndexChanged(callback);
}

int GuiSettings::getTabIndex()
{
	return mMenu.getTabIndex();
}

GuiSettings::~GuiSettings()
{
	if (mOnDestroy != nullptr)
		mOnDestroy(this);
}

// Closes everything over the main view. A settings menu closed from here keeps what was changed in it (and tells what
// follows from it), as if it was closed with B: deleting it would lose the changes
static void closeAllMenus(Window* window)
{
	while (window->peekGui() && window->peekGui() != ViewController::get())
	{
		if (GuiSettings* settings = dynamic_cast<GuiSettings*>(window->peekGui()))
			settings->close();
		else
			delete window->peekGui();
	}
}

void GuiSettings::close()
{
	save();

	if (mOnFinalizeFunc != nullptr)
		mOnFinalizeFunc();

	delete this;
}

void GuiSettings::save()
{
	if (!mDoSave)
		return;

	if(!mSaveFuncs.size())
		return;

	for(auto it = mSaveFuncs.cbegin(); it != mSaveFuncs.cend(); it++)
		(*it)();

	Settings::getInstance()->saveFile();
	SystemConf::getInstance()->saveSystemConf();
}

bool GuiSettings::input(InputConfig* config, Input input)
{
	if(config->isMappedTo(BUTTON_BACK, input) && input.value != 0)
	{
		close();
		return true;
	}

	if(config->isMappedTo(mCloseButton, input) && input.value != 0)
	{
		// close everything
		closeAllMenus(mWindow);
		return true;
	}
	
	const bool handled = GuiComponent::input(config, input);

	// (the buttons of the menu are not drawn in a page of its own, so the cursor does not go to them)
	if (usesPageStyle() && mMenu.isCursorToButtons())
		mMenu.setCursorToList();

	return handled;
}

HelpStyle GuiSettings::getHelpStyle()
{
	HelpStyle style = HelpStyle();

	if (ViewController::get()->getState().getSystem() != nullptr)
		style.applyTheme(ViewController::get()->getState().getSystem()->getTheme(), "system");

	return style;
}

std::vector<HelpPrompt> GuiSettings::getHelpPrompts()
{
	// (the page that is drawn over the whole screen has its own help: the window draws none)
	if (usesPageStyle())
		return std::vector<HelpPrompt>();

	return collectPrompts();
}

std::vector<HelpPrompt> GuiSettings::collectPrompts()
{
	std::vector<HelpPrompt> prompts = mMenu.getHelpPrompts();

	prompts.push_back(HelpPrompt(BUTTON_BACK, _("BACK"), [&] { close(); }));
	prompts.push_back(HelpPrompt(mCloseButton, _("CLOSE"), [&] 
	{ 
		// close everything
		closeAllMenus(mWindow);
	}));

	return prompts;
}

void GuiSettings::addSubMenu(const std::string& label, const std::function<void()>& func) 
{
	ComponentListRow row;
	row.makeAcceptInputHandler(func);

	auto theme = ThemeData::getMenuTheme();

	auto entryMenu = std::make_shared<TextComponent>(mWindow, label, theme->Text.font, theme->Text.color);
	if (EsLocale::isRTL())
		entryMenu->setHorizontalAlignment(Alignment::ALIGN_RIGHT);

	row.addElement(entryMenu, true);

	auto arrow = makeArrow(mWindow);

	if (EsLocale::isRTL())
		arrow->setFlipX(true);

	row.addElement(arrow, false);

	mMenu.addRow(row);
};

void GuiSettings::addInputTextConfigRow(const std::string& title, const std::string& settingsID, bool password, bool storeInSettings
	, const std::function<void(Window*, std::string/*title*/, std::string /*value*/, const std::function<void(std::string)>& onsave)>& customEditor)
{
	auto theme = ThemeData::getMenuTheme();
	std::shared_ptr<Font> font = theme->Text.font;
	unsigned int color = theme->Text.color;

	// LABEL
	Window *window = mWindow;
	ComponentListRow row;

	auto lbl = std::make_shared<TextComponent>(window, title, font, color);
	if (EsLocale::isRTL())
		lbl->setHorizontalAlignment(Alignment::ALIGN_RIGHT);

	row.addElement(lbl, true); // label

	std::string value = storeInSettings ? Settings::getInstance()->getString(settingsID) : SystemConf::getInstance()->get(settingsID);

	std::string text = ((password && value != "") ? "*********" : value);
	std::shared_ptr<TextComponent> ed = std::make_shared<TextComponent>(window, text, font, color, ALIGN_RIGHT);
	if (EsLocale::isRTL())
		ed->setHorizontalAlignment(Alignment::ALIGN_LEFT);
		
	// ed->setRenderBackground(true); ed->setBackgroundColor(0xFFFF00FF); // Debug only
	
	ed->setSize(font->sizeText(text+"  ").x(), 0);
	row.addElement(ed, false);

	auto spacer = std::make_shared<GuiComponent>(mWindow);
	spacer->setSize(Renderer::getScreenWidth() * 0.005f, 0);
	row.addElement(spacer, false);

	auto bracket = std::make_shared<ImageComponent>(mWindow);
	bracket->setImage(theme->Icons.arrow);
	bracket->setResize(Vector2f(0, lbl->getFont()->getLetterHeight()));

	if (EsLocale::isRTL())
		bracket->setFlipX(true);

	row.addElement(bracket, false);

	// it needs a local copy for the lambdas
	std::string localSettingsID = settingsID;

	auto updateVal = [this, font, ed, localSettingsID, password, storeInSettings](const std::string &newVal)
	{
		if (!password)
		{
			ed->setValue(newVal);
			ed->setSize(font->sizeText(newVal + "  ").x(), 0);

			mMenu.updateSize();
		}
		else
		{
			ed->setValue("*********");
			ed->setSize(font->sizeText("*********  ").x(), 0);
			mMenu.updateSize();
		}

		if (storeInSettings)
			Settings::getInstance()->setString(localSettingsID, newVal);
		else
			SystemConf::getInstance()->set(localSettingsID, newVal);
	}; // ok callback (apply new value to ed)

	bool localStoreInSettings = storeInSettings;
	row.makeAcceptInputHandler([this, title, updateVal, localSettingsID, localStoreInSettings, customEditor, password]
	{
		std::string data = localStoreInSettings ? Settings::getInstance()->getString(localSettingsID) : SystemConf::getInstance()->get(localSettingsID);

#ifdef BATOCERA
		if (password && (SystemConf::getInstance()->get("system.security.enabled") == "1"))
			data.clear();
#endif
		if (customEditor != nullptr)
			customEditor(mWindow, title, data, updateVal);
		else if (Settings::getInstance()->getBool("UseOSK"))
			mWindow->pushGui(new GuiTextEditPopupKeyboard(mWindow, title, data, updateVal, false));
		else
			mWindow->pushGui(new GuiTextEditPopup(mWindow, title, data, updateVal, false));
	});

	addRow(row);
}

void GuiSettings::addInputTextRow(const std::string& title, const std::string& value, bool password
	, const std::function<void(Window*, std::string/*title*/, std::string /*value*/, const std::function<void(std::string)>& onsave)>& customEditor
	, const std::function<void(std::string)>& onsave)
{
	auto theme = ThemeData::getMenuTheme();
	std::shared_ptr<Font> font = theme->Text.font;
	unsigned int color = theme->Text.color;

	// LABEL
	Window *window = mWindow;
	ComponentListRow row;

	auto lbl = std::make_shared<TextComponent>(window, title, font, color);
	if (EsLocale::isRTL())
		lbl->setHorizontalAlignment(Alignment::ALIGN_RIGHT);

	row.addElement(lbl, true); // label

	std::string text = ((password && value != "") ? "*********" : value);
	std::shared_ptr<TextComponent> ed = std::make_shared<TextComponent>(window, text, font, color, ALIGN_RIGHT);
	if (EsLocale::isRTL())
		ed->setHorizontalAlignment(Alignment::ALIGN_LEFT);
		
	// ed->setRenderBackground(true); ed->setBackgroundColor(0xFFFF00FF); // Debug only
	
	ed->setSize(font->sizeText(text+"  ").x(), 0);
	row.addElement(ed, false);

	auto spacer = std::make_shared<GuiComponent>(mWindow);
	spacer->setSize(Renderer::getScreenWidth() * 0.005f, 0);
	row.addElement(spacer, false);

	auto bracket = std::make_shared<ImageComponent>(mWindow);
	bracket->setImage(theme->Icons.arrow);
	bracket->setResize(Vector2f(0, lbl->getFont()->getLetterHeight()));

	if (EsLocale::isRTL())
		bracket->setFlipX(true);

	row.addElement(bracket, false);

	auto updateVal = [this, font, ed, password, onsave](const std::string &newVal)
	{
		if (!password)
		{
			ed->setValue(newVal);
			ed->setSize(font->sizeText(newVal + "  ").x(), 0);

			mMenu.updateSize();
		}
		else
		{
			ed->setValue("*********");
			ed->setSize(font->sizeText("*********  ").x(), 0);
			mMenu.updateSize();
		}

		onsave(newVal);

	}; // ok callback (apply new value to ed)

	row.makeAcceptInputHandler([this, title, updateVal, customEditor, value, password]
	{
	  std::string data = value;
#ifdef BATOCERA
		if (password && (SystemConf::getInstance()->get("system.security.enabled") == "1"))
			data.clear();
#endif
		if (customEditor != nullptr)
			customEditor(mWindow, title, data, updateVal);
		else if (Settings::getInstance()->getBool("UseOSK"))
			mWindow->pushGui(new GuiTextEditPopupKeyboard(mWindow, title, data, updateVal, false));
		else
			mWindow->pushGui(new GuiTextEditPopup(mWindow, title, data, updateVal, false));
	});

	addRow(row);
}

void GuiSettings::addFileBrowser(const std::string& title, const std::string& settingsID, GuiFileBrowser::FileTypes type, bool storeInSettings)
{
	Window* window = mWindow;

	std::string value = storeInSettings ? Settings::getInstance()->getString(settingsID) : SystemConf::getInstance()->get(settingsID);

	auto theme = ThemeData::getMenuTheme();

	ComponentListRow row;

	auto lbl = std::make_shared<TextComponent>(window, Utils::String::toUpper(title), theme->Text.font, theme->Text.color);
	lbl->setSize(theme->Text.font->sizeText(Utils::String::toUpper(title) + "  ").x(), 0);
	row.addElement(lbl, false); // label

	std::shared_ptr<TextComponent> ed = std::make_shared<TextComponent>(window, "", theme->Text.font, theme->Text.color, ALIGN_RIGHT);
	row.addElement(ed, true);

	auto spacer = std::make_shared<GuiComponent>(window);
	spacer->setSize(Renderer::getScreenWidth() * 0.005f, 0);
	row.addElement(spacer, false);

	auto bracket = std::make_shared<ImageComponent>(window);
	bracket->setImage(ThemeData::getMenuTheme()->Icons.arrow);
	bracket->setResize(Vector2f(0, lbl->getFont()->getLetterHeight()));
	row.addElement(bracket, false);

	std::string localSettingsID = settingsID;
	bool localStoreInSettings = storeInSettings;

	auto updateVal = [this, ed, localSettingsID, localStoreInSettings](const std::string &newVal)
	{
		ed->setValue(newVal);			
		mMenu.updateSize();

		if (localStoreInSettings)
			Settings::getInstance()->setString(localSettingsID, newVal);
		else
			SystemConf::getInstance()->set(localSettingsID, newVal);
	};

	row.makeAcceptInputHandler([window, title, type, ed, updateVal]
	{
		auto parent = Utils::FileSystem::getParent(ed->getValue());
		window->pushGui(new GuiFileBrowser(window, parent, ed->getValue(), type, updateVal, title));
	});

	ed->setValue(value);


	addRow(row);
}

std::shared_ptr<SwitchComponent> GuiSettings::addSwitch(const std::string& title, const std::string& description, const std::string& settingsID, bool storeInSettings, const std::function<void()>& onChanged)
{
	Window* window = mWindow;

	bool value = storeInSettings ? Settings::getInstance()->getBool(settingsID) : SystemConf::getInstance()->getBool(settingsID);

	auto comp = std::make_shared<SwitchComponent>(mWindow);
	comp->setState(value);

	if (!description.empty())
		addWithDescription(title, description, comp);
	else 
		addWithLabel(title, comp);

	std::string localSettingsID = settingsID;
	bool localStoreInSettings = storeInSettings;

	addSaveFunc([comp, localStoreInSettings, localSettingsID, onChanged]
	{
		bool changed = localStoreInSettings ? Settings::getInstance()->setBool(localSettingsID, comp->getState()) : SystemConf::getInstance()->setBool(localSettingsID, comp->getState());
		if (changed && onChanged != nullptr)
			onChanged();
	});

	return comp;
}

std::shared_ptr<OptionListComponent<std::string>> GuiSettings::addOptionList(const std::string& title, const std::string& description, const std::vector<std::pair<std::string, std::string>>& values, const std::string& settingsID, bool storeInSettings, const std::function<void()>& onChanged)
{
	Window* window = mWindow;

	std::string value = storeInSettings ? Settings::getInstance()->getString(settingsID) : SystemConf::getInstance()->get(settingsID);

	auto comp = std::make_shared<OptionListComponent<std::string>>(mWindow, title, false);
	comp->addRange(values, value);

	if (!description.empty())
		addWithDescription(title, description, comp);
	else 
		addWithLabel(title, comp);

	std::string localSettingsID = settingsID;
	bool localStoreInSettings = storeInSettings;

	addSaveFunc([comp, localStoreInSettings, localSettingsID, onChanged]
	{
		bool changed = localStoreInSettings ? Settings::getInstance()->setString(localSettingsID, comp->getSelected()) : SystemConf::getInstance()->set(localSettingsID, comp->getSelected());
		if (changed && onChanged != nullptr)
			onChanged();
	});

	return comp;
}

bool GuiSettings::checkNetwork()
{
	if (ApiSystem::getInstance()->getIpAddress() == "NOT CONNECTED")
	{
		mWindow->pushGui(new GuiMsgBox(mWindow, _("YOU ARE NOT CONNECTED TO A NETWORK"), _("OK"), nullptr));
		return false;
	}

	return true;
}

bool GuiSettings::onMouseClick(int button, bool pressed, int x, int y)
{
	if (pressed && button == 1 && !mMenu.isMouseOver())
	{
		close(); // (it keeps what was changed: this was losing it)
		return true;
	}

	return (button == 1);
}

// (the menus of Start and Select show the indicators of the system over the library)
bool GuiSettings::usesPageStyle() const
{
	return !mPlainPage && SwitchLayout::enabled();
}

void GuiSettings::renderPage(const Transform4x4f& parentTrans)
{
	Transform4x4f trans = parentTrans * getTransform();

	if (mPageStyle == nullptr)
		mPageStyle.reset(new SwitchStyle(mWindow));

	mPageStyle->setTitle(mTitleText);
	mPageStyle->renderFrame(trans);

	// the list takes the page; the buttons that the menu has are not there (the page closes with B)
	auto list = mMenu.getList();
	const Vector2f size((float)Renderer::getScreenWidth() - 2 * mPageStyle->margin, mPageStyle->bottom - mPageStyle->top);

	list->setMinRowHeight(mPageStyle->rowH);
	if (list->getSize() != size)
		list->setSize(size);
	if (list->getPosition().x() != mPageStyle->margin || list->getPosition().y() != mPageStyle->top)
		list->setPosition(mPageStyle->margin, mPageStyle->top);

	list->render(trans);

	mPageStyle->renderHelp(trans, collectPrompts());

	// (the indicators of the system go over it, as they do over the menu of the sections)
	if (ViewController::hasInstance())
		ViewController::get()->renderStatusBar(parentTrans, true);
}

void GuiSettings::render(const Transform4x4f& parentTrans)
{
	if (usesPageStyle())
	{
		renderPage(parentTrans);
		return;
	}

	GuiComponent::render(parentTrans);
	if (getTag() == "statusmenu" && ViewController::hasInstance())
		ViewController::get()->renderStatusBar(parentTrans);
}
