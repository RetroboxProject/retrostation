#include "Yaml.h"

#include <cctype>
#include <sstream>

namespace
{
	struct Line
	{
		int indent = 0;
		std::string text;
		int number = 0;
	};

	enum class Kind { Blank, Entry, Item };

	bool isSpace(char c)
	{
		return c == ' ' || c == '\t';
	}

	std::string trim(const std::string& text)
	{
		size_t from = 0;
		size_t to = text.size();

		while (from < to && isSpace(text[from]))
			from++;

		while (to > from && isSpace(text[to - 1]))
			to--;

		return text.substr(from, to - from);
	}

	std::string lower(std::string text)
	{
		for (char& c : text)
			c = static_cast<char>(tolower(static_cast<unsigned char>(c)));

		return text;
	}

	// The text without its comment (a "#" that is not inside quotes and that starts a word)
	std::string withoutComment(const std::string& text)
	{
		char quote = 0;
		for (size_t i = 0; i < text.size(); i++)
		{
			const char c = text[i];

			if (quote != 0)
			{
				if (c == '\\' && quote == '"')
					i++;
				else if (c == quote)
					quote = 0;

				continue;
			}

			if (c == '"' || c == '\'')
			{
				quote = c;
				continue;
			}

			if (c == '#' && (i == 0 || isSpace(text[i - 1])))
				return text.substr(0, i);
		}

		return text;
	}

	// The position of the ":" that ends a key, -1 when the text is not "key: value"
	size_t keyEnd(const std::string& text)
	{
		char quote = 0;
		for (size_t i = 0; i < text.size(); i++)
		{
			const char c = text[i];

			if (quote != 0)
			{
				if (c == '\\' && quote == '"')
					i++;
				else if (c == quote)
					quote = 0;

				continue;
			}

			if (c == '"' || c == '\'')
			{
				quote = c;
				continue;
			}

			if (c == ':' && (i + 1 == text.size() || isSpace(text[i + 1])))
				return i;
		}

		return std::string::npos;
	}

	Kind kindOf(const std::string& text)
	{
		if (text.empty())
			return Kind::Blank;

		if (text[0] == '-' && (text.size() == 1 || isSpace(text[1])))
			return Kind::Item;

		if (keyEnd(text) != std::string::npos)
			return Kind::Entry;

		return Kind::Blank; // (a line that is neither: an error, seen where it is used)
	}

	// A scalar: in quotes, or as it is written
	bool value(const std::string& raw, Yaml::Node& out, std::string& error, int line)
	{
		const std::string text = trim(raw);
		out.line = line;

		if (text.empty())
		{
			out.type = Yaml::Node::Type::Null;
			return true;
		}

		if (text == "[]")
		{
			out.type = Yaml::Node::Type::Sequence;
			return true;
		}

		if (text == "{}")
		{
			out.type = Yaml::Node::Type::Mapping;
			return true;
		}

		if (text[0] == '"' || text[0] == '\'')
		{
			const char quote = text[0];
			std::string read;

			for (size_t i = 1; i < text.size(); i++)
			{
				const char c = text[i];

				if (quote == '"' && c == '\\' && i + 1 < text.size())
				{
					const char next = text[++i];
					read += (next == 'n') ? '\n' : (next == 't') ? '\t' : next;
					continue;
				}

				if (c == quote)
				{
					if (quote == '\'' && i + 1 < text.size() && text[i + 1] == '\'')
					{
						read += '\'';
						i++;
						continue;
					}

					const std::string rest = trim(text.substr(i + 1));
					if (!rest.empty())
					{
						error = "line " + std::to_string(line) + ": text after the closing quote: " + rest;
						return false;
					}

					out.type = Yaml::Node::Type::Scalar;
					out.value = read;
					return true;
				}

				read += c;
			}

			error = "line " + std::to_string(line) + ": the quote is not closed";
			return false;
		}

		if (text[0] == '[' || text[0] == '{')
		{
			error = "line " + std::to_string(line) + ": the flow style is not read (only [] and {})";
			return false;
		}

		const std::string low = lower(text);
		if (low == "null" || low == "~")
		{
			out.type = Yaml::Node::Type::Null;
			return true;
		}

		out.type = Yaml::Node::Type::Scalar;
		out.value = text;
		return true;
	}

	class Parser
	{
	public:
		Parser(const std::vector<Line>& lines) : mLines(lines) {}

		bool run(Yaml::Node& out)
		{
			if (mLines.empty())
			{
				out.type = Yaml::Node::Type::Mapping;
				return true;
			}

			size_t index = 0;

			const bool read = kindOf(mLines[0].text) == Kind::Item ? sequence(index, mLines[0].indent, out) :
				mapping(index, mLines[0].indent, out);

			if (!read)
				return false;

			// (a line that is left over is one that does not line up with anything: a bad indentation)
			if (index < mLines.size())
			{
				error = "line " + std::to_string(mLines[index].number) + ": this does not line up with the lines above it: " + mLines[index].text;
				return false;
			}

			return true;
		}

		std::string error;

	private:
		const std::vector<Line>& mLines;

		bool atEnd(size_t index) const { return index >= mLines.size(); }

		// The key and the value of an entry, both written in `text`
		bool entry(const std::string& text, int line, std::string& key, std::string& raw)
		{
			const size_t at = keyEnd(text);
			if (at == std::string::npos)
			{
				error = "line " + std::to_string(line) + ": this is not \"key: value\": " + text;
				return false;
			}

			key = trim(text.substr(0, at));

			Yaml::Node name;
			if (!value(key, name, error, line))
				return false;

			if (name.isScalar())
				key = name.value;

			if (key.empty())
			{
				error = "line " + std::to_string(line) + ": an entry without a name";
				return false;
			}

			raw = trim(text.substr(at + 1));
			return true;
		}

		// The child of "key:" that has nothing after it: the lines below it, or nothing
		bool child(size_t& index, int indent, int line, Yaml::Node& out)
		{
			if (!atEnd(index) && mLines[index].indent > indent)
				return atEnd(index) ? true : (kindOf(mLines[index].text) == Kind::Item ? sequence(index, mLines[index].indent, out) : mapping(index, mLines[index].indent, out));

			out.type = Yaml::Node::Type::Null;
			out.line = line;
			return true;
		}

		bool mapping(size_t& index, int indent, Yaml::Node& out)
		{
			out.type = Yaml::Node::Type::Mapping;
			out.line = atEnd(index) ? 0 : mLines[index].number;

			while (!atEnd(index) && mLines[index].indent == indent)
			{
				const Line& line = mLines[index];
				const Kind kind = kindOf(line.text);

				if (kind == Kind::Item)
					break;

				if (kind == Kind::Blank)
				{
					error = "line " + std::to_string(line.number) + ": this is not \"key: value\": " + line.text;
					return false;
				}

				std::string key, raw;
				if (!entry(line.text, line.number, key, raw))
					return false;

				index++;

				Yaml::Node read;
				if (raw.empty())
				{
					if (!child(index, indent, line.number, read))
						return false;
				}
				else if (!value(raw, read, error, line.number))
					return false;

				// (the same key twice: the last one is the one that counts, as an editor would expect)
				bool replaced = false;
				for (auto& written : out.entries)
				{
					if (written.first == key)
					{
						written.second = read;
						replaced = true;
						break;
					}
				}

				if (!replaced)
					out.entries.emplace_back(key, read);
			}

			return true;
		}

		// A mapping whose first entry is written after the "-" of an item, and the rest below it
		bool mappingOfItem(size_t& index, int indent, const std::string& first, int line, Yaml::Node& out)
		{
			out.type = Yaml::Node::Type::Mapping;
			out.line = line;

			std::string key, raw;
			if (!entry(first, line, key, raw))
				return false;

			Yaml::Node read;
			if (raw.empty())
			{
				if (!child(index, indent, line, read))
					return false;
			}
			else if (!value(raw, read, error, line))
				return false;

			out.entries.emplace_back(key, read);

			while (!atEnd(index) && mLines[index].indent == indent)
			{
				const Line& next = mLines[index];
				const Kind kind = kindOf(next.text);

				if (kind == Kind::Item)
					break;

				if (kind == Kind::Blank)
				{
					error = "line " + std::to_string(next.number) + ": this is not \"key: value\": " + next.text;
					return false;
				}

				std::string more, moreRaw;
				if (!entry(next.text, next.number, more, moreRaw))
					return false;

				index++;

				Yaml::Node childRead;
				if (moreRaw.empty())
				{
					if (!child(index, indent, next.number, childRead))
						return false;
				}
				else if (!value(moreRaw, childRead, error, next.number))
					return false;

				bool replaced = false;
				for (auto& written : out.entries)
				{
					if (written.first == more)
					{
						written.second = childRead;
						replaced = true;
						break;
					}
				}

				if (!replaced)
					out.entries.emplace_back(more, childRead);
			}

			return true;
		}

		bool sequence(size_t& index, int indent, Yaml::Node& out)
		{
			out.type = Yaml::Node::Type::Sequence;
			out.line = atEnd(index) ? 0 : mLines[index].number;

			while (!atEnd(index) && mLines[index].indent == indent && kindOf(mLines[index].text) == Kind::Item)
			{
				const Line& line = mLines[index];

				size_t at = 1;
				while (at < line.text.size() && isSpace(line.text[at]))
					at++;

				const std::string rest = trim(line.text.substr(at));
				const int contentIndent = line.indent + static_cast<int>(at);

				index++;

				Yaml::Node read;
				if (rest.empty())
				{
					if (!child(index, indent, line.number, read))
						return false;
				}
				else if (kindOf(rest) == Kind::Entry)
				{
					if (!mappingOfItem(index, contentIndent, rest, line.number, read))
						return false;
				}
				else if (!value(rest, read, error, line.number))
					return false;

				out.items.push_back(read);
			}

			return true;
		}
	};
}

namespace Yaml
{
	const Node* Node::get(const std::string& key) const
	{
		if (type != Type::Mapping)
			return nullptr;

		for (const auto& written : entries)
			if (written.first == key)
				return &written.second;

		return nullptr;
	}

	std::string Node::asString(const std::string& fallback) const
	{
		return type == Type::Scalar ? value : fallback;
	}

	bool Node::asBool(bool fallback) const
	{
		if (type != Type::Scalar)
			return fallback;

		std::string low;
		for (char c : value)
			low += static_cast<char>(tolower(static_cast<unsigned char>(c)));

		if (low == "true" || low == "yes" || low == "on" || low == "1")
			return true;

		if (low == "false" || low == "no" || low == "off" || low == "0")
			return false;

		return fallback;
	}

	long Node::asInt(long fallback) const
	{
		if (type != Type::Scalar || value.empty())
			return fallback;

		try
		{
			size_t used = 0;
			const long number = std::stol(value, &used);
			return used == value.size() ? number : fallback;
		}
		catch (...)
		{
			return fallback;
		}
	}

	std::vector<std::string> Node::asList() const
	{
		std::vector<std::string> list;

		if (type == Type::Sequence)
		{
			for (const Node& item : items)
				if (item.isScalar() && !item.value.empty())
					list.push_back(item.value);

			return list;
		}

		if (type != Type::Scalar)
			return list;

		std::istringstream words(value);
		std::string word;
		while (words >> word)
			list.push_back(word);

		return list;
	}

	bool parse(const std::string& text, Node& out, std::string& error)
	{
		std::vector<Line> lines;

		std::istringstream stream(text);
		std::string raw;
		int number = 0;

		while (std::getline(stream, raw))
		{
			number++;

			if (!raw.empty() && raw.back() == '\r')
				raw.pop_back();

			const std::string content = withoutComment(raw);

			int indent = 0;
			size_t at = 0;
			while (at < content.size() && isSpace(content[at]))
			{
				if (content[at] == '\t')
				{
					error = "line " + std::to_string(number) + ": a tab indents (spaces are used)";
					return false;
				}

				indent++;
				at++;
			}

			const std::string trimmed = trim(content.substr(at));
			if (trimmed.empty() || trimmed == "---" || trimmed == "...")
				continue;

			lines.push_back({ indent, trimmed, number });
		}

		Parser parser(lines);
		if (!parser.run(out))
		{
			error = parser.error;
			return false;
		}

		return true;
	}
}
