#ifndef ES_LOCALE_ES_H
#define ES_LOCALE_ES_H

#include <ctime>
#include <string>
#if __has_include(<libintl.h>)
#include <libintl.h> // (before its names are taken below, so that no other header brings it in later over them)
#endif

#include "utils/StringUtil.h"

// The language of the interface: the one of the setting system.language or, without it, the one of the system.
//
// The texts are read here from the files of the translators (locale/lang/<language>/LC_MESSAGES/*.po) on every system, so
// that any language can be used, whether the system has it installed or not. What has no translation stays in English.
class EsLocale
{
public:
	// Reads the texts of the language that is set now. False when it is the one that was there already.
	static bool load();

	static std::string getText(const std::string& text);
	static std::string getText(const std::string& context, const std::string& text);
	static std::string getText(const std::string& one, const std::string& many, int count);

	// strftime, with the names of the days and of the months in the language of the interface
	static std::string formatTime(const std::string& format, const struct tm& time);

	static bool isRTL();
};

#undef gettext
#undef ngettext
#undef pgettext

// (tools of gettext, as xgettext, know the texts to translate by these names)
#define _(text) EsLocale::getText(text)
#define ngettext(one, many, count) EsLocale::getText(one, many, (int)(count)).c_str()
#define pgettext(context, text) EsLocale::getText(std::string(context), std::string(text))

#ifdef WIN32
#define _U(x) Utils::String::convertFromWideString(L ## x)
#else
#define _U(x) x
#endif

#endif // ES_LOCALE_ES_H
