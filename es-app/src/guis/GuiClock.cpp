#include "guis/GuiClock.h"

#include "InputConfig.h"
#include "LocaleES.h"
#include "Settings.h"
#include "Sound.h"
#include "ThemeData.h"
#include "UiMetrics.h"
#include "Window.h"
#include "guis/GuiTextEditPopup.h"
#include "guis/GuiTextEditPopupKeyboard.h"
#include "utils/StringUtil.h"
#include "views/MainTabs.h"

#include <algorithm>
#include <cmath>
#include <ctime>

GuiClock::GuiClock(Window* window, const std::function<void(const std::string&)>& onPick)
	: GuiComponent(window), mOf12(Settings::ClockMode12()), mOnPick(onPick), mTitle(window), mColon(window),
	mAccept(window, _("OK"), _("OK"), [this] { accept(); })
{
	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());

	const time_t now = time(nullptr);
	const tm local = *localtime(&now);
	mTime[HOURS] = local.tm_hour;
	mTime[MINUTES] = local.tm_min;
	mTime[SECONDS] = std::min(local.tm_sec, 59);

	// from the top: the title, an arrow, the figures, the other arrow and the button
	const auto theme = ThemeData::getMenuTheme();
	const float gap = std::round(mSize.y() * 0.025f);
	const float arrow = UiMetrics::backButtonSide();
	const auto font = UiMetrics::inPixels(Font::getDefaultPath(), std::round(mSize.y() * 0.1f));
	const float figures = std::round(font->getHeight());
	const float title = std::round(theme->Title.font->getHeight() * 1.4f);
	const int parts = mOf12 ? 4 : 3;
	const float column = std::round(font->sizeText("00").x() * 1.7f);

	mW = parts * column + 4.0f * gap;
	mH = title + 2.0f * arrow + figures + mAccept.getSize().y() + 6.0f * gap;
	mX = std::round((mSize.x() - mW) / 2.0f);
	mY = std::round((mSize.y() - mH) / 2.0f);

	mTitle.setFont(theme->Title.font);
	mTitle.setText(_("TIME"));
	mTitle.setPosition(mX, mY + gap * 0.5f);
	mTitle.setSize(mW, title);
	mColon.setFont(font);
	mColon.setText(":");
	mColon.setSize(gap * 2.0f, figures);

	const float top = mY + title + gap;
	mColumns.resize(parts);
	for (int i = 0; i < parts; i++)
	{
		Column& it = mColumns[i];
		const float x = mX + 2.0f * gap + i * column;
		const float center = std::round(x + (column - arrow) / 2.0f);

		it.up = std::unique_ptr<RoundButton>(new RoundButton(window, ":/icons/arrow-up-s-fill.svg", [this, i] { select(i); change(i, 1); }));
		it.up->setPosition(center, top);
		it.down = std::unique_ptr<RoundButton>(new RoundButton(window, ":/icons/arrow-down-s-fill.svg", [this, i] { select(i); change(i, -1); }));
		it.down->setPosition(center, top + arrow + figures + 2.0f * gap);
		for (auto button : { it.up.get(), it.down.get() })
		{
			button->setSize(arrow, arrow);
			addChild(button);
		}

		it.text = std::unique_ptr<TextComponent>(new TextComponent(window));
		it.text->setFont(font);
		it.text->setPosition(x, top + arrow + gap);
		it.text->setSize(column, figures);
		addChild(it.text.get());
	}
	addChild(&mTitle);

	std::vector<TextComponent*> texts = { &mTitle, &mColon };
	for (Column& it : mColumns)
		texts.push_back(it.text.get());
	for (TextComponent* text : texts)
	{
		text->setColor(theme->Text.color);
		text->setHorizontalAlignment(ALIGN_CENTER);
		text->setVerticalAlignment(ALIGN_CENTER);
	}

	mAccept.setPosition(std::round(mX + (mW - mAccept.getSize().x()) / 2.0f), mY + mH - mAccept.getSize().y() - gap);
	addChild(&mAccept);
}

int GuiClock::shown(int part) const
{
	if (part != HOURS || !mOf12)
		return mTime[part];

	return mTime[HOURS] % 12 == 0 ? 12 : mTime[HOURS] % 12;
}

void GuiClock::set(int part, int value)
{
	value = std::min(std::max(value, 0), highest(part));
	mTime[part] = part == HOURS && mOf12 ? value % 12 + (mTime[HOURS] >= 12 ? 12 : 0) : value;
}

void GuiClock::select(int part)
{
	mPart = part;
	mWritten = 0;
}

void GuiClock::change(int part, int step)
{
	mWritten = 0;
	if (part == HALF)
		mTime[HOURS] = (mTime[HOURS] + 12) % 24;
	else
	{
		const int count = part == HOURS ? 24 : 60;
		mTime[part] = (mTime[part] + step + count) % count;
	}
	Sound::navigation(Sound::Nav::Scroll);
}

// A figure of the keyboard: after the one that was written before, if there is no such time it is the first of another. When there
// is no room for more, on to the next part
void GuiClock::writeFigure(int figure)
{
	if (mPart == HALF)
		return;

	int value = mWritten > 0 ? shown(mPart) % 10 * 10 + figure : figure;
	mWritten++;
	if (value > highest(mPart))
	{
		value = figure;
		mWritten = 1;
	}
	set(mPart, value);

	if ((mWritten == 2 || value * 10 > highest(mPart)) && mPart < SECONDS)
		select(mPart + 1);
	else if (mWritten == 2)
		mWritten = 0;
	Sound::navigation(Sound::Nav::Scroll);
}

void GuiClock::askFigures()
{
	if (mPart == HALF)
		return;

	const std::string title = mPart == HOURS ? _("HOURS") : mPart == MINUTES ? _("MINUTES") : _("SECONDS");
	const std::string value = Utils::String::format("%02d", shown(mPart));
	auto write = [this, part = mPart](const std::string& text)
	{
		// (what is not a number changes nothing)
		if (!text.empty() && text.size() < 4 && std::all_of(text.cbegin(), text.cend(), ::isdigit))
			set(part, Utils::String::toInteger(text));
	};

	if (Settings::getInstance()->getBool("UseOSK"))
		mWindow->pushGui(new GuiTextEditPopupKeyboard(mWindow, title, value, write, false));
	else
		mWindow->pushGui(new GuiTextEditPopup(mWindow, title, value, write, false));
}

bool GuiClock::accept()
{
	const std::string chosen = Utils::String::format("%02d:%02d:%02d", mTime[HOURS], mTime[MINUTES], mTime[SECONDS]);
	const auto callback = mOnPick;
	delete this;
	callback(chosen);
	return true;
}

bool GuiClock::input(InputConfig* config, Input input)
{
	const int dx = config->isMappedLike("right", input) ? 1 : config->isMappedLike("left", input) ? -1 : 0;
	const int dy = config->isMappedLike("up", input) ? 1 : config->isMappedLike("down", input) ? -1 : 0;

	if (input.value == 0)
	{
		if (dx != 0 || dy != 0)
			mHeld.release();
		return true;
	}

	mHeld.release();

	if (config->getDeviceId() == DEVICE_KEYBOARD && input.id >= SDLK_0 && input.id <= SDLK_9)
		writeFigure(input.id - SDLK_0);
	else if (config->getDeviceId() == DEVICE_KEYBOARD && input.id >= SDLK_KP_1 && input.id <= SDLK_KP_0) // (the 0 is after the 9)
		writeFigure((input.id - SDLK_KP_1 + 1) % 10);
	else if (dy != 0)
	{
		mHeld.press(0, dy);
		change(mPart, dy);
	}
	else if (dx != 0)
	{
		const int parts = (int)mColumns.size();
		select((mPart + dx + parts) % parts);
		Sound::navigation(Sound::Nav::Scroll);
	}
	else if (config->isMappedTo(BUTTON_OK, input))
		accept();
	else if (config->isMappedTo("y", input))
		askFigures();
	else if (config->isMappedTo(BUTTON_BACK, input))
		delete this;

	return true;
}

bool GuiClock::onMouseClick(int button, bool pressed, int x, int y)
{
	if (button != 1)
		return false;
	if (!pressed)
		return true;

	// (out of the window it closes, as the menus do)
	if (x < mX || x >= mX + mW || y < mY || y >= mY + mH)
	{
		delete this;
		return true;
	}

	for (int i = 0; i < (int)mColumns.size(); i++)
	{
		const Vector3f at = mColumns[i].text->getPosition();
		const Vector2f size = mColumns[i].text->getSize();
		if (x < at.x() || x >= at.x() + size.x() || y < at.y() || y >= at.y() + size.y())
			continue;

		if (i == HALF)
			change(HALF, 1);
		else if (i == mPart)
			askFigures();
		select(i);
		break;
	}
	return true;
}

void GuiClock::update(int deltaTime)
{
	GuiComponent::update(deltaTime);
	mHeld.update(deltaTime, mWindow->peekGui() == this, [this](int, int dy) { change(mPart, dy); });
}

void GuiClock::render(const Transform4x4f& parentTrans)
{
	const Transform4x4f trans = parentTrans * getTransform();
	const float radius = uiRadius();

	Renderer::setMatrix(trans);
	Renderer::drawRect(0.0f, 0.0f, mSize.x(), mSize.y(), 0x000000A0); // what is behind goes dark
	drawRaised(mWindow, trans, mX, mY, mW, mH, menuPanelColor(), radius);

	const Vector3f at = mColumns[mPart].text->getPosition();
	const Vector2f size = mColumns[mPart].text->getSize();
	const float margin = std::round(size.x() * 0.13f);
	Renderer::setMatrix(trans);
	drawPanel(at.x() + margin, at.y(), size.x() - 2.0f * margin, size.y(), faintText(0x28), radius);
	drawOutline(at.x() + margin, at.y(), size.x() - 2.0f * margin, size.y(), ThemeData::getMenuTheme()->Text.color, uiLine(), radius);

	for (int i = 0; i < (int)mColumns.size(); i++)
		mColumns[i].text->setText(i == HALF ? (mTime[HOURS] < 12 ? "AM" : "PM") : Utils::String::format("%02d", shown(i)));
	renderChildren(trans);

	for (int i = MINUTES; i <= SECONDS; i++)
	{
		const Vector3f next = mColumns[i].text->getPosition();
		mColon.setPosition(next.x() - mColon.getSize().x() / 2.0f, next.y());
		mColon.render(trans);
	}

	mWindow->renderHelpPromptsEarly(parentTrans); // (over a page there is none)
}

std::vector<HelpPrompt> GuiClock::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;
	prompts.push_back(HelpPrompt("up/down", _("CHANGE")));
	prompts.push_back(HelpPrompt("left/right", _("CHOOSE")));
	prompts.push_back(HelpPrompt(BUTTON_OK, _("OK")));
	if (mPart != HALF)
		prompts.push_back(HelpPrompt("y", _("TYPE")));
	prompts.push_back(HelpPrompt(BUTTON_BACK, _("CLOSE")));
	return prompts;
}
