#include "scrapers/ScrapePlan.h"

#include "scrapers/TileArtScrape.h"

#include <algorithm>

#include "FileData.h"
#include "LocaleES.h"
#include "Settings.h"
#include "SystemData.h"
#include "scrapers/SteamGridDBApi.h"
#include "views/AppsView.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"

namespace
{
	typedef Scraper::ScraperMediaSource Media;

	const char* const NO_SOURCE = "none";
	const char* const SETTING_PREFIX = "ScrapeFrom";
	const char* const IGDB = "IGDB";
	const char* const STEAMGRIDDB = "SteamGridDB";
	const char* const LIBRETRO = "Libretro";

	// A kind of picture a scraper may be asked for
	struct Picture
	{
		const char* code;  // what ScrapperImageSrc and the like hold
		Media media;       // what the scraper must support
		const char* label;
	};

	// Resource of the gamelist: where it is scraped from and what is needed from a scraper to provide it
	struct ResourceInfo
	{
		ScrapeResource resource;
		std::vector<Media> media;       // a scraper provides the resource if it supports any of them (empty: any scraper)
		std::vector<Picture> pictures;  // the kinds of picture, for the resources that have several
		const char* legacySetting;      // setting the scrapers read: a string for pictures, a switch for the rest
	};

	std::vector<Picture> getImagePictures()
	{
		return {
			{ "ss",       Media::Screenshot, "SCREENSHOT" },
			{ "sstitle",  Media::TitleShot,  "TITLE SCREEN" },
			{ "mixrbv1",  Media::Mix,        "MIX V1" },
			{ "mixrbv2",  Media::Mix,        "MIX V2" },
			{ "box-2D",   Media::Box2d,      "BOX 2D" },
			{ "box-3D",   Media::Box3d,      "BOX 3D" },
			{ "fanart",   Media::FanArt,     "FAN ART" }
		};
	}

	const std::vector<ResourceInfo>& getInfos()
	{
		typedef ScrapeResource::Group Group;

		static const std::vector<ResourceInfo> infos =
		{
			{ { MetaDataId::Name,        "Name",        _("NAME"),         Group::Text },     {}, {}, nullptr },
			{ { MetaDataId::Desc,        "Description", _("DESCRIPTION"),  Group::Text },     {}, {}, nullptr },
			{ { MetaDataId::ReleaseDate, "ReleaseDate", _("RELEASE DATE"), Group::Text },     {}, {}, nullptr },
			{ { MetaDataId::Developer,   "Developer",   _("DEVELOPER"),    Group::Text },     {}, {}, nullptr },
			{ { MetaDataId::Publisher,   "Publisher",   _("PUBLISHER"),    Group::Text },     {}, {}, nullptr },
			{ { MetaDataId::Genre,       "Genre",       _("GENRE"),        Group::Text },     {}, {}, nullptr },
			{ { MetaDataId::Players,     "Players",     _("PLAYERS"),      Group::Text },     {}, {}, nullptr },
			{ { MetaDataId::Rating,      "Rating",      _("COMMUNITY RATING"), Group::Text }, { Media::Ratings }, {}, "ScrapeRatings" },

			{ { MetaDataId::Image,     "Image",     _("IMAGE"),    Group::Pictures }, { Media::Screenshot, Media::TitleShot, Media::Mix }, getImagePictures(), "ScrapperImageSrc" },
			{ { MetaDataId::Thumbnail, "Thumbnail", _("BOX ART"),  Group::Pictures }, { Media::Box2d, Media::Box3d },
				{ { "box-2D", Media::Box2d, "BOX 2D" }, { "box-3D", Media::Box3d, "BOX 3D" } }, "ScrapperThumbSrc" },
			{ { MetaDataId::Marquee,   "Marquee",   _("LOGO"),     Group::Pictures }, { Media::Marquee, Media::Wheel, Media::WheelHD },
				{ { "wheel-hd", Media::WheelHD, "HD WHEEL" }, { "wheel", Media::Wheel, "WHEEL" }, { "marquee", Media::Marquee, "MARQUEE" } }, "ScrapperLogoSrc" },
			{ { MetaDataId::Icon,      "Icon",      _("ICON"),     Group::Pictures }, { Media::Icon }, {}, nullptr },
			// (in the media folder of the frontend, for the wide tiles of Home)
			{ { MetaDataId::FrontHero, "Hero",      _("HERO"),     Group::Pictures }, { Media::Hero }, {}, nullptr },

			{ { MetaDataId::Video,     "Video",     _("VIDEO"),        Group::Extras }, { Media::Video },      {}, "ScrapeVideos" },
			{ { MetaDataId::FanArt,    "FanArt",    _("FAN ART"),      Group::Extras }, { Media::FanArt },     {}, "ScrapeFanart" },
			{ { MetaDataId::BoxBack,   "BoxBack",   _("BOX BACKSIDE"), Group::Extras }, { Media::BoxBack },    {}, "ScrapeBoxBack" },
			{ { MetaDataId::Manual,    "Manual",    _("MANUAL"),       Group::Extras }, { Media::Manual },     {}, "ScrapeManual" },
			{ { MetaDataId::Map,       "Map",       _("MAP"),          Group::Extras }, { Media::Map },        {}, "ScrapeMap" },
			{ { MetaDataId::TitleShot, "TitleShot", _("TITLE SCREEN"), Group::Extras }, { Media::TitleShot },  {}, "ScrapeTitleShot" },
			// These two are kept in the media folder of the frontend, apart from the image of the game (see TileArtScrape)
			{ { MetaDataId::FrontScreenshot, "FrontScreenshot", _("SCREENSHOT"),      Group::Extras }, { Media::Screenshot }, {}, "ScrapeFrontScreenshot" },
			{ { MetaDataId::FrontMedia,      "FrontMedia",      _("PHYSICAL MEDIA"),  Group::Extras }, { Media::Cartridge },  {}, "ScrapeFrontMedia" },
			{ { MetaDataId::Bezel,     "Bezel",     _("BEZEL (16:9)"), Group::Extras }, { Media::Bezel_16_9 }, {}, "ScrapeBezel" }
		};

		return infos;
	}

	const ResourceInfo* findInfo(const ScrapeResource& resource)
	{
		for (const auto& info : getInfos())
			if (info.resource.id == resource.id)
				return &info;

		return nullptr;
	}

	bool isMediaResource(MetaDataId id)
	{
		return id == MetaDataId::Image || id == MetaDataId::Thumbnail || id == MetaDataId::Marquee || id == MetaDataId::Icon ||
			id == MetaDataId::Video || id == MetaDataId::FanArt || id == MetaDataId::BoxBack || id == MetaDataId::Manual ||
			id == MetaDataId::Map || id == MetaDataId::TitleShot || id == MetaDataId::Cartridge || id == MetaDataId::Bezel ||
			*frontendMediaKind(id);
	}

	// IGDB, SteamGridDB and libretro return what they have; the other scrapers look for the picture the settings ask for
	bool honorsPictureChoice(const std::string& provider)
	{
		return provider != IGDB && provider != STEAMGRIDDB && provider != LIBRETRO;
	}

	bool supportsAny(Scraper* scraper, const std::vector<Media>& media)
	{
		if (media.empty())
			return true;

		for (auto source : media)
			if (scraper->isMediaSupported(source))
				return true;

		return false;
	}

	ScrapeSource makeSource(const std::string& provider, const std::string& picture, const std::string& pictureLabel)
	{
		ScrapeSource source;
		source.provider = provider;
		source.picture = picture;
		source.value = picture.empty() ? provider : provider + ":" + picture;
		source.label = Utils::String::toUpper(provider);

		if (!pictureLabel.empty())
			source.label += " - " + _(pictureLabel.c_str());

		return source;
	}

	std::string getSettingName(const ScrapeResource& resource)
	{
		return std::string(SETTING_PREFIX) + resource.key;
	}

	std::string getDefaultProvider()
	{
		for (const auto& entry : Scraper::scrapers)
			if (entry.second->providesMetadata())
				return entry.first;

		return std::string();
	}

	// What a version without per-resource sources scraped: everything from the scraper of reference, with
	// the pictures and extras that the settings asked for
	ScrapeSource getDefault(const ResourceInfo& info, const std::vector<ScrapeSource>& sources)
	{
		const std::string provider = getDefaultProvider();
		Settings* settings = Settings::getInstance();

		std::vector<ScrapeSource> candidates;
		for (const auto& source : sources)
			if (source.provider == provider)
				candidates.push_back(source);

		if (candidates.empty())
			return ScrapeSource();

		if (info.resource.id == MetaDataId::Icon)
			return ScrapeSource();

		if (info.legacySetting != nullptr && !info.pictures.empty())
		{
			const std::string code = settings->getString(info.legacySetting);
			for (const auto& candidate : candidates)
				if (candidate.picture == code)
					return candidate;

			return ScrapeSource();
		}

		// Extras are off unless asked for; the text of the game and the rating are on
		if (info.legacySetting != nullptr && !settings->getBool(info.legacySetting))
			return ScrapeSource();

		return candidates.front();
	}
}

namespace ScrapePlan
{
	const std::vector<ScrapeResource>& getResources()
	{
		static std::vector<ScrapeResource> resources;
		if (resources.empty())
			for (const auto& info : getInfos())
				resources.push_back(info.resource);

		return resources;
	}

	std::vector<ScrapeSource> getSources(const ScrapeResource& resource)
	{
		std::vector<ScrapeSource> sources;

		const ResourceInfo* info = findInfo(resource);
		if (info == nullptr)
			return sources;

		const bool isText = !isMediaResource(resource.id);

		for (const auto& entry : Scraper::scrapers)
		{
			Scraper* scraper = entry.second;
			const std::string& name = entry.first;

			// Text needs a scraper that identifies the game
			if (isText && !scraper->providesMetadata())
				continue;

			if (name == STEAMGRIDDB)
			{
				SteamGridDB::AssetKind kind;
				if (SteamGridDB::getKind(resource.id, kind))
					sources.push_back(makeSource(name, "", ""));

				continue;
			}

			if (!supportsAny(scraper, info->media))
				continue;

			if (info->pictures.empty() || !honorsPictureChoice(name))
			{
				sources.push_back(makeSource(name, "", ""));
				continue;
			}

			for (const auto& picture : info->pictures)
				if (scraper->isMediaSupported(picture.media))
					sources.push_back(makeSource(name, picture.code, picture.label));
		}

		return sources;
	}

	ScrapeSource getSelected(const ScrapeResource& resource)
	{
		const ResourceInfo* info = findInfo(resource);
		if (info == nullptr)
			return ScrapeSource();

		const std::vector<ScrapeSource> sources = getSources(resource);
		const std::string value = Settings::getInstance()->getString(getSettingName(resource));

		if (value.empty())
			return getDefault(*info, sources);

		for (const auto& source : sources)
			if (source.value == value)
				return source;

		// "none", or a source that this build does not have
		return ScrapeSource();
	}

	void setSelected(const ScrapeResource& resource, const std::string& value)
	{
		Settings::getInstance()->setString(getSettingName(resource), value.empty() ? NO_SOURCE : value);
	}

	void applyLegacySettings()
	{
		Settings* settings = Settings::getInstance();

		for (const auto& info : getInfos())
		{
			if (info.legacySetting == nullptr)
				continue;

			const ScrapeSource source = getSelected(info.resource);

			if (!info.pictures.empty())
				settings->setString(info.legacySetting, honorsPictureChoice(source.provider) ? source.picture : "");
			else
				settings->setBool(info.legacySetting, !source.isNone());
		}
	}

	std::vector<std::string> getProviders(SystemData* system)
	{
		std::set<std::string> used;
		for (const auto& resource : getResources())
		{
			const ScrapeSource source = getSelected(resource);
			if (!source.isNone())
				used.insert(source.provider);
		}

		// The registry order puts the media-only scrapers last
		std::vector<std::string> providers;
		for (const auto& entry : Scraper::scrapers)
		{
			if (used.count(entry.first) == 0)
				continue;

			if (system != nullptr && !entry.second->isSupportedPlatform(system))
				continue;

			providers.push_back(entry.first);
		}

		return providers;
	}

	std::set<MetaDataId> getOwned(const std::string& provider)
	{
		std::set<MetaDataId> owned;

		for (const auto& resource : getResources())
			if (getSelected(resource).provider == provider)
				owned.insert(resource.id);

		return owned;
	}

	std::set<MetaDataId> getSelectedIds()
	{
		std::set<MetaDataId> ids;

		for (const auto& resource : getResources())
			if (!getSelected(resource).isNone())
				ids.insert(resource.id);

		return ids;
	}

	std::set<MetaDataId> getSelectedMedia()
	{
		std::set<MetaDataId> media;

		for (auto id : getSelectedIds())
			if (isMediaResource(id))
				media.insert(id);

		return media;
	}

	bool isEmpty()
	{
		return getSelectedIds().empty();
	}

	std::string getScrapeDateName()
	{
		for (const auto& name : getProviders())
		{
			Scraper* scraper = Scraper::getScraper(name);
			if (scraper != nullptr && scraper->providesMetadata())
				return name;
		}

		const auto providers = getProviders();
		return providers.empty() ? std::string() : providers.front();
	}

	namespace
	{
		bool isMissing(FileData* game, MetaDataId media)
		{
			const std::string path = TileArtScrape::currentMedia(game, media);
			return path.empty() || !Utils::FileSystem::exists(path);
		}
	}

	bool hasMissingMedia(FileData* game, const std::set<MetaDataId>& selected)
	{
		for (auto media : selected)
			if (isMissing(game, media))
				return true;

		return false;
	}

	bool hasAnyMedia(FileData* game, const std::set<MetaDataId>& selected)
	{
		for (auto media : selected)
			if (!isMissing(game, media))
				return true;

		return false;
	}

	int getThreadCount(std::string& error)
	{
		int threads = 0;

		for (const auto& name : getProviders())
		{
			Scraper* scraper = Scraper::getScraper(name);
			if (scraper == nullptr)
				continue;

			const int count = scraper->getThreadCount(error);
			if (count < 0)
				return count;

			// The most restrictive scraper decides
			if (count > 0 && (threads == 0 || count < threads))
				threads = count;
		}

		return threads;
	}

	bool supportsSystem(SystemData* system)
	{
		// The apps have no game to find: they are given an icon and a banner one by one (TileArtScrape::scrapeApp)
		const auto& apps = AppsView::appSystems();
		if (system != nullptr && std::find(apps.begin(), apps.end(), system->getName()) != apps.end())
			return false;

		return !getProviders(system).empty();
	}
}
