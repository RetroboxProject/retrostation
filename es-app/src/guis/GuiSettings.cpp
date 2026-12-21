#include "guis/GuiSettings.h"

#include "views/ViewController.h"
#include "views/MainTabs.h"
#include "Settings.h"
#include "SystemData.h"
#include "Window.h"
#include "LocaleES.h"
#include "SystemConf.h"
#include "guis/GuiTextEditPopup.h"
#include "guis/GuiTextEditPopupKeyboard.h"
#include "guis/GuiMsgBox.h"
#include "components/SwitchComponent.h"
#include "components/OptionListComponent.h"
#include "components/TextComponent.h"
#include <algorithm>
#include <cmath>

class MenuBackArrow : public TextComponent
{
public:
	MenuBackArrow(Window* window, const std::function<void()>& action)
		: TextComponent(window, "‹", ThemeData::getMenuTheme()->Title.font, ThemeData::getMenuTheme()->Text.color, ALIGN_CENTER), mAction(action)
	{
		setBackgroundColor(ThemeData::getMenuTheme()->Text.selectorColor & 0xFFFFFF30);
		setRenderBackground(true);
	}

	bool onMouseClick(int button, bool pressed, int, int) override
	{
		if (button == 1 && pressed)
		{
			if (mAction)
				mAction();
			return true;
		}
		return button == 1;
	}

private:
	std::function<void()> mAction;
};

static const int PAGE_SLIDE_TIME = 220; // ms that a page takes to come in

GuiSettings::GuiSettings(Window* window, const std::string& title, bool tabbedUI) : GuiSettings(window, title, "", nullptr, false, tabbedUI) { }

GuiSettings::GuiSettings(Window* window, 
	const std::string& title,
	const std::string& customButton,
	const std::function<void(GuiSettings*)>& func,
	bool animate,
	bool tabbedUI) : GuiComponent(window), mMenu(window, title, Font::get(FONT_SIZE_LARGE), "", tabbedUI)
{
	// Bound fullscreen pages; windowed menus keep their natural, narrower width.
	if (Renderer::ScreenSettings::fullScreenMenus())
		mMenu.setMaxHeight(Renderer::getScreenHeight() * 0.82f);
	addChild(&mMenu);
	if (Renderer::ScreenSettings::fullScreenMenus())
	{
		mBackButton = std::make_shared<MenuBackArrow>(window, [this] { closeAnimated(); });
		addChild(mBackButton.get());
	}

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
	mMenu.setPosition((Renderer::getScreenWidth() - mMenu.getSize().x()) / 2, (Renderer::getScreenHeight() - mMenu.getSize().y()) / 2);
}

void GuiSettings::update(int deltaTime)
{
	if (mClosing)
	{
		if (sectionTransitionStyle() == "instant" || mSlideIn >= PAGE_SLIDE_TIME)
		{
			delete this;
			return;
		}
		mSlideIn += deltaTime;
		return;
	}

	const float screenW = (float)Renderer::getScreenWidth();
	const float screenH = (float)Renderer::getScreenHeight();
	if (!mKeepMenuPosition)
		mMenu.setPosition((screenW - mMenu.getSize().x()) / 2.0f, (screenH - mMenu.getSize().y()) / 2.0f);
	if (mBackButton != nullptr)
	{
		mBackButton->setSize(screenW * 0.055f, screenH * 0.065f);
		mBackButton->setPosition(mMenu.getPosition().x() + screenW * 0.018f, mMenu.getPosition().y() + screenH * 0.008f);
	}

	if (mSlideIn < PAGE_SLIDE_TIME)
		mSlideIn += deltaTime;

	if (mPendingAnimation)
		mPendingAnimation = false;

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

void GuiSettings::closeAnimated()
{
	if (!Renderer::ScreenSettings::fullScreenMenus())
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
		closeAnimated();
		return true;
	}

	if(config->isMappedTo(mCloseButton, input) && input.value != 0)
	{
		// close everything
		closeAllMenus(mWindow);
		return true;
	}
	
	return GuiComponent::input(config, input);
}

HelpStyle GuiSettings::getHelpStyle()
{
	HelpStyle style = HelpStyle();

	if (ViewController::get()->getState().getSystem() != nullptr)
		style.applyTheme(ViewController::get()->getState().getSystem()->getTheme(), "system");

	if (ViewController::get()->getContextTab() != TAB_LIBRARY)
	{
		style.position = Vector2f(Renderer::getScreenWidth() * 0.012f, Renderer::getScreenHeight() * 0.975f);
		style.origin = Vector2f(0.0f, 0.0f);
	}

	return style;
}

std::vector<HelpPrompt> GuiSettings::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts = mMenu.getHelpPrompts();

	prompts.push_back(HelpPrompt(BUTTON_BACK, _("BACK"), [&] { closeAnimated(); }));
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
		closeAnimated(); // Keep settings changes and slide back to the previous page.
		return true;
	}

	return (button == 1);
}

// (the menus of Start and Select show the indicators of the system over the library)
void GuiSettings::render(const Transform4x4f& parentTrans)
{
	const bool animate = Renderer::ScreenSettings::fullScreenMenus() && sectionTransitionStyle() != "instant";

	// Auxiliary menus slide in as expanded windows, without covering the whole screen.
	Transform4x4f trans = parentTrans;
	if ((animate || mClosing) && mSlideIn < PAGE_SLIDE_TIME)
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
