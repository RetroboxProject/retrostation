#pragma once
#ifndef ES_CORE_SOUND_H
#define ES_CORE_SOUND_H

#include "SDL_mixer.h"
#include <map>
#include <memory>
#include <string>

class ThemeData;

class Sound
{
	std::string mPath;
	Mix_Chunk* mSampleData;
	int mPlayingChannel;

public:
	static std::shared_ptr<Sound> get(const std::string& path);
	// The sounds of moving through the frontend, the ones of a theme of ES-DE (resources/sounds): the same ones in every
	// view and menu, so that every move, step forward and step back has its own
	enum class Nav { SystemBrowse, QuickSysSelect, Select, Back, Scroll, Favorite, Launch };
	static void navigation(Nav sound);
	static unsigned int navigations(); // how many there have been: whether something had its own

	static std::shared_ptr<Sound> getFromTheme(const std::shared_ptr<ThemeData>& theme, const std::string& view, const std::string& elem);

	~Sound();

	void init();
	void deinit();

	void loadFile(const std::string & path);

	void play();
	bool isPlaying() const;
	void stop();

private:
	Sound(const std::string & path = "");
	static std::map< std::string, std::shared_ptr<Sound> > sMap;
};

#endif // ES_CORE_SOUND_H
