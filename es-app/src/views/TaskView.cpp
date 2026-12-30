#include "views/TaskView.h"

#include "Log.h"
#include "LocaleES.h"
#include "ThemeData.h"
#include "UiMetrics.h"
#include "Window.h"
#include "components/ButtonComponent.h"
#include "components/MenuComponent.h"
#include "components/ScrollbarComponent.h"
#include "guis/GuiTextEditPopupKeyboard.h"
#include "renderers/Renderer.h"
#include "resources/Font.h"
#include "utils/FileSystemUtil.h"
#include "utils/Platform.h"
#include "utils/StringUtil.h"
#include "views/MainTabs.h"
#include "views/Palette.h"

#include <SDL_keyboard.h>
#include <SDL_keycode.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{
	// The least letters per row of the output box: the font shrinks to fit them, so what
	// installers print rarely wraps
	const int MIN_COLUMNS = 100;

	// Line height, relative to the font's
	const float LINE_SPACING = 1.1f;

	// How long the cursor shows, and then hides, in milliseconds
	const int BLINK_TIME = 500;

	// The font of the terminal
	std::string monospaceFont()
	{
		static const char* const candidates[] = {
			"/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
			"/usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf",
			"/usr/share/fonts/truetype/liberation2/LiberationMono-Regular.ttf",
			"/usr/share/fonts/truetype/noto/NotoSansMono-Regular.ttf",
			"/usr/share/fonts/truetype/ubuntu/UbuntuMono-R.ttf",
			"/usr/share/fonts/truetype/freefont/FreeMono.ttf",
			"/usr/share/fonts/dejavu-sans-mono-fonts/DejaVuSansMono.ttf",
			"/usr/share/fonts/TTF/DejaVuSansMono.ttf",
			"/system/fonts/DroidSansMono.ttf",
		};

		for (const char* path : candidates)
			if (Utils::FileSystem::exists(path))
				return path;

		return Font::getDefaultPath();
	}

	std::string withLabel(const std::string& text, const std::string& label)
	{
		return Utils::String::replace(text, "%s", label);
	}
}

// The output box: the terminal, and the lines above its screen when it is scrolled
class TaskOutputComponent : public GuiComponent
{
public:
	TaskOutputComponent(Window* window, const TaskTerminal& terminal)
		: GuiComponent(window), mTerminal(terminal), mScrollbar(window)
	{
		mScrollbar.loadFromMenuTheme();
		mScrollbar.setColor(withAlpha(Palette::CHALK, 0x70));
		addChild(&mScrollbar);
	}

	int columns() const { return mColumns; }
	int rows() const { return mRows; }

	// Rows that it is scrolled up from its end (0: following it)
	void scrollBy(int rows)
	{
		mScroll = std::max(0, std::min(mScroll + rows, above()));
		mDirty = true;
	}

	void scrollToEnd() { scrollBy(-mScroll); }

	int page() const { return std::max(mRows, 2) - 1; }

	// The output grew: what is being read stays where it is
	void changed()
	{
		const int lines = above();
		scrollBy(mScroll > 0 ? lines - mAbove : 0);
		mAbove = lines;
		mBlinkTime = 0;
	}

	// The cursor is there while there is a command
	void setCursorVisible(bool visible) { mCursorVisible = visible; }

	bool onMouseWheel(int delta) override
	{
		scrollBy(delta * 3);
		return true;
	}

	void onSizeChanged() override
	{
		GuiComponent::onSizeChanged();

		if (mSize.x() <= 0 || mSize.y() <= 0)
			return;

		auto menuTheme = ThemeData::getMenuTheme();
		const std::string path = monospaceFont();

		// the biggest font that still fits the least columns: measure one at a known size
		const int probe = 100;
		auto probeFont = Font::get(probe, path);
		const float advance = std::max(1.0f, probeFont->sizeText("MMMMMMMMMM").x() / 10.0f);

		const float inside = mSize.y() - 2.0f * padding();
		mScrollbar.setContainerBounds(Vector3f(padding(), padding(), 0), Vector2f(mSize.x() - 2.0f * padding(), inside));

		const float usable = mScrollbar.getPosition().x() - 2.0f * padding();
		float size = (float)probe * usable / ((float)(MIN_COLUMNS + 2) * advance);
		size = std::min(size, menuTheme->Text.font->getHeight() * 0.9f);
		size = std::max(size, 8.0f);

		mFont = Font::get((int)std::floor(size), path);
		mBoldFont = Font::get((int)std::floor(size), Font::boldOf(path));

		mCell = Vector2f(std::max(1.0f, mFont->sizeText("MMMMMMMMMM").x() / 10.0f), mFont->getHeight(LINE_SPACING));
		mColumns = std::max(MIN_COLUMNS, (int)(usable / mCell.x()));
		mRows = std::max(1, (int)(inside / mCell.y()));
		mDirty = true;
	}

	void update(int deltaTime) override
	{
		GuiComponent::update(deltaTime);
		mBlinkTime = (mBlinkTime + deltaTime) % (2 * BLINK_TIME);

		if (!mDirty || mFont == nullptr)
			return;

		mDirty = false;
		mFills.clear();
		mTexts.clear();
		for (int row = 0; row < mRows; row++)
			addLine(row);

		mScrollbar.setRange(0, (float)mTerminal.lineCount(), (float)mRows);
		mScrollbar.setScrollPosition((float)first());
	}

	void render(const Transform4x4f& parentTrans) override
	{
		Transform4x4f trans = parentTrans * getTransform();
		Renderer::setMatrix(trans);

		// (a line around it, over a dark page too)
		const float line = std::max(1.0f, std::round(uiLine() / 2.0f));
		drawPanel(0, 0, mSize.x(), mSize.y(), withAlpha(ThemeData::getMenuTheme()->Text.color, 0x70), uiRadius());
		drawPanel(line, line, mSize.x() - 2.0f * line, mSize.y() - 2.0f * line, Palette::NIGHT, uiRadius() - line);

		// (a letter that the font does not have comes from another one, which can be wider)
		Renderer::pushClipRect(Renderer::Rect((int)trans.translation().x(), (int)trans.translation().y(), (int)mSize.x(), (int)mSize.y()));
		for (const Fill& fill : mFills)
			Renderer::drawRect(fill.position.x(), fill.position.y(), fill.size.x(), fill.size.y(), fill.color);
		for (const Text& text : mTexts)
			text.font->renderTextCache(text.cache.get());
		renderCursor();
		GuiComponent::renderChildren(trans);
		Renderer::popClipRect();
	}

private:
	struct Fill
	{
		Vector2f position;
		Vector2f size;
		unsigned int color;
	};

	struct Text
	{
		std::shared_ptr<Font> font;
		std::unique_ptr<TextCache> cache;
	};

	float padding() const { return std::round(std::max(Renderer::getScreenWidth() * 0.009f, uiRadius() * 0.75f)); }

	// The lines above the ones that show when it is at its end, and the first one that shows
	int above() const { return std::max(0, (int)mTerminal.lineCount() - mRows); }
	int first() const { return above() - mScroll; }

	Vector2f cellPosition(int row, int column) const { return Vector2f(padding() + column * mCell.x(), padding() + row * mCell.y()); }
	float lineWidth() const { return std::max(1.0f, std::round(mCell.y() / 12.0f)); }

	// The cells of a line that look the same are drawn together
	void addLine(int row)
	{
		const TaskTerminal::Line line = mTerminal.line(first() + row);
		for (size_t start = 0, end = 0; start < line.size(); start = end)
		{
			const TaskTerminal::Cell& style = line[start];
			std::string text;
			for (; end < line.size() && line[end].sameStyle(style); end++)
				text += line[end].character == 0 ? " " : Utils::String::unicode2Chars(line[end].character);

			const Vector2f position = cellPosition(row, (int)start);
			const float width = (end - start) * mCell.x();
			if (style.background != 0)
				mFills.push_back({ position, Vector2f(width, mCell.y()), style.background });
			if (style.underline)
				mFills.push_back({ position + Vector2f(0, mCell.y() - lineWidth()), Vector2f(width, lineWidth()), style.color });
			if (style.strike)
				mFills.push_back({ position + Vector2f(0, std::round(mCell.y() / 2.0f)), Vector2f(width, lineWidth()), style.color });

			const auto& font = style.bold ? mBoldFont : mFont;
			mTexts.push_back({ font, std::unique_ptr<TextCache>(font->buildTextCache(text, position, style.color, 0, ALIGN_LEFT, LINE_SPACING, mCell.x())) });
		}
	}

	void renderCursor() const
	{
		const TaskTerminal::Cursor cursor = mTerminal.cursor();
		if (!mCursorVisible || !cursor.visible || (cursor.blinks && mBlinkTime >= BLINK_TIME))
			return;

		const int row = (int)cursor.line - first();
		if (row < 0 || row >= mRows)
			return;

		const float height = 2.0f * lineWidth();
		const Vector2f position = cellPosition(row, cursor.column);
		Renderer::drawRect(position.x(), position.y() + mCell.y() - height, mCell.x(), height, Palette::CHALK);
	}

	const TaskTerminal& mTerminal;
	ScrollbarComponent mScrollbar;
	std::shared_ptr<Font> mFont;
	std::shared_ptr<Font> mBoldFont;
	std::vector<Fill> mFills;
	std::vector<Text> mTexts;
	Vector2f mCell;
	int mColumns = MIN_COLUMNS;
	int mRows = 1;
	int mScroll = 0;
	int mAbove = 0;
	int mBlinkTime = 0;
	bool mCursorVisible = false;
	bool mDirty = true;
};

TaskView::TaskView(Window* window, const Options& options)
	: PageView(window, options.title.empty() ? _("UPDATES & DOWNLOADS") : options.title, Kind::SECTION), mOptions(options), mGrid(window, Vector2i(1, 3))
{
	auto theme = ThemeData::getMenuTheme();

	mPageHeader->setBack(nullptr); // (what is going on is not left half way)

	// (read from afar, and alone in the page: larger than the entries of a menu)
	const auto font = UiMetrics::inPixels(theme->Text.font->getPath(), theme->Text.font->getSize() * 1.35f);
	mMessage = std::make_shared<TextComponent>(window, "", font, theme->Text.color, ALIGN_CENTER);

	mOutput = std::make_shared<TaskOutputComponent>(window, mTerminal);

	mGrid.setEntry(mMessage, Vector2i(0, 0), false, false);
	mGrid.setEntry(mOutput, Vector2i(0, 1), false, true);

	addChild(&mGrid);

	// downloads and what was asked for before start by themselves, the rest ask first
	if (mOptions.download || mOptions.confirmed)
		start();
	else
		setPhase(Phase::Ask);
}

TaskView::~TaskView()
{
	// stops the command and everything it started (it waits for that)
	mProcess.reset();
}

std::string TaskView::message() const
{
	const std::string& label = mOptions.label;

	if (!mOptions.doing.empty())
		return mPhase == Phase::Failed ? mOptions.failed : mOptions.doing;

	if (mOptions.update)
	{
		switch (mPhase)
		{
		case Phase::Ask: return _("Update the system? Retrobox and the system's programs will be brought up to date.");
		case Phase::Running: return _("Updating the system...");
		case Phase::Failed: return _("Could not update the system");
		case Phase::Done: return _("The system is up to date. Restart to use what changed.");
		}
	}

	if (mOptions.download)
	{
		if (mPhase == Phase::Failed)
			return withLabel(_("Could not download %s"), label);

		return withLabel(_("Downloading %s..."), label);
	}

	if (mOptions.reinstall)
	{
		switch (mPhase)
		{
		case Phase::Ask: return withLabel(_("Install %s again? It will be updated."), label);
		case Phase::Running: return withLabel(_("Installing %s again..."), label);
		case Phase::Failed: return withLabel(_("Could not update %s"), label);
		case Phase::Done: return withLabel(_("%s is up to date"), label);
		}
	}

	switch (mPhase)
	{
	case Phase::Ask: return withLabel(_("%s is not installed. Install it now?"), label);
	case Phase::Running: return withLabel(_("Installing %s..."), label);
	case Phase::Failed: return withLabel(_("Could not install %s"), label);
	case Phase::Done: return withLabel(_("%s is installed"), label) + (mOptions.next.empty() ? "" : "\n" + mOptions.next);
	}

	return "";
}

void TaskView::setPhase(Phase phase)
{
	mPhase = phase;
	mMessage->setText(message());
	mOutput->setCursorVisible(phase == Phase::Running);

	// what the command asks for (a password) is typed
	if (takesKeys())
		SDL_StartTextInput();
	else
		SDL_StopTextInput();

	// the buttons of the step
	if (mButtonGrid != nullptr)
	{
		mGrid.removeEntry(mButtonGrid);
		mButtonGrid = nullptr;
	}

	std::vector<std::shared_ptr<ButtonComponent>> buttons;
	switch (phase)
	{
	case Phase::Ask:
		buttons.push_back(std::make_shared<ButtonComponent>(mWindow, _("YES"), _("YES"), [this] { start(); }));
		buttons.push_back(std::make_shared<ButtonComponent>(mWindow, _("NO"), _("NO"), [this] { finish(EXIT_DECLINED); }));
		break;

	case Phase::Failed:
		buttons.push_back(std::make_shared<ButtonComponent>(mWindow, _("OK"), _("OK"), [this] { finish(EXIT_FAILED); }));
		break;

	case Phase::Done:
		buttons.push_back(std::make_shared<ButtonComponent>(mWindow, _("OK"), _("OK"), [this] { finish(EXIT_INSTALLED); }));
		if (mOptions.update)
			buttons.push_back(std::make_shared<ButtonComponent>(mWindow, _("RESTART SYSTEM"), _("RESTART SYSTEM"), [] { Utils::Platform::quitES(Utils::Platform::QuitMode::REBOOT); }));
		if (mOptions.onNext)
			buttons.push_back(std::make_shared<ButtonComponent>(mWindow, mOptions.nextButton, mOptions.nextButton, [this] { mOptions.onNext(); finish(EXIT_INSTALLED); }));
		break;

	case Phase::Running:
		break;
	}

	if (!buttons.empty())
	{
		mButtonGrid = makeButtonGrid(mWindow, buttons);
		mGrid.setEntry(mButtonGrid, Vector2i(0, 2), true, false);
		mGrid.setCursorTo(mButtonGrid);
	}

	layout();
	updateHelpPrompts();
}

void TaskView::onSizeChanged()
{
	GuiComponent::onSizeChanged();
	layout();
}

// Between the lines of the page (see UiMetrics): the question takes it whole; once the command runs, the message and the
// buttons take what they need and the output the rest
void TaskView::layout()
{
	const float margin = UiMetrics::pageMargin();
	const float gap = std::round(UiMetrics::unit() * 0.02f);
	const float width = mSize.x() - 2.0f * margin;
	const float height = UiMetrics::pageBottom() - UiMetrics::pageTop() - gap;
	const bool showOutput = mPhase != Phase::Ask;

	// the message wraps to the width of the page
	mMessage->setHorizontalAlignment(showOutput ? ALIGN_LEFT : ALIGN_CENTER);
	mMessage->setSize(width, 0);
	const float messageHeight = mMessage->getSize().y() + gap;
	const float buttonsHeight = mButtonGrid != nullptr ? mButtonGrid->getSize().y() : 0.0f;
	const float freeHeight = height - buttonsHeight;

	mOutput->setVisible(showOutput);

	mGrid.setPosition(margin, UiMetrics::pageTop() + gap / 2.0f);
	mGrid.setSize(width, height);
	mGrid.setRowHeight(0, showOutput ? messageHeight : freeHeight, false);
	mGrid.setRowHeight(1, showOutput ? freeHeight - messageHeight : 0.0f, false);
	mGrid.setRowHeight(2, buttonsHeight, true);

	if (showOutput)
	{
		mTerminal.resize(mOutput->columns(), mOutput->rows());
		if (mProcess != nullptr)
			mProcess->resize(mOutput->columns(), mOutput->rows());
		mOutput->changed();
	}
}

void TaskView::start()
{
	setPhase(Phase::Running);

	mProcess.reset(new TaskProcess(mWindow,
		[this](const std::string& text) { onOutput(text); },
		[this](int status) { onExit(status); }));

	if (!mProcess->start(mOptions.command, mOptions.log, mTerminal.columns(), mTerminal.rows()))
	{
		mProcess.reset();
		fail(_("The installer could not be run."));
	}
}

void TaskView::onOutput(const std::string& text)
{
	mTerminal.feed(text);
	mOutput->changed();
}

// What a finished command means: done (to be confirmed), the end of a download, or a failure
void TaskView::onExit(int status)
{
	mProcess.reset();

	if (mOptions.cancellable && status == EXIT_DECLINED)
	{
		finish(EXIT_DECLINED);
		return;
	}

	if (status == 0 && !mOptions.check.empty() && !Utils::FileSystem::exists(mOptions.check))
	{
		fail(withLabel(_("The installer finished, but %s is not there."), mOptions.check));
		return;
	}

	if (status != 0)
	{
		fail(Utils::String::replace(_("The installer ended with status %s."), "%s", std::to_string(status)));
		return;
	}

	if (mOptions.download || !mOptions.doing.empty())
	{
		finish(EXIT_INSTALLED);
		return;
	}

	setPhase(Phase::Done);
}

void TaskView::fail(const std::string& line)
{
	// (out of whatever a program that was cut short left it in)
	mTerminal.feed("\x1b[?1047l\x1b[!p\r\n" + line + "\r\n" + (mOptions.log.empty() ? "" : withLabel(_("Log: %s"), mOptions.log) + "\r\n"));
	mOutput->changed();
	setPhase(Phase::Failed);
}

// Leaves the screen: the command (if it still runs) is stopped, then whoever asked is told
void TaskView::finish(int status)
{
	if (mClosing)
		return;

	mClosing = true;

	auto onClose = mOptions.onClose;
	mProcess.reset();
	SDL_StopTextInput();

	if (onClose)
		onClose(status);
}

int TaskView::quitStatus() const
{
	switch (mPhase)
	{
	case Phase::Done: return EXIT_INSTALLED;
	case Phase::Ask: return EXIT_DECLINED;
	default: return EXIT_FAILED;
	}
}

// Back says no to the question and cancels a download
void TaskView::back()
{
	if (mPhase == Phase::Ask || canCancel())
		finish(EXIT_DECLINED);
}

// The command reads what is typed
bool TaskView::takesKeys() const
{
#ifdef __ANDROID__
	return false; // (it installs an app: there is nobody to type for, and the keyboard would come up)
#else
	return mPhase == Phase::Running;
#endif
}

// A line for the command, typed on the on-screen keyboard (a password, an answer)
void TaskView::typeLine()
{
	if (!takesKeys() || mProcess == nullptr)
		return;

	mWindow->pushGui(new GuiTextEditPopupKeyboard(mWindow, _("TYPE FOR THE INSTALLER"), "",
		[this](const std::string& line)
		{
			if (mProcess != nullptr)
				mProcess->write(line + "\r");
		}, false));
}

void TaskView::textInput(const char* text)
{
	if (!takesKeys() || mProcess == nullptr || text == nullptr)
		return;

	const int modifiers = SDL_GetModState();
	if (strcmp(text, "\b") == 0)
		mTerminal.key(SDLK_BACKSPACE, modifiers);
	else if ((modifiers & KMOD_LALT) == 0) // (with it, it is a key: see input)
		mProcess->write(text);
	mOutput->scrollToEnd();
}

bool TaskView::input(InputConfig* config, Input input)
{
	const bool pressed = input.value != 0;

	// the keyboard goes to the command, as in a terminal: the keys of the frontend's own mapping are not for it now
	if (takesKeys() && mProcess != nullptr && config->getDeviceId() == DEVICE_KEYBOARD && input.type == TYPE_KEY)
	{
		const int modifiers = SDL_GetModState();
		if (!pressed || input.id == SDLK_BACKSPACE) // (this one comes as text, which repeats it)
			return true;

		if ((modifiers & KMOD_SHIFT) && (input.id == SDLK_PAGEUP || input.id == SDLK_PAGEDOWN))
			mOutput->scrollBy(input.id == SDLK_PAGEUP ? mOutput->page() : -mOutput->page());
		else if (input.id == SDLK_ESCAPE && canCancel())
			back();
		else if (mTerminal.key(input.id, modifiers))
			mOutput->scrollToEnd();
		return true;
	}

	if (pressed)
	{
		if (config->isMappedLike("up", input))
		{
			mOutput->scrollBy(1);
			return true;
		}

		if (config->isMappedLike("down", input))
		{
			mOutput->scrollBy(-1);
			return true;
		}

		if (config->isMappedTo("pageup", input))
		{
			mOutput->scrollBy(mOutput->page());
			return true;
		}

		if (config->isMappedTo("pagedown", input))
		{
			mOutput->scrollBy(-mOutput->page());
			return true;
		}

		if (config->isMappedTo("x", input) && takesKeys())
		{
			typeLine();
			return true;
		}
	}

	return PageView::input(config, input);
}

std::vector<HelpPrompt> TaskView::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;

	if (mPhase != Phase::Ask)
		prompts.push_back(HelpPrompt("up/down", _("SCROLL")));

	if (takesKeys())
		prompts.push_back(HelpPrompt("x", _("TYPE")));
	else if (mPhase != Phase::Running)
		prompts.push_back(HelpPrompt(BUTTON_OK, _("SELECT")));

	if (mPhase == Phase::Ask || canCancel())
		prompts.push_back(HelpPrompt(BUTTON_BACK, mPhase == Phase::Ask ? _("BACK") : _("CANCEL")));

	return prompts;
}
