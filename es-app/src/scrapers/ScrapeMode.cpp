#include "scrapers/ScrapeMode.h"

#include <algorithm>
#include <cstdio>

#include "FileData.h"
#include "LocaleES.h"
#include "Settings.h"
#include "SystemData.h"
#include "scrapers/Scraper.h"
#include "scrapers/SteamGridDBApi.h"
#include "utils/FileSystemUtil.h"

namespace
{
	const char* const SCREENSCRAPER = "ScreenScraper";
	const char* const STEAMGRIDDB = "SteamGridDB";
	const char* const HYBRID_SEPARATOR = "+";

	// A media of the gamelist and what it takes to scrape it
	struct MediaSlot
	{
		MetaDataId id;
		int importType;                                      // MetaDataImportType
		std::vector<Scraper::ScraperMediaSource> sources;    // a scraper provides the slot if it supports any of them
	};

	const std::vector<MediaSlot>& getSlots()
	{
		typedef Scraper::ScraperMediaSource Source;

		static const std::vector<MediaSlot> slots =
		{
			{ MetaDataId::Image,     MetaDataImportType::IMAGE,     { Source::Screenshot, Source::TitleShot, Source::Mix } },
			{ MetaDataId::Thumbnail, MetaDataImportType::THUMB,     { Source::Box2d, Source::Box3d } },
			{ MetaDataId::Marquee,   MetaDataImportType::MARQUEE,   { Source::Marquee, Source::Wheel, Source::WheelHD } },
			{ MetaDataId::Icon,      MetaDataImportType::ICON,      { Source::Icon } },
			{ MetaDataId::Video,     MetaDataImportType::VIDEO,     { Source::Video } },
			{ MetaDataId::FanArt,    MetaDataImportType::FANART,    { Source::FanArt } },
			{ MetaDataId::BoxBack,   MetaDataImportType::BOXBACK,   { Source::BoxBack } },
			{ MetaDataId::Manual,    MetaDataImportType::MANUAL,    { Source::Manual } },
			{ MetaDataId::Map,       MetaDataImportType::MAP,       { Source::Map } },
			{ MetaDataId::TitleShot, MetaDataImportType::TITLESHOT, { Source::TitleShot } },
			{ MetaDataId::Cartridge, MetaDataImportType::CARTRIDGE, { Source::Cartridge } },
			{ MetaDataId::Bezel,     0,                             { Source::Bezel_16_9 } }
		};

		return slots;
	}

	const MediaSlot* findSlot(MetaDataId media)
	{
		for (const auto& slot : getSlots())
			if (slot.id == media)
				return &slot;

		return nullptr;
	}

	bool supportsSlot(Scraper* scraper, const MediaSlot& slot)
	{
		if (scraper == nullptr)
			return false;

		for (auto source : slot.sources)
			if (scraper->isMediaSupported(source))
				return true;

		return false;
	}

	std::string format(const std::string& pattern, const std::string& value)
	{
		char buffer[512];
		snprintf(buffer, sizeof(buffer), pattern.c_str(), value.c_str());
		return buffer;
	}

	bool isMissing(FileData* game, MetaDataId media)
	{
		std::string path = game->getMetadata(media);
		return path.empty() || !Utils::FileSystem::exists(path);
	}
}

ScrapeMode::ScrapeMode(const std::string& id, const std::string& metadataScraper, const std::string& imageScraper)
	: mId(id), mMetadataScraper(metadataScraper), mImageScraper(imageScraper)
{
}

const std::vector<ScrapeMode>& ScrapeMode::getAll()
{
	static std::vector<ScrapeMode> modes;
	if (!modes.empty())
		return modes;

	const bool hasImageScraper = Scraper::getScraper(STEAMGRIDDB) != nullptr;

	for (const auto& entry : Scraper::scrapers)
	{
		// The image scraper can't be used alone as a metadata scraper
		if (!entry.second->providesMetadata())
			continue;

		modes.push_back(ScrapeMode(entry.first, entry.first, ""));

		if (hasImageScraper && entry.second->canCombineWithImageScraper())
			modes.push_back(ScrapeMode(entry.first + HYBRID_SEPARATOR + STEAMGRIDDB, entry.first, STEAMGRIDDB));
	}

	if (hasImageScraper)
		modes.push_back(ScrapeMode(STEAMGRIDDB, "", STEAMGRIDDB));

	return modes;
}

const ScrapeMode* ScrapeMode::find(const std::string& id)
{
	for (const auto& mode : getAll())
		if (mode.mId == id)
			return &mode;

	return nullptr;
}

const ScrapeMode* ScrapeMode::current()
{
	const auto& modes = getAll();
	if (modes.empty())
		return nullptr;

	const ScrapeMode* mode = find(Settings::getInstance()->getString("Scraper"));
	return mode != nullptr ? mode : &modes.front();
}

Scraper* ScrapeMode::getMetadataScraper() const
{
	return mMetadataScraper.empty() ? nullptr : Scraper::getScraper(mMetadataScraper);
}

Scraper* ScrapeMode::getImageScraper() const
{
	return mImageScraper.empty() ? nullptr : Scraper::getScraper(mImageScraper);
}

std::string ScrapeMode::getLabel() const
{
	if (isImagesOnly())
		return _("STEAMGRIDDB (IMAGES ONLY)");

	if (usesImageScraper())
		return mMetadataScraper + " + " + mImageScraper;

	return mMetadataScraper;
}

std::string ScrapeMode::getDescription() const
{
	if (isImagesOnly())
		return _("BOX, ICON AND LOGO FROM STEAMGRIDDB. THE REST OF THE GAME IS NOT TOUCHED.");

	if (usesImageScraper())
		return format(_("%s FOR THE DATA AND MEDIA, STEAMGRIDDB FOR BOX, ICON AND LOGO."), mMetadataScraper);

	return format(_("EVERYTHING FROM %s."), mMetadataScraper);
}

std::string ScrapeMode::getScrapeDateName() const
{
	return isImagesOnly() ? mImageScraper : mMetadataScraper;
}

Scraper* ScrapeMode::getProvider(MetaDataId media) const
{
	const MediaSlot* slot = findSlot(media);
	if (slot == nullptr)
		return nullptr;

	Scraper* imageScraper = getImageScraper();
	if (supportsSlot(imageScraper, *slot))
		return imageScraper;

	Scraper* metadataScraper = getMetadataScraper();
	return supportsSlot(metadataScraper, *slot) ? metadataScraper : nullptr;
}

std::set<MetaDataId> ScrapeMode::getImageScraperMedia() const
{
	std::set<MetaDataId> media;

	Scraper* imageScraper = getImageScraper();
	if (imageScraper == nullptr)
		return media;

	for (const auto& slot : getSlots())
		if (supportsSlot(imageScraper, slot))
			media.insert(slot.id);

	return media;
}

bool ScrapeMode::supportsSystem(SystemData* system) const
{
	Scraper* metadataScraper = getMetadataScraper();
	if (metadataScraper != nullptr)
		return metadataScraper->isSupportedPlatform(system);

	Scraper* imageScraper = getImageScraper();
	return imageScraper != nullptr && imageScraper->isSupportedPlatform(system);
}

bool ScrapeMode::isMediaEnabled(MetaDataId media, const std::string& provider)
{
	Settings* settings = Settings::getInstance();

	const bool screenScraper = (provider == SCREENSCRAPER);
	const bool steamGridDb = (provider == STEAMGRIDDB);

	switch (media)
	{
	// ScreenScraper lets the user pick the kind of picture (or none); the other scrapers have a single one
	case MetaDataId::Image:
		return !screenScraper || !settings->getString("ScrapperImageSrc").empty();

	case MetaDataId::Thumbnail:
		if (steamGridDb)
			return SteamGridDB::isEnabled(SteamGridDB::AssetKind::Grid);

		return !screenScraper || !settings->getString("ScrapperThumbSrc").empty();

	case MetaDataId::Marquee:
		if (steamGridDb)
			return SteamGridDB::isEnabled(SteamGridDB::AssetKind::Logo);

		return !screenScraper || !settings->getString("ScrapperLogoSrc").empty();

	case MetaDataId::Icon:
		return steamGridDb && SteamGridDB::isEnabled(SteamGridDB::AssetKind::Icon);

	case MetaDataId::Video: return settings->getBool("ScrapeVideos");
	case MetaDataId::FanArt: return settings->getBool("ScrapeFanart");
	case MetaDataId::BoxBack: return settings->getBool("ScrapeBoxBack");
	case MetaDataId::Manual: return settings->getBool("ScrapeManual");
	case MetaDataId::Map: return settings->getBool("ScrapeMap");
	case MetaDataId::TitleShot: return settings->getBool("ScrapeTitleShot");
	case MetaDataId::Cartridge: return settings->getBool("ScrapeCartridge");
	case MetaDataId::Bezel: return settings->getBool("ScrapeBezel");

	default:
		return false;
	}
}

std::vector<MetaDataId> ScrapeMode::getEnabledMedia() const
{
	std::vector<MetaDataId> media;

	for (const auto& slot : getSlots())
	{
		Scraper* provider = getProvider(slot.id);
		if (provider != nullptr && isMediaEnabled(slot.id, Scraper::getScraperName(provider)))
			media.push_back(slot.id);
	}

	return media;
}

bool ScrapeMode::hasMissingMedia(FileData* game) const
{
	for (auto media : getEnabledMedia())
		if (isMissing(game, media))
			return true;

	return false;
}

bool ScrapeMode::hasAnyMedia(FileData* game) const
{
	for (auto media : getEnabledMedia())
		if (!isMissing(game, media))
			return true;

	return false;
}

int ScrapeMode::getImportTypes() const
{
	int types = 0;

	for (auto media : getEnabledMedia())
		types |= findSlot(media)->importType;

	return types;
}

int ScrapeMode::getThreadCount(std::string& error) const
{
	int threads = 0;

	for (Scraper* scraper : { getMetadataScraper(), getImageScraper() })
	{
		if (scraper == nullptr)
			continue;

		int count = scraper->getThreadCount(error);
		if (count < 0)
			return count;

		// The most restrictive scraper decides
		if (count > 0 && (threads == 0 || count < threads))
			threads = count;
	}

	return threads;
}
