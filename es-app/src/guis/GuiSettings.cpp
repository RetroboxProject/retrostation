#include "guis/GuiSettings.h"
#include "guis/GuiFileBrowser.h"

#include "views/ViewController.h"
#include "Settings.h"
#include "SystemData.h"
#include "Window.h"
#include "LocaleES.h"
#include "SystemConf.h"
#include "guis/GuiTextEditPopup.h"
#include "guis/GuiTextEditPopupKeyboard.h"
#include "guis/GuiMsgBox.h"
#include "components/RoundButton.h"
#include "components/SwitchComponent.h"
#include "components/OptionListComponent.h"
#include "components/TextComponent.h"
#include <algorithm>
#include <cmath>

static const int PAGE_SLIDE_TIME = 220; // ms that a page takes to come in

GuiSettings::GuiSettings(Window* window, const std::string& title, bool tabbedUI) : GuiSettings(window, title, "", nullptr, false, tabbedUI) { }

GuiSettings::GuiSettings(Window* window, 
	const std::string& title,
	const std::string& customButton,
	const std::function<void(GuiSettings*)>& func,
	bool popup,
	bool tabbedUI) : GuiComponent(window), mMenu(window, title, Font::get(FONT_SIZE_LARGE), "", tabbedUI)
{
	if (popup)
		mMenu.setPageStyle(false);

	addChild(&mMenu);
	if (mMenu.isPageStyle())
		mMenu.setBackButton(std::make_shared<RoundButton>(window, ":/icons/arrow-left-line.svg", [this] { goBack(); }));

	if (tabbedUI)
		mMenu.setOnTabIndexChanged([this] { OnTabChanged(mMenu.getTabIndex()); });

	if (!customButton.empty() && func != nullptr && customButton != "-----")
		mMenu.addButton(customButton, customButton, [this, func] { func(this); });

	if (customButton != "-----")
		addBackButton();

	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());
	
	mMenu.setPosition((Renderer::getScreenWidth() - mMenu.getSize().x()) / 2, (Renderer::getScreenHeight() - mMenu.getSize().y()) / 2);
}

void GuiSettings::addBackButton()
{
	if (!mMenu.isPageStyle())
		mMenu.addButton(_("BACK"), _("go back"), [this] { goBack(); });
}

void GuiSettings::update(int deltaTime)
{
	if (mClosing)
	{
		// (gone as soon as it is out: drawn once more it would be back in its place)
		mSlideIn += deltaTime;
		if (sectionTransitionStyle() == "instant" || mSlideIn >= PAGE_SLIDE_TIME)
			delete this;
		return;
	}

	const float screenW = (float)Renderer::getScreenWidth();
	const float screenH = (float)Renderer::getScreenHeight();
	if (!mKeepMenuPosition)
		mMenu.setPosition((screenW - mMenu.getSize().x()) / 2.0f, (screenH - mMenu.getSize().y()) / 2.0f);

	if (mSlideIn < PAGE_SLIDE_TIME)
		mSlideIn += deltaTime;

	GuiComponent::update(deltaTime);
}

// (a page that something is put over does not wait half way for it to go)
void GuiSettings::topWindow(bool isTop)
{
	if (!isTop && !mClosing)
		mSlideIn = PAGE_SLIDE_TIME;

	GuiComponent::topWindow(isTop);
}

bool GuiSettings::isArriving() const
{
	return mMenu.isPageStyle() && !mClosing && mSlideIn < PAGE_SLIDE_TIME && sectionTransitionStyle() != "instant";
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
	
}

const char* GuiSettings::closeButton()
{
	return ViewController::inMenu() ? BUTTON_MENU : BUTTON_OPTIONS;
}

void GuiSettings::closeAll(Window* window)
{
	while (window->peekGui() && window->peekGui() != ViewController::get())
	{
		if (GuiSettings* settings = dynamic_cast<GuiSettings*>(window->peekGui()))
		{
			if (settings->isFirstScreen())
				return;
			settings->close();
		}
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

void GuiSettings::closeAnimated()
{
	if (!mMenu.isPageStyle())
	{
		close();
		return;
	}

	if (mClosing)
		return;

	save();
	if (mOnFinalizeFunc != nullptr)
		mOnFinalizeFunc();

	mClosing = true;
	mSlideIn = 0;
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
	if (mClosing)
		return true;

	if(config->isMappedTo(BUTTON_BACK, input) && input.value != 0)
	{
		goBack();
		return true;
	}

	if(config->isMappedTo(closeButton(), input) && input.value != 0)
	{
		// close everything
		ViewController::closeMenus(mWindow);
		return true;
	}
	
	return GuiComponent::input(config, input);
}

std::vector<HelpPrompt> GuiSettings::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts = mMenu.getHelpPrompts();

	prompts.push_back(HelpPrompt(BUTTON_BACK, _("BACK")));
	prompts.push_back(HelpPrompt(closeButton(), _("CLOSE")));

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

std::shared_ptr<SwitchComponent> GuiSettings::addSwitch(const std::string& title, const std::string& description, const std::string& settingsID, bool storeInSettings, const std::function<void()>& onChanged, const std::string& iconName)
{
	Window* window = mWindow;

	bool value = storeInSettings ? Settings::getInstance()->getBool(settingsID) : SystemConf::getInstance()->getBool(settingsID);

	auto comp = std::make_shared<SwitchComponent>(mWindow);
	comp->setState(value);

	if (!description.empty())
		addWithDescription(title, description, comp, nullptr, iconName, false, true);
	else 
		addWithLabel(title, comp, false, nullptr, iconName);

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

std::shared_ptr<OptionListComponent<std::string>> GuiSettings::addOptionList(const std::string& title, const std::string& description, const std::vector<std::pair<std::string, std::string>>& values, const std::string& settingsID, bool storeInSettings, const std::function<void()>& onChanged, const std::string& iconName)
{
	Window* window = mWindow;

	std::string value = storeInSettings ? Settings::getInstance()->getString(settingsID) : SystemConf::getInstance()->get(settingsID);

	auto comp = std::make_shared<OptionListComponent<std::string>>(mWindow, title, false);
	comp->addRange(values, value);

	if (!description.empty())
		addWithDescription(title, description, comp, nullptr, iconName, false, true);
	else 
		addWithLabel(title, comp, false, nullptr, iconName);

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

// (a page that is going away takes nothing, as with the buttons)
bool GuiSettings::hitTest(int x, int y, Transform4x4f& parentTransform, std::vector<GuiComponent*>* pResult)
{
	return mClosing || GuiComponent::hitTest(x, y, parentTransform, pResult);
}

bool GuiSettings::onMouseClick(int button, bool pressed, int x, int y)
{
	if (pressed && button == 1 && !mMenu.isMouseOver())
	{
		goBack(); // Keep settings changes and slide back to the previous page.
		return true;
	}

	return (button == 1);
}

// (the main menu and the options show the indicators of the system over the library)
void GuiSettings::render(const Transform4x4f& parentTrans)
{
	// Each page slides in over the one that it comes from
	Transform4x4f trans = parentTrans;
	if (isArriving() || (mMenu.isPageStyle() && mClosing))
	{
		const float t = std::min(1.0f, (float)mSlideIn / PAGE_SLIDE_TIME);
		const float eased = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
		const float offset = mClosing ? eased : 1.0f - eased;
		trans.translate(Vector3f(std::round(offset * (float)Renderer::getScreenWidth()), 0, 0));
	}

	GuiComponent::render(trans);

	if (getTag() == "statusmenu" && ViewController::hasInstance())
		ViewController::get()->renderStatusBar(parentTrans);
}
