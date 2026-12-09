#pragma once
#ifndef ES_APP_SCRAPERS_SCRAPE_PLAN_H
#define ES_APP_SCRAPERS_SCRAPE_PLAN_H

#include <set>
#include <string>
#include <vector>

#include "MetaData.h"
#include "scrapers/Scraper.h"

class FileData;
class SystemData;

// What a scrape takes from where. Every resource of a game (name, description, box art, logo, video...)
// has exactly one source chosen by the user, or none: a scrape never touches a resource set to "none".
//
// A source is a scraper, optionally with the kind of picture the scraper has to return for the resource
// (ScreenScraper offers a screenshot, two mixes, a 2D box... for the main image). It is stored in the
// setting "ScrapeFrom<Key>" of the resource as "<Scraper>" or "<Scraper>:<picture>", or "none".
//
// The plan derives from those choices which scrapers take part in a scrape and which resources each of
// them is responsible for. The settings that the scrapers themselves read (ScrapperImageSrc,
// ScrapeVideos...) are kept in sync with it by applyLegacySettings().
struct ScrapeResource
{
	enum class Group
	{
		Text,
		Pictures,
		Extras
	};

	MetaDataId id;
	std::string key;      // setting suffix and stable name
	std::string label;
	Group group;
};

struct ScrapeSource
{
	std::string value;    // what the setting holds: "ScreenScraper", "ScreenScraper:mixrbv2"; empty: none
	std::string label;
	std::string provider; // name of the scraper; empty: none
	std::string picture;  // code of the kind of picture ("ss", "mixrbv2", "box-2D"...), if the resource has several

	bool isNone() const { return provider.empty(); }
};

namespace ScrapePlan
{
	// All the resources, in the order of the settings screen
	const std::vector<ScrapeResource>& getResources();

	// The sources that can provide the resource in this build ("none" is always possible and not listed)
	std::vector<ScrapeSource> getSources(const ScrapeResource& resource);

	// The source of the resource: the one chosen by the user or, until one is chosen, a default that matches
	// what older versions scraped
	ScrapeSource getSelected(const ScrapeResource& resource);
	void setSelected(const ScrapeResource& resource, const std::string& value);

	// Writes the settings that the scrapers read from the choices of the plan. Call it before a scrape
	void applyLegacySettings();

	// Scrapers that take part in the scrape, in the order they run: the ones that identify the game first,
	// the media-only ones last. With a system, only those that know it.
	std::vector<std::string> getProviders(SystemData* system = nullptr);

	// The resources the plan takes from a scraper
	std::set<MetaDataId> getOwned(const std::string& provider);

	// Resources taken from any scraper, optionally only the ones that are files
	std::set<MetaDataId> getSelectedIds();
	std::set<MetaDataId> getSelectedMedia();

	bool isEmpty();

	// Name under which the scrape date of a game is recorded (the scraper that identifies the game)
	std::string getScrapeDateName();

	// Does the game lack some / all of the given media files?
	bool hasMissingMedia(FileData* game, const std::set<MetaDataId>& media);
	bool hasAnyMedia(FileData* game, const std::set<MetaDataId>& media);

	// Number of simultaneous games the scrapers of the plan accept; negative with an error message when
	// a scraper can't be used (missing credentials...)
	int getThreadCount(std::string& error);

	// Does any scraper of the plan know the system?
	bool supportsSystem(SystemData* system);
}

#endif // ES_APP_SCRAPERS_SCRAPE_PLAN_H
