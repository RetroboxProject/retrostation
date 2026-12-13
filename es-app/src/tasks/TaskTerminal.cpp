#include "tasks/TaskTerminal.h"

#include <algorithm>

namespace
{
	const std::u32string NO_CHARS;
}

bool TaskTerminal::filterEscape(char32_t ch)
{
	switch (mEscape)
	{
	case Escape::None:
		if (ch != 0x1b)
			return false;

		mEscape = Escape::Started;
		return true;

	case Escape::Started:
		// a two-byte escape (or a stray one) ends right here
		mEscape = ch == U'[' ? Escape::Csi : (ch == U']' ? Escape::Osc : Escape::None);
		return true;

	case Escape::Csi:
		// up to the final byte of the sequence
		if (ch >= 0x40 && ch <= 0x7e)
			mEscape = Escape::None;

		return true;

	case Escape::Osc:
		// up to BEL, or ST (ESC \)
		if (ch == 0x07)
			mEscape = Escape::None;
		else if (ch == 0x1b)
			mEscape = Escape::OscEnd;

		return true;

	case Escape::OscEnd:
		mEscape = Escape::None;
		return true;
	}

	return false;
}

// Writes a character at the cursor: past the end it extends the line, before it (after a
// carriage return) it overwrites, as progress bars rewrite their line
void TaskTerminal::put(char32_t ch)
{
	if (mCursor < mPartial.size())
		mPartial[mCursor] = ch;
	else
		mPartial.push_back(ch);

	mCursor++;
}

void TaskTerminal::backspace()
{
	if (mCursor >= mPartial.size())
	{
		// erasing what was just typed ("\b \b")
		if (!mPartial.empty())
			mPartial.pop_back();

		mCursor = mPartial.size();
	}
	else if (mCursor > 0)
		mCursor--;
}

void TaskTerminal::commit()
{
	if (mLines.size() == MAX_LINES)
	{
		mLines.pop_front();
		mDropped++;
	}

	mLines.push_back(std::move(mPartial));
	mPartial.clear();
	mCursor = 0;
}

void TaskTerminal::character(char32_t ch)
{
	if (filterEscape(ch))
		return;

	switch (ch)
	{
	case U'\n':
		commit();
		break;

	case U'\r':
		mCursor = 0;
		break;

	case 0x08:
		backspace();
		break;

	case U'\t':
	{
		const size_t stop = (mCursor / TAB + 1) * TAB;
		while (mCursor < stop)
			put(U' ');
		break;
	}

	default:
		// the other control characters draw nothing
		if (ch < 0x20 || ch == 0x7f)
			break;

		put(ch);
		break;
	}
}

void TaskTerminal::feed(const std::string& bytes)
{
	std::string data = mPending + bytes;
	mPending.clear();

	size_t i = 0;
	while (i < data.size())
	{
		const unsigned char lead = (unsigned char)data[i];

		size_t length = 1;
		char32_t ch = lead;

		if (lead >= 0xf0)
		{
			length = 4;
			ch = lead & 0x07;
		}
		else if (lead >= 0xe0)
		{
			length = 3;
			ch = lead & 0x0f;
		}
		else if (lead >= 0xc0)
		{
			length = 2;
			ch = lead & 0x1f;
		}
		else if (lead >= 0x80)
		{
			// a stray continuation byte
			character(0xfffd);
			i++;
			continue;
		}

		if (i + length > data.size())
		{
			// the sequence goes on in the next chunk
			mPending = data.substr(i);
			break;
		}

		bool valid = true;
		for (size_t k = 1; k < length; k++)
		{
			const unsigned char next = (unsigned char)data[i + k];
			if ((next & 0xc0) != 0x80)
			{
				valid = false;
				break;
			}

			ch = (ch << 6) | (next & 0x3f);
		}

		if (!valid)
		{
			character(0xfffd);
			i++;
			continue;
		}

		character(ch);
		i += length;
	}
}

const std::u32string& TaskTerminal::line(size_t number) const
{
	if (number < mDropped)
		return NO_CHARS;

	const size_t index = number - mDropped;
	if (index < mLines.size())
		return mLines[index];

	if (index == mLines.size())
		return mPartial;

	return NO_CHARS;
}

size_t TaskTerminal::rowsOf(size_t length, size_t columns)
{
	columns = std::max<size_t>(columns, 1);
	return std::max<size_t>((length + columns - 1) / columns, 1);
}

size_t TaskTerminal::rowCount(size_t columns) const
{
	size_t total = rowsOf(mPartial.size(), columns);
	for (const std::u32string& line : mLines)
		total += rowsOf(line.size(), columns);

	return total;
}

std::vector<TaskTerminal::Row> TaskTerminal::rows(size_t columns, size_t first, size_t count, size_t total) const
{
	columns = std::max<size_t>(columns, 1);

	const size_t wantedEnd = std::min(first + count, total);

	std::vector<Row> result;
	size_t row = total;
	size_t number = cursorLine();

	while (row > first)
	{
		const size_t length = line(number).size();
		const size_t spans = rowsOf(length, columns);
		row = row > spans ? row - spans : 0;

		for (size_t span = spans; span-- > 0;)
		{
			const size_t visual = row + span;
			if (visual >= first && visual < wantedEnd)
			{
				const size_t start = span * columns;
				result.push_back({ number, start, std::min(start + columns, length) });
			}
		}

		if (number == mDropped)
			break;

		number--;
	}

	std::reverse(result.begin(), result.end());
	return result;
}

std::string TaskTerminal::toUtf8(const std::u32string& chars, size_t start, size_t end)
{
	std::string out;
	end = std::min(end, chars.size());

	for (size_t i = start; i < end; i++)
	{
		const char32_t ch = chars[i];
		if (ch < 0x80)
			out += (char)ch;
		else if (ch < 0x800)
		{
			out += (char)(0xc0 | (ch >> 6));
			out += (char)(0x80 | (ch & 0x3f));
		}
		else if (ch < 0x10000)
		{
			out += (char)(0xe0 | (ch >> 12));
			out += (char)(0x80 | ((ch >> 6) & 0x3f));
			out += (char)(0x80 | (ch & 0x3f));
		}
		else
		{
			out += (char)(0xf0 | (ch >> 18));
			out += (char)(0x80 | ((ch >> 12) & 0x3f));
			out += (char)(0x80 | ((ch >> 6) & 0x3f));
			out += (char)(0x80 | (ch & 0x3f));
		}
	}

	return out;
}

std::string TaskTerminal::text() const
{
	std::string out;
	for (const std::u32string& line : mLines)
	{
		out += toUtf8(line, 0, line.size());
		out += '\n';
	}

	out += toUtf8(mPartial, 0, mPartial.size());
	return out;
}
