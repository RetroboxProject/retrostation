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

namespace
{
	// The least letters per row of the output box: the font shrinks to fit them, so what
	// installers print rarely wraps
	const size_t MIN_COLUMNS = 100;

	// Line height, relative to the font's
	const float LINE_SPACING = 1.1f;

	// The output of a task is plain text: a fixed-width font keeps its columns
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

// The output box: the last rows of the scrollback, or the ones above them when scrolled
class TaskOutputComponent : public GuiComponent
{
public:
	TaskOutputComponent(Window* window, const TaskTerminal& terminal)
		: GuiComponent(window), mTerminal(terminal), mText(window), mScrollbar(window)
	{
		mText.setHorizontalAlignment(ALIGN_LEFT);
		mText.setVerticalAlignment(ALIGN_TOP);
		mText.setLineSpacing(LINE_SPACING);
		mText.setUppercase(false);
		mText.setColor(Palette::CHALK);
		mText.setSize(0, 0); // (as large as the text is: the rows are made here, and must not be wrapped again)
		addChild(&mText);

		mScrollbar.loadFromMenuTheme();
		mScrollbar.setColor(withAlpha(Palette::CHALK, 0x70));
		addChild(&mScrollbar);
	}

	// Rows the output is scrolled up from its end (0: following it)
	void scrollBy(int rows)
	{
		const size_t total = mTerminal.rowCount(mColumns);
		const size_t most = total > mRows ? total - mRows : 0;
		const long next = (long)mScroll + rows;
		mScroll = (size_t)std::max<long>(0, std::min<long>(next, (long)most));
		mDirty = true;
	}

	int page() const { return (int)std::max<size_t>(mRows, 2) - 1; }

	// The output grew
	void changed()
	{
		// following the end unless the user scrolled up
		mDirty = true;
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

		const float cell = std::max(1.0f, mFont->sizeText("MMMMMMMMMM").x() / 10.0f);
		mColumns = std::max<size_t>(MIN_COLUMNS, (size_t)(usable / cell));

		const float lineHeight = mFont->getHeight(LINE_SPACING);
		mRows = std::max<size_t>(1, (size_t)(inside / lineHeight));

		mText.setFont(mFont);
		mText.setPosition(padding(), padding());
		mDirty = true;
	}

	void update(int deltaTime) override
	{
		GuiComponent::update(deltaTime);

		if (!mDirty || mFont == nullptr)
			return;

		mDirty = false;

		const size_t total = mTerminal.rowCount(mColumns);
		const size_t most = total > mRows ? total - mRows : 0;
		mScroll = std::min(mScroll, most);

		const size_t first = most - mScroll;
		std::string text;
		for (const TaskTerminal::Row& row : mTerminal.rows(mColumns, first, mRows, total))
		{
			if (!text.empty())
				text += '\n';

			text += TaskTerminal::toUtf8(mTerminal.line(row.line), row.start, row.end);
		}

		mText.setText(text);
		mScrollbar.setRange(0, (float)total, (float)mRows);
		mScrollbar.setScrollPosition((float)first);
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
		GuiComponent::renderChildren(trans);
		Renderer::popClipRect();
	}

private:
	float padding() const { return std::round(std::max(Renderer::getScreenWidth() * 0.009f, uiRadius() * 0.75f)); }

	const TaskTerminal& mTerminal;
	TextComponent mText;
	ScrollbarComponent mScrollbar;
	std::shared_ptr<Font> mFont;
	size_t mColumns = MIN_COLUMNS;
	size_t mRows = 10;
	size_t mScroll = 0;
	bool mDirty = true;
};

TaskView::TaskView(Window* window, const Options& options)
	: GuiComponent(window), mOptions(options), mGrid(window, Vector2i(1, 3))
{
	auto theme = ThemeData::getMenuTheme();

	mHeader = std::unique_ptr<PageHeader>(new PageHeader(window, mOptions.title.empty() ? _("UPDATES & DOWNLOADS") : mOptions.title));

	// (read from afar, and alone in the page: larger than the entries of a menu)
	const auto font = UiMetrics::inPixels(theme->Text.font->getPath(), theme->Text.font->getSize() * 1.35f);
	mMessage = std::make_shared<TextComponent>(window, "", font, theme->Text.color, ALIGN_CENTER);

	mOutput = std::make_shared<TaskOutputComponent>(window, mTerminal);

	mGrid.setEntry(mMessage, Vector2i(0, 0), false, false);
	mGrid.setEntry(mOutput, Vector2i(0, 1), false, true);

	addChild(mHeader.get());
	addChild(&mGrid);

	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());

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
		case Phase::Running: return _("UPDATING THE SYSTEM...");
		case Phase::Failed: return _("COULD NOT UPDATE THE SYSTEM");
		case Phase::Done: return _("The system is up to date. Restart to use what changed.");
		}
	}

	if (mOptions.download)
	{
		if (mPhase == Phase::Failed)
			return withLabel(_("COULD NOT DOWNLOAD %s"), label);

		return withLabel(_("DOWNLOADING %s..."), label);
	}

	if (mOptions.reinstall)
	{
		switch (mPhase)
		{
		case Phase::Ask: return withLabel(_("Install %s again? It will be updated."), label);
		case Phase::Running: return withLabel(_("INSTALLING %s AGAIN..."), label);
		case Phase::Failed: return withLabel(_("COULD NOT UPDATE %s"), label);
		case Phase::Done: return withLabel(_("%s IS UP TO DATE"), label);
		}
	}

	switch (mPhase)
	{
	case Phase::Ask: return withLabel(_("%s is not installed. Install it now?"), label);
	case Phase::Running: return withLabel(_("INSTALLING %s..."), label);
	case Phase::Failed: return withLabel(_("COULD NOT INSTALL %s"), label);
	case Phase::Done: return withLabel(_("%s IS INSTALLED"), label);
	}

	return "";
}

void TaskView::setPhase(Phase phase)
{
	mPhase = phase;
	mMessage->setText(message());

	// what the command asks for (a password) is typed
	if (phase == Phase::Running)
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
}

void TaskView::render(const Transform4x4f& parentTrans)
{
	const Transform4x4f trans = parentTrans * getTransform();
	renderChildren(trans);
}

void TaskView::start()
{
	setPhase(Phase::Running);

	mProcess.reset(new TaskProcess(mWindow,
		[this](const std::string& text) { onOutput(text); },
		[this](int status) { onExit(status); }));

	if (!mProcess->start(mOptions.command, mOptions.log, 100, 24))
	{
		mProcess.reset();
		fail(_("THE INSTALLER COULD NOT BE RUN."));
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

	if (status == 0 && !mOptions.check.empty() && !Utils::FileSystem::exists(mOptions.check))
	{
		fail(withLabel(_("THE INSTALLER FINISHED, BUT %s IS NOT THERE."), mOptions.check));
		return;
	}

	if (status != 0)
	{
		fail(Utils::String::replace(_("THE INSTALLER ENDED WITH STATUS %s."), "%s", std::to_string(status)));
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
	mTerminal.feed("\r\n" + line + "\r\n" + withLabel(_("LOG: %s"), mOptions.log) + "\r\n");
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
	if (mPhase == Phase::Ask)
		finish(EXIT_DECLINED);
	else if (mPhase == Phase::Running && mOptions.download)
		finish(EXIT_DECLINED);
}

// A line for the command, typed on the on-screen keyboard (a password, an answer)
void TaskView::typeLine()
{
	if (mPhase != Phase::Running || mProcess == nullptr)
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
	if (mPhase == Phase::Running && mProcess != nullptr && text != nullptr)
		mProcess->write(text);
}

bool TaskView::input(InputConfig* config, Input input)
{
	const bool pressed = input.value != 0;

	// the keyboard goes to the command, as in a terminal
	if (mPhase == Phase::Running && mProcess != nullptr && config->getDeviceId() == DEVICE_KEYBOARD && input.type == TYPE_KEY)
	{
		if (pressed)
		{
			const SDL_Keymod modifiers = SDL_GetModState();
			const int key = input.id;

			if ((modifiers & KMOD_CTRL) && key >= 'a' && key <= 'z')
			{
				mProcess->write(std::string(1, (char)(key & 0x1f)));
				return true;
			}

			switch (key)
			{
			case SDLK_RETURN:
			case SDLK_KP_ENTER:
				mProcess->write("\r");
				return true;

			case SDLK_BACKSPACE:
				mProcess->write("\x7f");
				return true;

			case SDLK_TAB:
				mProcess->write("\t");
				return true;

			case SDLK_PAGEUP:
				mOutput->scrollBy(mOutput->page());
				return true;

			case SDLK_PAGEDOWN:
				mOutput->scrollBy(-mOutput->page());
				return true;

			case SDLK_UP:
				mOutput->scrollBy(1);
				return true;

			case SDLK_DOWN:
				mOutput->scrollBy(-1);
				return true;

			case SDLK_ESCAPE:
				back();
				return true;

			default:
				break;
			}
		}

		// letters arrive as text input; the keys of the frontend's own mapping are not for it now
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

		if (config->isMappedTo(BUTTON_BACK, input))
		{
			back();
			return true;
		}

		if (config->isMappedTo("x", input) && mPhase == Phase::Running)
		{
			typeLine();
			return true;
		}
	}

	return GuiComponent::input(config, input);
}

std::vector<HelpPrompt> TaskView::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;

	if (mPhase != Phase::Ask)
		prompts.push_back(HelpPrompt("up/down", _("SCROLL")));

	if (mPhase == Phase::Running)
		prompts.push_back(HelpPrompt("x", _("TYPE")));
	else
		prompts.push_back(HelpPrompt(BUTTON_OK, _("SELECT")));

	if (mPhase == Phase::Ask || (mPhase == Phase::Running && mOptions.download))
		prompts.push_back(HelpPrompt(BUTTON_BACK, mPhase == Phase::Ask ? _("BACK") : _("CANCEL")));

	return prompts;
}
