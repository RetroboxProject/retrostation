#include "Sound.h"

#include "AudioManager.h"
#include "Log.h"
#include "Settings.h"
#include "ThemeData.h"
#include "resources/ResourceManager.h"
#include "utils/FileSystemUtil.h"

std::map< std::string, std::shared_ptr<Sound> > Sound::sMap;

std::shared_ptr<Sound> Sound::get(const std::string& path)
{
	std::string file = ResourceManager::getInstance()->getResourcePath(path);

	auto it = sMap.find(file);
	if (it != sMap.cend())
		return it->second;

	std::shared_ptr<Sound> sound = std::shared_ptr<Sound>(new Sound(file));

	if (AudioManager::isInitialized())
	{
		AudioManager::getInstance()->registerSound(sound);
		sMap[file] = sound;
	}

	return sound;
}

static unsigned int sNavigations = 0;

unsigned int Sound::navigations()
{
	return sNavigations;
}

// The sound that the theme has for a move, if it has one: the themes give their lists one for when they move, and their views
// sounds by name
static std::string themeSound(Sound::Nav sound)
{
	struct Source { const char* view; const char* element; const char* type; const char* property; };
	static const Source sources[] = { // (in the order of Sound::Nav)
		{ "system", "systemcarousel", "carousel", "scrollSound" }, { "basic", "quicksysselect", "sound", "path" }, { "basic", "menuOpen", "sound", "path" },
		{ "basic", "back", "sound", "path" }, { "basic", "gamelist", "textlist", "scrollSound" }, { "basic", "favorite", "sound", "path" },
		{ "basic", "launch", "sound", "path" } };

	const ThemeData* theme = ThemeData::getDefaultTheme();
	if (theme == nullptr)
		return "";

	const Source& source = sources[(int)sound];
	for (const char* view : { source.view, "detailed" })
	{
		const ThemeData::ThemeElement* elem = theme->getElement(view, source.element, source.type);
		if (elem != nullptr && elem->has(source.property))
		{
			const std::string path = elem->get<std::string>(source.property);
			if (Utils::FileSystem::exists(path))
				return path;
		}
	}

	return "";
}

void Sound::navigation(Nav sound)
{
	sNavigations++;

	static const char* const files[] = { ":/sounds/systembrowse.wav", ":/sounds/quicksysselect.wav", ":/sounds/select.wav", ":/sounds/back.wav",
		":/sounds/scroll.wav", ":/sounds/favorite.wav", ":/sounds/launch.wav" };

	const std::string themed = themeSound(sound);
	Sound::get(themed.empty() ? files[(int)sound] : themed)->play();
}

std::shared_ptr<Sound> Sound::getFromTheme(const std::shared_ptr<ThemeData>& theme, const std::string& view, const std::string& element)
{
	LOG(LogInfo) << " req sound [" << view << "." << element << "]";

	const ThemeData::ThemeElement* elem = theme->getElement(view, element, "sound");
	if (!elem || !elem->has("path"))
	{
		// the theme has none: the default one of the frontend, if there is a file for it
		// (resources/sounds/<element>.wav), else silence
		LOG(LogInfo) << "   (missing: default)";
		return get(":/sounds/" + element + ".wav");
	}

	return get(elem->get<std::string>("path"));
}

Sound::Sound(const std::string & path) : mSampleData(NULL), mPlayingChannel(-1)
{
	loadFile(path);
}

Sound::~Sound()
{
	deinit();
}

void Sound::loadFile(const std::string & path)
{
	mPath = path;
	init();
}

void Sound::init()
{
	deinit();

	if (!AudioManager::isInitialized())
		return;

	if (mPath.empty() || !Utils::FileSystem::exists(mPath))
		return;

	if (!Settings::getInstance()->getBool("EnableSounds"))
		return;

	//load wav file via SDL
	mSampleData = Mix_LoadWAV(mPath.c_str());
	if (mSampleData == nullptr)
	{
		LOG(LogError) << "Error loading sound \"" << mPath << "\"!\n" << "	" << SDL_GetError();
		return;
	}
}

void Sound::deinit()
{
	if (mSampleData == nullptr)
		return;

	stop();
	Mix_FreeChunk(mSampleData);
	mSampleData = nullptr;	
}

void Sound::play()
{
	if (mSampleData == nullptr)
		return;

	if (!Settings::getInstance()->getBool("EnableSounds"))
		return;

	mPlayingChannel = Mix_PlayChannel(-1, mSampleData, 0);
	if (mPlayingChannel < 0)
		LOG(LogWarning) << "Cannot play \"" << mPath << "\": " << Mix_GetError();
}

bool Sound::isPlaying() const
{	
	return (mPlayingChannel >= 0);
}

void Sound::stop()
{
	if (mPlayingChannel < 0)
		return;

	//Mix_HaltChannel(mPlayingChannel);
	mPlayingChannel = -1;
}
