#include "guis/GuiSwitchLayout.h"

#include "guis/GuiSettings.h"
#include "components/TextComponent.h"
#include "renderers/Renderer.h"
#include "views/MainTabs.h"
#include "ThemeData.h"
#include "Settings.h"
#include "Window.h"
#include "UiMetrics.h"
#include "LocaleES.h"

namespace
{
	// The sections whose settings are only shown by highlighting them: the ones that build a plain list of settings and
	// do nothing else (the network ones scan, the others are actions)
	bool isPreviewable(const std::string& icon, bool arrow)
	{
		return arrow && (icon == "iconUI" || icon == "iconSound" || icon == "iconAdvanced" || icon == "iconSystem" || icon == "iconGames");
	}

	const int PREVIEW_DELAY = 140; // ms to wait for the cursor to stop before building what it is over
}

bool SwitchLayout::enabled()
{
	return Settings::getInstance()->getBool("SwitchMenus");
}

SwitchLayout::Capture::Capture(SwitchLayout* layout, bool everything) : mLayout(layout)
{
	mPrevious = layout->mWindow->getPushCapture();
	mPreviousEverything = layout->mCapturingEverything;

	layout->mCapturingEverything = everything;
	layout->mWindow->setPushCapture([layout](GuiComponent* gui) { return layout->capture(gui); });
}

SwitchLayout::Capture::~Capture()
{
	mLayout->mWindow->setPushCapture(mPrevious);
	mLayout->mCapturingEverything = mPreviousEverything;
}

SwitchLayout::SwitchLayout(Window* window, GuiComponent* owner)
	: mWindow(window), mOwner(owner), mTouched(false), mFocusPane(false), mCapturingEverything(false), mShown(-1), mWanted(0), mWaited(0)
{
	const float w = (float)Renderer::getScreenWidth();
	const float h = (float)Renderer::getScreenHeight();

	mLeftW = std::round(w * 0.34f);
	mTop = std::round(h * 0.13f);
	mBottom = std::round(h * 0.12f); // (the help of the buttons goes there)
	mPaneX = mLeftW + std::round(w * 0.03f);
	mPaneW = w - mPaneX - std::round(w * 0.04f);

	mNav = std::make_shared<ComponentList>(window);
	mNav->setCursorChangedCallback([this](CursorState) { mWanted = mNav->getCursorId(); mWaited = 0; });
}

SwitchLayout::~SwitchLayout()
{
	closePanes();

	for (auto gui : mDiscard)
		delete gui;
}

void SwitchLayout::addEntry(const std::string& name, bool arrow, const std::function<void()>& func, const std::string& iconName)
{
	Entry entry;
	entry.name = name;
	entry.func = func;
	entry.preview = isPreviewable(iconName, arrow);
	mEntries.push_back(entry);

	auto theme = ThemeData::getMenuTheme();

	auto text = std::make_shared<TextComponent>(mWindow, name, theme->Text.font, theme->Text.color);
	text->setVerticalAlignment(ALIGN_CENTER);
	if (EsLocale::isRTL())
		text->setHorizontalAlignment(ALIGN_RIGHT);

	ComponentListRow row;
	row.addElement(text, true);
	mNav->addRow(row, false, false);
}

void SwitchLayout::setFooter(const std::string& text)
{
	auto theme = ThemeData::getMenuTheme();

	mFooter = std::make_shared<TextComponent>(mWindow, text, theme->Footer.font, faintText(0x80));
	mFooter->setHorizontalAlignment(ALIGN_LEFT);
}

void SwitchLayout::finish()
{
	const float h = (float)Renderer::getScreenHeight();
	const float margin = std::round(Renderer::getScreenWidth() * 0.03f);

	mNav->setPosition(margin, mTop);
	mNav->setSize(mLeftW - 2 * margin, h - mTop - mBottom);
	if (mFooter != nullptr)
	{
		mFooter->setSize(mLeftW - 2 * margin, mFooter->getFont()->getHeight());
		mFooter->setPosition(margin, h - mBottom * 0.6f);
	}

	mNav->onFocusGained();

	mWanted = 0;
	showSection(0);
}

std::shared_ptr<ComponentList> SwitchLayout::paneList() const
{
	if (mPanes.empty())
		return nullptr;

	return mPanes.back()->getMenu().getList();
}

bool SwitchLayout::capture(GuiComponent* gui)
{
	GuiSettings* settings = dynamic_cast<GuiSettings*>(gui);
	if (settings == nullptr)
	{
		// (what is not a list of settings, as a question, is not for the panel: when only looking, it is not wanted at all.
		// It is deleted later, as who pushed it may still use it)
		if (!mCapturingEverything)
			return false;

		mDiscard.push_back(gui);
		return true;
	}

	mPanes.push_back(settings);
	settings->onShow();

	placePane();
	focusPane(mFocusPane);
	return true;
}

void SwitchLayout::placePane()
{
	auto list = paneList();
	if (list == nullptr)
		return;

	const float h = (float)Renderer::getScreenHeight();
	const Vector2f size(mPaneW, h - mTop - mBottom);

	// (the menu of the settings lays its list out again when it changes, so this is also done on each frame)
	if (list->getSize() != size)
		list->setSize(size);

	if (list->getPosition().x() != mPaneX || list->getPosition().y() != mTop)
		list->setPosition(mPaneX, mTop);
}

void SwitchLayout::focusPane(bool pane)
{
	mFocusPane = pane;

	auto list = paneList();

	if (pane && list != nullptr)
	{
		mNav->onFocusLost();
		list->onFocusGained();
	}
	else
	{
		if (list != nullptr)
			list->onFocusLost();

		mNav->onFocusGained();
	}

	mOwner->updateHelpPrompts();
}

void SwitchLayout::closePanes()
{
	while (!mPanes.empty())
		popPane();

	mTouched = false;
}

// What was not touched is thrown away as it was shown (nothing to save, and nothing that follows from a change);
// what was is closed as the menus are, with B
void SwitchLayout::popPane()
{
	GuiSettings* settings = mPanes.back();
	mPanes.pop_back();

	if (mTouched)
		settings->close();
	else
	{
		settings->setSave(false);
		delete settings;
	}
}

void SwitchLayout::showSection(int index)
{
	closePanes();
	mFocusPane = false;
	mShown = index;

	if (index < 0 || index >= (int)mEntries.size() || !mEntries[index].preview)
		return;

	Capture capture(this, true);
	mEntries[index].func();
}

bool SwitchLayout::input(InputConfig* config, Input input)
{
	if (mFocusPane)
	{
		if (config->isMappedTo(BUTTON_BACK, input))
		{
			if (input.value == 0)
				return true;

			if (mPanes.size() > 1)
			{
				popPane();
				focusPane(true);
			}
			else
			{
				// back to the sections, with what was changed saved and the section shown again as it is now
				const int shown = mShown;
				closePanes();
				showSection(shown);
				focusPane(false);
			}

			return true;
		}

		if (config->isMappedTo("start", input))
			return false;

		auto list = paneList();
		if (list == nullptr)
		{
			focusPane(false);
			return true;
		}

		mTouched = true;

		// (the pages that the section opens are taken too, but not the questions or the lists to choose from, which go over everything)
		Capture capture(this, false);
		return list->input(config, input);
	}

	if (input.value != 0 && (config->isMappedTo(BUTTON_OK, input) || config->isMappedLike("right", input)))
	{
		const int index = mNav->getCursorId();

		if (index >= 0 && index < (int)mEntries.size())
		{
			if (mEntries[index].preview)
			{
				if (mShown != index)
					showSection(index);

				if (paneList() != nullptr)
					focusPane(true);
			}
			else if (config->isMappedTo(BUTTON_OK, input) && mEntries[index].func != nullptr)
				mEntries[index].func();
		}

		return true;
	}

	if (config->isMappedTo(BUTTON_BACK, input) || config->isMappedTo("start", input))
		return false;

	return mNav->input(config, input);
}

void SwitchLayout::update(int deltaTime)
{
	for (auto gui : mDiscard)
		delete gui;

	mDiscard.clear();

	// the section is built when the cursor stops, not on each entry it goes through
	if (mWanted != mShown && !mFocusPane)
	{
		mWaited += deltaTime;
		if (mWaited >= PREVIEW_DELAY)
			showSection(mWanted);
	}

	mNav->update(deltaTime);

	if (!mPanes.empty())
	{
		Capture capture(this, false);
		mPanes.back()->update(deltaTime);
	}
}

void SwitchLayout::render(const Transform4x4f& trans)
{
	const float w = (float)Renderer::getScreenWidth();
	const float h = (float)Renderer::getScreenHeight();

	Renderer::setMatrix(trans);

	// the panel of the menus of the theme (the plain white of a theme that has none counts as dark, as it does everywhere)
	Renderer::drawRect(0, 0, w, h, menuPanelColor() | 0xFF);
	Renderer::drawRect(mLeftW, mTop * 0.5f, std::max(1.0f, std::round(h * 0.002f)), h - mTop * 0.5f - mBottom * 0.5f, faintText(0x40));

	mNav->render(trans);

	if (mFooter != nullptr)
		mFooter->render(trans);

	if (!mPanes.empty())
	{
		placePane();
		paneList()->render(trans);
	}
}

std::vector<HelpPrompt> SwitchLayout::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;

	if (mFocusPane && paneList() != nullptr)
	{
		prompts = paneList()->getHelpPrompts();
		prompts.push_back(HelpPrompt(BUTTON_BACK, _("BACK")));
	}
	else
	{
		prompts.push_back(HelpPrompt("up/down", _("CHOOSE")));
		prompts.push_back(HelpPrompt(BUTTON_OK, _("SELECT")));
		prompts.push_back(HelpPrompt("start", _("CLOSE")));
	}

	return prompts;
}
