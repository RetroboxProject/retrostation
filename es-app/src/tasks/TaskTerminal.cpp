#include "tasks/TaskTerminal.h"

#include "views/Palette.h"

#include <SDL_keyboard.h>
#include <algorithm>
#include <map>
#include <vterm.h>

namespace
{
	// The usual size, until the one of the screen is known
	const int COLUMNS = 80;
	const int ROWS = 24;

	VTermColor fromRgba(unsigned int rgba)
	{
		VTermColor color;
		vterm_color_rgb(&color, rgba >> 24, rgba >> 16, rgba >> 8);
		return color;
	}

	unsigned int toRgba(const VTermScreen* screen, VTermColor color)
	{
		vterm_screen_convert_color_to_rgb(screen, &color);
		return ((unsigned int)color.rgb.red << 24) | (color.rgb.green << 16) | (color.rgb.blue << 8) | 0xFF;
	}

	TaskTerminal::Cell toCell(const VTermScreen* screen, const VTermScreenCell& from)
	{
		TaskTerminal::Cell cell;
		if (from.chars[0] != (uint32_t)-1 && !from.attrs.conceal)
			cell.character = from.chars[0];

		cell.color = toRgba(screen, from.fg);
		if (from.attrs.reverse)
		{
			cell.background = cell.color;
			cell.color = toRgba(screen, from.bg);
		}
		else if (!VTERM_COLOR_IS_DEFAULT_BG(&from.bg))
			cell.background = toRgba(screen, from.bg);

		cell.bold = from.attrs.bold;
		cell.underline = from.attrs.underline != VTERM_UNDERLINE_OFF;
		cell.strike = from.attrs.strike;
		return cell;
	}

	void trim(TaskTerminal::Line& line)
	{
		while (!line.empty() && line.back().empty())
			line.pop_back();
	}

	const std::map<int, VTermKey> KEYS =
	{
		{ SDLK_RETURN, VTERM_KEY_ENTER }, { SDLK_KP_ENTER, VTERM_KEY_ENTER }, { SDLK_TAB, VTERM_KEY_TAB },
		{ SDLK_BACKSPACE, VTERM_KEY_BACKSPACE }, { SDLK_ESCAPE, VTERM_KEY_ESCAPE },
		{ SDLK_UP, VTERM_KEY_UP }, { SDLK_DOWN, VTERM_KEY_DOWN }, { SDLK_LEFT, VTERM_KEY_LEFT }, { SDLK_RIGHT, VTERM_KEY_RIGHT },
		{ SDLK_INSERT, VTERM_KEY_INS }, { SDLK_DELETE, VTERM_KEY_DEL }, { SDLK_HOME, VTERM_KEY_HOME }, { SDLK_END, VTERM_KEY_END },
		{ SDLK_PAGEUP, VTERM_KEY_PAGEUP }, { SDLK_PAGEDOWN, VTERM_KEY_PAGEDOWN }
	};
}

// What libvterm calls, with the terminal in `user`
struct TaskTerminalCallbacks
{
	static void output(const char* bytes, size_t length, void* user)
	{
		((TaskTerminal*)user)->mSend(std::string(bytes, length));
	}

	static int moveCursor(VTermPos position, VTermPos, int, void* user)
	{
		TaskTerminal::Cursor& cursor = ((TaskTerminal*)user)->mCursor;
		cursor.line = position.row;
		cursor.column = position.col;
		return 1;
	}

	static int setProperty(VTermProp property, VTermValue* value, void* user)
	{
		TaskTerminal::Cursor& cursor = ((TaskTerminal*)user)->mCursor;
		if (property == VTERM_PROP_CURSORVISIBLE)
			cursor.visible = value->boolean;
		else if (property == VTERM_PROP_CURSORBLINK)
			cursor.blinks = value->boolean;
		return 1;
	}

	static int pushLine(int columns, const VTermScreenCell* cells, void* user)
	{
		TaskTerminal* terminal = (TaskTerminal*)user;

		TaskTerminal::Line line;
		for (int column = 0; column < columns; column++)
			line.push_back(toCell(terminal->mScreen, cells[column]));
		trim(line);
		line.shrink_to_fit();

		if (terminal->mScrollback.size() == TaskTerminal::MAX_LINES)
			terminal->mScrollback.pop_front();
		terminal->mScrollback.push_back(std::move(line));
		return 1;
	}

	static int clearScrollback(void* user)
	{
		((TaskTerminal*)user)->mScrollback.clear();
		return 1;
	}
};

bool TaskTerminal::Cell::sameStyle(const Cell& other) const
{
	return color == other.color && background == other.background && bold == other.bold && underline == other.underline && strike == other.strike;
}

bool TaskTerminal::Cell::empty() const
{
	return (character == 0 || character == U' ') && background == 0 && !underline && !strike;
}

TaskTerminal::TaskTerminal(const std::function<void(const std::string&)>& send)
	: mSend(send), mTerm(vterm_new(ROWS, COLUMNS)), mScreen(vterm_obtain_screen(mTerm))
{
	static const VTermScreenCallbacks callbacks = []
	{
		VTermScreenCallbacks result = {};
		result.movecursor = TaskTerminalCallbacks::moveCursor;
		result.settermprop = TaskTerminalCallbacks::setProperty;
		result.sb_pushline = TaskTerminalCallbacks::pushLine;
		result.sb_clear = TaskTerminalCallbacks::clearScrollback;
		return result;
	}();

	vterm_set_utf8(mTerm, 1);
	vterm_output_set_callback(mTerm, TaskTerminalCallbacks::output, this);
	vterm_screen_set_callbacks(mScreen, &callbacks, this);
	vterm_screen_enable_altscreen(mScreen, 1);

	const VTermColor color = fromRgba(Palette::CHALK), background = fromRgba(Palette::NIGHT);
	vterm_screen_set_default_colors(mScreen, &color, &background);
	const VTermColor blue = fromRgba(Palette::BLUE), brightBlue = fromRgba(Palette::BRIGHT_BLUE);
	vterm_state_set_palette_color(vterm_obtain_state(mTerm), 4, &blue);
	vterm_state_set_palette_color(vterm_obtain_state(mTerm), 12, &brightBlue);
	vterm_screen_reset(mScreen, 1);
}

TaskTerminal::~TaskTerminal()
{
	vterm_free(mTerm);
}

void TaskTerminal::feed(const std::string& bytes)
{
	vterm_input_write(mTerm, bytes.data(), bytes.size());
}

void TaskTerminal::resize(int columns, int rows)
{
	vterm_set_size(mTerm, rows, columns);
}

int TaskTerminal::columns() const
{
	int columns = 0;
	vterm_get_size(mTerm, nullptr, &columns);
	return columns;
}

int TaskTerminal::rows() const
{
	int rows = 0;
	vterm_get_size(mTerm, &rows, nullptr);
	return rows;
}

bool TaskTerminal::key(int code, int modifiers)
{
	const bool control = modifiers & KMOD_CTRL;
	const bool alt = modifiers & KMOD_LALT; // (the right one writes symbols)

	VTermKey key = VTERM_KEY_NONE;
	const auto it = KEYS.find(code);
	if (it != KEYS.cend())
		key = it->second;
	else if (code >= SDLK_F1 && code <= SDLK_F12)
		key = (VTermKey)VTERM_KEY_FUNCTION(code - SDLK_F1 + 1);

	if (key != VTERM_KEY_NONE)
	{
		int with = alt ? VTERM_MOD_ALT : VTERM_MOD_NONE;
		// (with these ones, the keys that are a control character are something that few programs understand)
		if (key > VTERM_KEY_ESCAPE || key == VTERM_KEY_TAB)
			with |= modifiers & KMOD_SHIFT ? VTERM_MOD_SHIFT : VTERM_MOD_NONE;
		if (key > VTERM_KEY_ESCAPE)
			with |= control ? VTERM_MOD_CTRL : VTERM_MOD_NONE;

		vterm_keyboard_key(mTerm, key, (VTermModifier)with);
		return true;
	}

	const bool letter = code == SDLK_SPACE || (code >= '[' && code <= 'z');
	if ((control && letter) || (alt && code >= ' ' && code < 0x7f))
	{
		mSend((alt ? "\x1b" : "") + std::string(1, (char)(control ? code & 0x1f : code)));
		return true;
	}

	return false;
}

TaskTerminal::Line TaskTerminal::line(size_t number) const
{
	if (number < mScrollback.size())
		return mScrollback[number];

	Line line;
	VTermPos position { (int)(number - mScrollback.size()), 0 };
	VTermScreenCell cell;
	for (; vterm_screen_get_cell(mScreen, position, &cell); position.col++)
		line.push_back(toCell(mScreen, cell));

	trim(line);
	return line;
}

TaskTerminal::Cursor TaskTerminal::cursor() const
{
	Cursor cursor = mCursor;
	cursor.line += mScrollback.size();
	return cursor;
}
