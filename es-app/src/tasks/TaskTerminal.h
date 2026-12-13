#pragma once
#ifndef ES_APP_TASKS_TASK_TERMINAL_H
#define ES_APP_TASKS_TASK_TERMINAL_H

#include <deque>
#include <string>
#include <vector>

// Text model of the output box of a task: a bounded scrollback with wrapping.
//
// It knows nothing about fonts or the screen: it turns the raw output of a process into
// lines (dropping colours and control codes, honouring carriage returns and backspaces),
// and wraps them to a number of columns. The last line is the one being written, where the
// cursor is, and always exists (empty or not). Memory is bounded by MAX_LINES: the oldest
// lines are dropped first.
class TaskTerminal
{
public:
	// A visual row: the slice [start, end) of the absolute line `line`
	struct Row
	{
		size_t line;
		size_t start;
		size_t end;
	};

	// Lines kept above the one being written
	static const size_t MAX_LINES = 4000;
	// Tab stops, in columns
	static const size_t TAB = 8;

	// Appends raw process output (UTF-8, which may be cut anywhere between two chunks)
	void feed(const std::string& bytes);

	// The characters of an absolute line (empty if it is gone)
	const std::u32string& line(size_t number) const;

	// Absolute number of the line being written (where the cursor is)
	size_t cursorLine() const { return mDropped + mLines.size(); }

	// Number of visual rows once wrapped to `columns`
	size_t rowCount(size_t columns) const;

	// The visual rows [first, first + count), walking back from the end: looking at the bottom
	// of a long log stays cheap
	std::vector<Row> rows(size_t columns, size_t first, size_t count, size_t total) const;

	// The whole scrollback as UTF-8 text
	std::string text() const;

	// A line (or a slice of it) as UTF-8
	static std::string toUtf8(const std::u32string& chars, size_t start, size_t end);

private:
	enum class Escape { None, Started, Csi, Osc, OscEnd };

	bool filterEscape(char32_t ch);
	void put(char32_t ch);
	void backspace();
	void commit();
	void character(char32_t ch);

	static size_t rowsOf(size_t length, size_t columns);

	std::deque<std::u32string> mLines;
	std::u32string mPartial;
	size_t mCursor = 0;
	Escape mEscape = Escape::None;
	size_t mDropped = 0; // lines dropped from the start

	// The bytes of a UTF-8 sequence that came cut
	std::string mPending;
};

#endif // ES_APP_TASKS_TASK_TERMINAL_H
