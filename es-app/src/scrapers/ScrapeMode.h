#pragma once
#ifndef ES_APP_SCRAPERS_SCRAPE_MODE_H
#define ES_APP_SCRAPERS_SCRAPE_MODE_H

#include <set>
#include <string>
#include <vector>

#include "MetaData.h"

class FileData;
class Scraper;
class SystemData;

// A scrape mode says which scrapers take part in a scrape and what each one provides:
//
//   - the metadata scraper identifies the game and provides its text (name, description...) and the
//     media that the image scraper does not provide (screenshot, video, manual...). It can be absent.
//   - the image scraper (SteamGridDB) provides the box, the icon and the logo. It can be absent.
//
// The mode is what the user picks in "Scrape from" and in the single-game scrape menu. Its id is
// what the "Scraper" setting stores. For a plain scraper the id is the name of the scraper, so the
// values written by older versions ("ScreenScraper", "IGDB"...) are still valid modes:
//
//   ScreenScraper                 everything from ScreenScraper
//   ScreenScraper+SteamGridDB     ScreenScraper, but box, icon and logo from SteamGridDB
//   SteamGridDB                   box, icon and logo from SteamGridDB, nothing else is touched
//
// Only the scrapers that are built in appear: without ScreenScraper support the first two do not exist.
class ScrapeMode
{
public:
	// Modes available in this build, in menu order
	static const std::vector<ScrapeMode>& getAll();

	static const ScrapeMode* find(const std::string& id);

	// The mode of the "Scraper" setting; the first available mode if the setting holds an unknown value
	// (for example ScreenScraper in a build without it). Null only if no scraper is built in at all.
	static const ScrapeMode* current();

	const std::string& getId() const { return mId; }
	std::string getLabel() const;
	std::string getDescription() const;

	Scraper* getMetadataScraper() const;
	Scraper* getImageScraper() const;

	bool isImagesOnly() const { return mMetadataScraper.empty(); }
	bool usesImageScraper() const { return !mImageScraper.empty(); }

	// Name under which the scrape date of a game is recorded
	std::string getScrapeDateName() const;

	// The scraper that provides a media in this mode, or null if none does
	Scraper* getProvider(MetaDataId media) const;

	// The media the image scraper provides: the metadata scraper's version of them is discarded
	std::set<MetaDataId> getImageScraperMedia() const;

	// A mode can scrape a system when its metadata scraper knows the system (the image scraper accepts any)
	bool supportsSystem(SystemData* system) const;

	// Media this mode scrapes according to the settings, the ones the games are checked against
	std::vector<MetaDataId> getEnabledMedia() const;
	bool hasMissingMedia(FileData* game) const;
	bool hasAnyMedia(FileData* game) const;

	// Mask of MetaDataImportType: the media that MetaDataList::importScrappedMetadata accepts in this mode
	int getImportTypes() const;

	// Number of simultaneous games the scrapers of the mode accept; negative with an error message when
	// a scraper can't be used (missing credentials...)
	int getThreadCount(std::string& error) const;

	// Settings switch or type list that decides whether the media is scraped from its provider
	static bool isMediaEnabled(MetaDataId media, const std::string& provider);

private:
	ScrapeMode(const std::string& id, const std::string& metadataScraper, const std::string& imageScraper);

	std::string mId;
	std::string mMetadataScraper;
	std::string mImageScraper;
};

#endif // ES_APP_SCRAPERS_SCRAPE_MODE_H
