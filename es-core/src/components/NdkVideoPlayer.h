#pragma once
#ifndef ES_CORE_COMPONENTS_NDK_VIDEO_PLAYER_H
#define ES_CORE_COMPONENTS_NDK_VIDEO_PLAYER_H

// Plays the picture of a video with the decoders of Android (MediaCodec, through the NDK).
//
// The frames come out as RGBA into the same two surfaces VideoVlcComponent gets from libVLC: the callbacks are
// the ones of libVLC (lock, unlock, display), so the component renders them as it always did.
// It does not play the sound yet.

#include <atomic>
#include <cstdint>
#include <string>
#include <thread>

class NdkVideoPlayer
{
public:
	typedef void* (*LockFn)(void* data, void** pixels);
	typedef void (*UnlockFn)(void* data, void* id, void* const* pixels);
	typedef void (*DisplayFn)(void* data, void* id);

	struct Info
	{
		int width = 0;
		int height = 0;
		bool hasAudio = false;
	};

	// The size of the first video track of the file (false if there is none, or it cannot be read)
	static bool probe(const std::string& path, Info& info);

	// The frames are delivered scaled to outWidth x outHeight. The thread starts at once, playing
	// (with its sound if playAudio is set and the file has any)
	NdkVideoPlayer(const std::string& path, int outWidth, int outHeight, int64_t startUs, bool playAudio, LockFn lock, UnlockFn unlock, DisplayFn display, void* data);

	// Stops the thread (and waits for it)
	~NdkVideoPlayer();

	void pause() { mPaused = true; }
	void resume() { mPaused = false; }

	// Plays it again from the start
	void restart() { mRestart = true; }

	bool ended() const { return mEnded; }
	bool failed() const { return mFailed; }

private:
	void run();

	std::string mPath;
	int mOutWidth;
	int mOutHeight;
	int64_t mStartUs;
	bool mPlayAudio;

	LockFn mLock;
	UnlockFn mUnlock;
	DisplayFn mDisplay;
	void* mData;

	std::atomic<bool> mStop;
	std::atomic<bool> mPaused;
	std::atomic<bool> mRestart;
	std::atomic<bool> mEnded;
	std::atomic<bool> mFailed;

	std::thread mThread;
};

#endif // ES_CORE_COMPONENTS_NDK_VIDEO_PLAYER_H
