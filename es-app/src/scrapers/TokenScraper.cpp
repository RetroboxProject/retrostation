#include "scrapers/TokenScraper.h"

#include <stdexcept>

#include "FileData.h"
#include "LocaleES.h"
#include "Log.h"
#include "SystemData.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"

#include <rapidjson/document.h>
#include <rapidjson/error/en.h>

bool TokenScraper::ensureToken()
{
	if (!mToken.empty() && Utils::Time::DateTime::now().elapsedSecondsSince(mTokenDate) < 1800) // make Token expire after 30mn
		return true;

	mToken = "";

	std::string token;
	if (!requestToken(token) || token.empty())
		return false;

	mToken = token;
	return true;
}

bool TokenScraper::beginSearch(const ScraperSearchParams& params)
{
	if (!ensureToken())
	{
		if (!params.isManualScrape)
			throw std::runtime_error(_("INVALID CREDENTIALS"));

		return false;
	}

	mTokenDate = Utils::Time::DateTime::now();
	return true;
}

bool TokenScraper::readToken(const std::string& url, HttpReqOptions& options, const char* member, std::string& token)
{
	HttpReq request(url, &options);
	if (!request.wait())
		return false;

	rapidjson::Document doc;
	const std::string json = request.getContent();
	doc.Parse(json.c_str());

	if (doc.HasParseError() || !doc.IsObject() || !doc.HasMember(member) || !doc[member].IsString())
		return false;

	token = doc[member].GetString();
	return true;
}

std::string TokenScraper::searchName(const ScraperSearchParams& params)
{
	if (!params.nameOverride.empty())
		return params.nameOverride;

	// (a file that says nothing of what it is, see FileData::isNamedByMetadata)
	return params.game->isNamedByMetadata() ? params.game->getCleanName() : Utils::String::removeParenthesis(Utils::FileSystem::getStem(params.game->getPath()));
}

bool TokenScraperRequest::parseResponse(const std::string& response, rapidjson::Document& doc, const char* who)
{
	doc.Parse(response.c_str());

	if (!doc.HasParseError())
		return true;

	const std::string err = std::string(who) + " - Error parsing JSON. \n\t" + rapidjson::GetParseError_En(doc.GetParseError());
	setError(err);
	LOG(LogError) << err;
	return false;
}
