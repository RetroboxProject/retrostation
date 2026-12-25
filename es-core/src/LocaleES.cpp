#include "LocaleES.h"

#include "Log.h"
#include "Settings.h"
#include "SystemConf.h"
#include "resources/ResourceManager.h"
#include "utils/FileSystemUtil.h"

#include <atomic>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <unordered_map>
#include <vector>

namespace
{
	const char* const LANGUAGES = ":/locale/lang";
	const char* const CALENDAR = ":/locale/calendar.tsv";

	// The formula of the header of a translation that says which of its plurals a number takes, in the C of gettext:
	// "n%10==1 && n%100!=11 ? 0 : 1"
	class PluralRule
	{
	public:
		PluralRule(const std::string& formula = "n!=1")
		{
			std::copy_if(formula.cbegin(), formula.cend(), std::back_inserter(mFormula), [](char c) { return c != ' ' && c != '\t'; });
		}

		int operator()(int count) const
		{
			const char* at = mFormula.c_str();
			return choice(at, count);
		}

	private:
		static bool take(const char*& at, const char* symbol)
		{
			const size_t length = strlen(symbol);
			if (strncmp(at, symbol, length) != 0)
				return false;

			at += length;
			return true;
		}

		// (both sides are always read: it is what moves along the formula)
		static int choice(const char*& at, int n)
		{
			const int condition = either(at, n);
			if (!take(at, "?"))
				return condition;

			const int yes = choice(at, n);
			take(at, ":");
			const int no = choice(at, n);
			return condition ? yes : no;
		}

		static int either(const char*& at, int n)
		{
			int value = both(at, n);
			while (take(at, "||"))
				value = (both(at, n) != 0) | (value != 0);
			return value;
		}

		static int both(const char*& at, int n)
		{
			int value = comparison(at, n);
			while (take(at, "&&"))
				value = (comparison(at, n) != 0) & (value != 0);
			return value;
		}

		static int comparison(const char*& at, int n)
		{
			const int left = remainder(at, n);
			if (take(at, "==")) return left == remainder(at, n);
			if (take(at, "!=")) return left != remainder(at, n);
			if (take(at, "<=")) return left <= remainder(at, n);
			if (take(at, ">=")) return left >= remainder(at, n);
			if (take(at, "<")) return left < remainder(at, n);
			if (take(at, ">")) return left > remainder(at, n);
			return left;
		}

		static int remainder(const char*& at, int n)
		{
			int value = term(at, n);
			while (take(at, "%"))
			{
				const int divisor = term(at, n);
				value = divisor != 0 ? value % divisor : 0;
			}
			return value;
		}

		static int term(const char*& at, int n)
		{
			if (take(at, "("))
			{
				const int value = choice(at, n);
				take(at, ")");
				return value;
			}
			if (take(at, "n"))
				return n;

			char* end = nullptr;
			const int value = (int)strtol(at, &end, 10);
			at = end;
			return value;
		}

		std::string mFormula;
	};

	struct Catalog
	{
		std::string language; // the one that was asked for
		std::string folder;   // the one of its translation, "" when there is none (English)
		std::unordered_map<std::string, std::string> texts;
		PluralRule plural;
		std::vector<std::string> months, shortMonths, days, shortDays;
	};

	// What it is now. The texts are asked for from any thread, and the language can change meanwhile: who is reading one keeps it.
	std::shared_ptr<const Catalog> sCatalog = std::make_shared<Catalog>();

	// The keys of the texts that are more than themselves (the first one is the one of the .mo files)
	std::string withContext(const std::string& context, const std::string& text) { return context + '\4' + text; }
	std::string pluralForm(const std::string& text, int form) { return text + '\1' + std::to_string(form); }

	// The text between the quotes of a line of a .po file
	std::string unquote(const std::string& line)
	{
		const size_t start = line.find('"'), end = line.rfind('"');
		std::string text;
		for (size_t i = start + 1; start != std::string::npos && i < end; i++)
		{
			if (line[i] != '\\' || i + 1 >= end)
				text += line[i];
			else
			{
				const char escaped = line[++i];
				text += escaped == 'n' ? '\n' : escaped == 't' ? '\t' : escaped;
			}
		}
		return text;
	}

	void readTranslation(const std::string& path, Catalog& catalog)
	{
		std::string context, text, many;
		std::vector<std::string> translations;
		bool fuzzy = false, hasContext = false;
		std::string* current = nullptr;

		auto endOfEntry = [&]
		{
			const std::string key = hasContext ? withContext(context, text) : text;
			if (text.empty() && !translations.empty())
			{
				const std::string mark = "plural=";
				const size_t start = translations[0].find(mark, translations[0].find("nplurals=") + strlen("nplurals="));
				if (start != std::string::npos)
					catalog.plural = PluralRule(translations[0].substr(start + mark.size(), translations[0].find_first_of(";\n", start) - start - mark.size()));
			}
			else if (!fuzzy) // (one that is only a guess of the tools of the translators)
				for (size_t form = 0; form < translations.size(); form++)
					if (!translations[form].empty())
					{
						if (form == 0)
							catalog.texts[key] = translations[form];
						if (!many.empty())
							catalog.texts[pluralForm(key, (int)form)] = translations[form];
					}

			context.clear();
			text.clear();
			many.clear();
			translations.clear();
			fuzzy = hasContext = false;
			current = nullptr;
		};

		std::ifstream file(path);
		for (std::string line; std::getline(file, line); )
		{
			if (line.empty() || line == "\r" || (line[0] == '#' && !translations.empty()))
				endOfEntry();

			if (line[0] == '#')
				fuzzy = fuzzy || (line[1] == ',' && line.find("fuzzy") != std::string::npos);
			else if (Utils::String::startsWith(line, "msgctxt"))
			{
				current = &context;
				hasContext = true;
			}
			else if (Utils::String::startsWith(line, "msgid_plural"))
				current = &many;
			else if (Utils::String::startsWith(line, "msgid"))
				current = &text;
			else if (Utils::String::startsWith(line, "msgstr"))
			{
				translations.push_back("");
				current = &translations.back();
			}

			if (current != nullptr)
				*current += unquote(line);
		}
		endOfEntry();
	}

	// The names of the months and of the days: a line for each language, the one of English first
	void readCalendar(Catalog& catalog)
	{
		std::ifstream file(ResourceManager::getInstance()->getResourcePath(CALENDAR));
		for (std::string line; std::getline(file, line); )
		{
			const std::vector<std::string> columns = Utils::String::split(line, '\t');
			if (columns.size() < 5 || (columns[0] != "en" && columns[0] != catalog.folder))
				continue;

			catalog.months = Utils::String::split(columns[1], '|');
			catalog.shortMonths = Utils::String::split(columns[2], '|');
			catalog.days = Utils::String::split(columns[3], '|');
			catalog.shortDays = Utils::String::split(columns[4], '|');
		}
	}

	// The folder of the translation for a language ("es_AR"): its own, the one of the language whatever the country ("es"), or
	// the one for another country ("pt_AO" takes a "pt_..."). None for English, unless it is the one of the country.
	std::string folderOf(const std::string& root, const std::string& language)
	{
		const std::string base = language.substr(0, language.find_first_of("_-"));
		for (const std::string& name : { language, base })
			if (!name.empty() && Utils::FileSystem::isDirectory(root + "/" + name))
				return name;

		if (base.empty() || base == "en")
			return "";

		if (language == "zh_HK" || language == "zh_MO") // (traditional characters)
			return "zh_TW";

		std::vector<std::string> found;
		for (const auto& path : Utils::FileSystem::getDirContent(root))
			if (Utils::String::startsWith(Utils::FileSystem::getFileName(path), base + "_"))
				found.push_back(Utils::FileSystem::getFileName(path));

		return found.empty() ? "" : *std::min_element(found.cbegin(), found.cend());
	}
}

bool EsLocale::load()
{
	const std::string language = SystemConf::getInstance()->get("system.language");
	if (std::atomic_load(&sCatalog)->language == language)
		return false;

	auto catalog = std::make_shared<Catalog>();
	catalog->language = language;

	const std::string root = ResourceManager::getInstance()->getResourcePath(LANGUAGES);
	catalog->folder = folderOf(root, language);

	if (!catalog->folder.empty())
	{
		// (the options of the emulators may come with texts of their own)
		const std::string features = ResourceManager::getInstance()->getResourcePath(":/es_features.locale/" + catalog->folder + "/es-features.po");
		for (const std::string& path : { features, root + "/" + catalog->folder + "/LC_MESSAGES/emulationstation2.po" })
			if (Utils::FileSystem::exists(path))
				readTranslation(path, *catalog);
	}

	readCalendar(*catalog);

	LOG(LogInfo) << "Language: " << language << ", " << (catalog->folder.empty() ? "in English" : std::to_string(catalog->texts.size()) + " texts of " + catalog->folder);
	std::atomic_store(&sCatalog, std::shared_ptr<const Catalog>(catalog));
	return true;
}

std::string EsLocale::getText(const std::string& text)
{
	const auto catalog = std::atomic_load(&sCatalog);
	const auto it = catalog->texts.find(text);
	return it != catalog->texts.cend() ? it->second : text;
}

std::string EsLocale::getText(const std::string& context, const std::string& text)
{
	const auto catalog = std::atomic_load(&sCatalog);
	const auto it = catalog->texts.find(withContext(context, text));
	return it != catalog->texts.cend() ? it->second : getText(text);
}

std::string EsLocale::getText(const std::string& one, const std::string& many, int count)
{
	const auto catalog = std::atomic_load(&sCatalog);
	const auto it = catalog->texts.find(pluralForm(one, catalog->plural(count)));
	return it != catalog->texts.cend() ? it->second : count == 1 ? one : many;
}

std::string EsLocale::formatTime(const std::string& format, const struct tm& time)
{
	const auto catalog = std::atomic_load(&sCatalog);
	std::string withNames;
	for (size_t i = 0; i < format.size(); i++)
	{
		const char code = format[i] == '%' && i + 1 < format.size() ? format[i + 1] : '\0';
		const std::vector<std::string>* names = code == 'B' ? &catalog->months : code == 'b' ? &catalog->shortMonths : code == 'A' ? &catalog->days : code == 'a' ? &catalog->shortDays : nullptr;
		const size_t index = code == 'B' || code == 'b' ? time.tm_mon : time.tm_wday;

		if (names != nullptr && index < names->size())
			withNames += names->at(index);
		else if (code != '\0')
			withNames += format.substr(i, 2);
		else
			withNames += format[i];

		if (code != '\0')
			i++;
	}

	char buffer[256];
	return std::string(buffer, strftime(buffer, sizeof(buffer), withNames.c_str(), &time));
}

bool EsLocale::isRTL()
{
	const std::string folder = std::atomic_load(&sCatalog)->folder;
	return folder == "ar" || folder == "he" || Settings::ForceRTL();
}
