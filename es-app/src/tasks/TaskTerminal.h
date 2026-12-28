#pragma once
#ifndef ES_APP_TASKS_TASK_TERMINAL_H
#define ES_APP_TASKS_TASK_TERMINAL_H

#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <vector>

struct VTerm;
struct VTermScreen;

// The terminal of a task: what xterm understands (TERM=xterm-256color), done by libvterm, with the lines that go off its
// top kept to be scrolled back to.
//
// It knows nothing about fonts or the screen: TaskProcess gives it the output of the command, and TaskView draws it.
class TaskTerminal
{
public:
	struct Cell
	{
		char32_t character = 0; // (none: it is empty, or the second half of a wide one)
		unsigned int color = 0;
		unsigned int background = 0; // (transparent: the one of the terminal)
		bool bold = false;
		bool underline = false;
		bool strike = false;

		bool sameStyle(const Cell& other) const;
		bool empty() const;
	};

	// The cells of a line, without the empty ones at its end
	using Line = std::vector<Cell>;

	struct Cursor
	{
		size_t line = 0;
		int column = 0;
		bool visible = true;
		bool blinks = true;
	};

	// Lines kept above the screen
	static const size_t MAX_LINES = 4000;

	// `send` takes what goes to the command: the keys, and what the terminal answers when it is asked something
	explicit TaskTerminal(const std::function<void(const std::string&)>& send);
	~TaskTerminal();

	TaskTerminal(const TaskTerminal&) = delete;
	TaskTerminal& operator=(const TaskTerminal&) = delete;

	// The output of the command, cut anywhere
	void feed(const std::string& bytes);

	void resize(int columns, int rows);
	int columns() const;
	int rows() const;

	// A key of the keyboard, by its SDL code and modifiers. False if it sends nothing: the letters come as text
	bool key(int code, int modifiers);

	// The lines above the screen, and then the ones of the screen
	size_t lineCount() const { return mScrollback.size() + rows(); }
	Line line(size_t number) const;
	Cursor cursor() const;

private:
	std::function<void(const std::string&)> mSend;
	std::deque<Line> mScrollback;
	Cursor mCursor; // (its line is the one of the screen)
	VTerm* mTerm;
	VTermScreen* mScreen;

	friend struct TaskTerminalCallbacks;
};

#endif // ES_APP_TASKS_TASK_TERMINAL_H
