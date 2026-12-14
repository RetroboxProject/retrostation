#pragma once
#ifndef ES_CORE_AUDIO_MANAGER_H
#define ES_CORE_AUDIO_MANAGER_H

#include <SDL_audio.h>
#include <memory>
#include <vector>
#include "SDL_mixer.h"
#include <string> 
#include <iostream> 
#include <deque>
#include <math.h>
#include <mutex>

class Sound;
class MusicService;
class ThemeData;

class AudioManager
{	
private:
	AudioManager();

	static std::vector<std::shared_ptr<Sound>> sSoundVector;
	static AudioManager* sInstance;
	
	Mix_Music* mCurrentMusic; 
	void getMusicIn(const std::string &path, std::vector<std::string>& all_matching_files); 
	void playMusic(const std::string& path);
	static void musicEnd_callback();	

	std::string mSystemName;			// Per system music folder
	std::string mCurrentSong;			// Song name displayed in pop-ups
	std::string mCurrentSongTitle;		// The same, split for the control center
	std::string mCurrentSongArtist;
	std::string mCurrentThemeMusicDirectory;
	std::string mCurrentMusicPath;                  //  Stores the full path of the currently playing song
	std::deque<std::string> mLastPlayed;            // Stores recently played songs

	bool		mInitialized;
	std::string	mPlayingSystemThemeSong;

public:
	static AudioManager* getInstance();
	static bool isInitialized();
	
	void init();
	void deinit();

	void registerSound(std::shared_ptr<Sound> & sound);
	void unregisterSound(std::shared_ptr<Sound> & sound);

	void play();
	std::string getCurrentSongPath() const;
	void stop();

	void playRandomMusic(bool continueIfPlaying = true);
	void stopMusic(bool fadeOut=true);
	
	inline const std::string getSongName() const { return mCurrentSong; }
	inline const std::string getSongImage() const { return mCurrentSongImage; }

	// What plays, for the control center : read from the web server thread
	struct MusicInfo
	{
		std::string source;		// the service id, empty for local files
		std::string sourceName;
		std::string context;	// playlist or radio genre
		std::string title;
		std::string artist;
		std::string album;
		std::string cover;		// a local file or an url
		bool playing = false;
		bool paused = false;
		bool live = false;
		int position = 0;		// seconds
		int duration = 0;
	};

	MusicInfo getMusicInfo();

	// audio.source changed : the previous source stops, the new one starts (or is waited for)
	void changeSource();

	void togglePause();

	// Silences what ES plays while its window is not focused. The music is paused rather
	// than stopped, so it goes on where it was. A stream kept on purpose through the games
	// (see prepareGameLaunch) is left alone.
	void setSuspended(bool suspended)
	{
		if (!suspended && !mSuspended)
			return; // nothing to undo

		if (suspended && mSuspended && mPausedByFocus)
			return; // already silent: this is asked on every frame while a game is open

		std::unique_lock<std::recursive_mutex> lock(mSongLock);

		if (suspended)
		{
			if (mStreaming && mKeepStreaming)
				return;

			if (isSongPlaying() && !getMusicInfo().paused)
			{
				togglePause();
				mPausedByFocus = true;
			}

			mSuspended = true;
		}
		else
		{
			if (mPausedByFocus && getMusicInfo().paused)
				togglePause();

			mPausedByFocus = false;
			mSuspended = false;
		}
	}

	// A game takes the screen: the music fades to silence in `ms` and stops for good (a stream
	// too, unless it was kept on purpose for the games), and nothing starts it again until
	// allowMusic(true). The sounds of ES are not touched: they are not music.
	void fadeOutAndHold(int ms);
	void allowMusic(bool allowed);
	bool musicAllowed() const { return mMusicAllowed; }
	void updateFade(int deltaMs); // the fade goes on with the frames

	void nextSong();
	void previousSong();

	// Streams keep playing through games when the user wants it, at their own volume
	void prepareGameLaunch();
	static int streamVolume(int linearVolume);

	// Why the streaming service gave the music back to the local files, once
	std::string takeStreamError();

	bool songNameChanged() { return mSongNameChanged; }
	void resetSongNameChangedFlag() { mSongNameChanged = false; }
	
	inline bool isSongPlaying() { return mCurrentMusic != NULL || mStreaming; }
	inline bool isStreaming() { return mStreaming; }

	void changePlaylist(const std::shared_ptr<ThemeData>& theme, bool force = false);

	virtual ~AudioManager();

	float mMusicVolume;
	int mVideoPlaying;

	static void setVideoPlaying(bool state);
	static void update(int deltaTime);

	static int getMaxMusicVolume();

	//  New function to get the full path of the currently playing song

private:
	void playSong(const std::string& song);
	void setSongName(const std::string& song, const std::string& title = "", const std::string& artist = "");
	void setSongNameFromFile(const std::string& path);
	void addLastPlayed(const std::string& newSong, int totalMusic);
	bool songWasPlayedRecently(const std::string& song);
	bool playStreamMusic(bool continueIfPlaying);
	void updateStreamMusic();

	void setSongImage(const std::string& image);
	MusicService* activeStream();
	bool waitingForStream();

	bool mSongNameChanged;
	bool mStreaming;
	bool mKeepStreaming;
	unsigned int mStreamWaitStart;	// when ES started waiting for the selected service to answer
	bool mStreamFallback;			// gave up waiting, the local music plays
	std::recursive_mutex mSongLock;
	MusicService* mStreamService;
	std::string mCurrentSongImage;
	std::string mStreamError;
	bool mMusicAllowed = true;		// false while a game is open: the music stays off
	int mFadeTotal = 0;				// the fade out in course (ms), and what is left of it
	int mFadeLeft = 0;
	int mFadeStreamBase = 0;
	bool mSuspended = false;		// the window is not focused: nothing plays
	bool mPausedByFocus = false;	// the music was paused because of that, and only then it is resumed
};

#endif // ES_CORE_AUDIO_MANAGER_H
