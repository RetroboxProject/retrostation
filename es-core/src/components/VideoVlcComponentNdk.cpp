// The part of VideoVlcComponent that decodes, for Android: the decoders of the system instead of libVLC.
//
// What is drawn, and how, is the component's (VideoVlcComponent.cpp, which leaves these functions out when it is
// built with ES_VIDEO_NDK): the player gives its frames as RGBA through the same three callbacks libVLC does.
// There is no sound yet.

#include "components/VideoVlcComponent.h"

#include "components/NdkVideoPlayer.h"
#include "AudioManager.h"
#include "ImageIO.h"
#include "PowerSaver.h"
#include "Settings.h"
#include "utils/FileSystemUtil.h"

#include <thread>

// The decoder is about to write a frame
static void* lock(void* data, void** pixels)
{
	VideoContext* c = (VideoContext*)data;

	int frame = (c->surfaceId ^ 1);

	c->mutexes[frame].lock();
	c->hasFrame[frame] = false;
	*pixels = c->surfaces[frame];
	return nullptr;
}

// It wrote it
static void unlock(void* data, void* /*id*/, void* const* /*pixels*/)
{
	VideoContext* c = (VideoContext*)data;

	int frame = (c->surfaceId ^ 1);

	c->surfaceId = frame;
	c->hasFrame[frame] = true;
	c->mutexes[frame].unlock();
}

// The frame can be shown: the first one starts the video
static void display(void* data, void* /*id*/)
{
	if (data == nullptr)
		return;

	VideoContext* c = (VideoContext*)data;
	if (c->component != nullptr && !c->component->isPlaying() && c->component->isWaitingForVideoToStart())
		c->component->onVideoStarted();
}

// The player stops on another thread: it may be waiting for a frame, and the screen should not wait for it
static void release_async(VideoContext* ctx, NdkVideoPlayer* player)
{
	if (ctx != nullptr)
		ctx->component = nullptr;

	std::thread([ctx, player]()
	{
		delete player; // joins its thread: nothing writes into the context after it
		delete ctx;
	}).detach();
}

void VideoVlcComponent::init()
{
}

void VideoVlcComponent::handleLooping()
{
	if (!mIsPlaying || mPlayer == nullptr || !mPlayer->ended())
		return;

	if (mLoops >= 0)
	{
		mCurrentLoop++;
		if (mCurrentLoop > mLoops)
		{
			stopVideo();

			mFadeIn = 0.0;
			mPlayingVideoPath = "";
			mVideoPath = "";
			return;
		}
	}

	if (mPlaylist != nullptr)
	{
		auto nextVideo = mPlaylist->getNextItem();
		if (!nextVideo.empty())
		{
			stopVideo();
			setVideo(nextVideo);
			return;
		}
		else
			mPlaylist = nullptr;
	}

	if (mVideoEnded != nullptr)
	{
		bool cont = mVideoEnded();
		if (!cont)
		{
			stopVideo();
			return;
		}
	}

	mPlayer->restart();
}

void VideoVlcComponent::onMediaParsed()
{
	mVideoWidth = 0;
	mVideoHeight = 0;

	NdkVideoPlayer::Info info;
	if (!NdkVideoPlayer::probe(mPlayingVideoPath, info))
		return; // no video track: the snapshot stays, and stopVideo() lets everything go

	mVideoWidth = info.width;
	mVideoHeight = info.height;

	if (Settings::getInstance()->getBool("OptimizeVideo"))
	{
		// Avoid videos bigger than resolution
		Vector2f maxSize(Renderer::getScreenWidth(), Renderer::getScreenHeight());

		if (!mTargetSize.empty() && (mTargetSize.x() < maxSize.x() || mTargetSize.y() < maxSize.y()))
			maxSize = mTargetSize;

		auto sz = ImageIO::adjustPictureSize(Vector2i(mVideoWidth, mVideoHeight), Vector2i(maxSize.x(), maxSize.y()), mTargetIsMin);
		if (sz.x() < mVideoWidth || sz.y() < mVideoHeight)
		{
			mVideoWidth = sz.x();
			mVideoHeight = sz.y();
		}
	}

	mContext = createContext();

	// the videos of a playlist begin with a fader: it is skipped
	const bool skipFader = mPlaylist != nullptr && mConfig.startDelay == 0 && !mConfig.showSnapshotDelay && !mConfig.showSnapshotNoVideo;

	// the sound, with the same rules as with libVLC
	const bool wantsAudio = getPlayAudio() && (mScreensaverMode || Settings::getInstance()->getBool("VideoAudio")) && !(mScreensaverMode && Settings::getInstance()->getBool("ScreenSaverVideoMute"));

	mPlayer = new NdkVideoPlayer(mPlayingVideoPath, (int)mVideoWidth, (int)mVideoHeight, skipFader ? 700000 : 0, wantsAudio, lock, unlock, display, (void*)mContext);

	// the music goes down while the video has sound
	mVideoHasAudio = wantsAudio && info.hasAudio;
	if (mVideoHasAudio)
		AudioManager::setVideoPlaying(true);
}

void VideoVlcComponent::startVideo()
{
	if (mIsPlaying)
		return;

	if (mVideoPath.empty())
	{
		stopVideo();
		return;
	}

	if (hasStoryBoard("", true) && mConfig.startDelay > 0)
		startStoryboard();

	mTexture = nullptr;
	mCurrentLoop = 0;
	mIsParsing = false;
	mPlayingVideoPath = mVideoPath;
	mMediaOpen = true;

	PowerSaver::pause();

	onMediaParsed();
}

void VideoVlcComponent::stopVideo()
{
	if (mPlayer == nullptr && !mMediaOpen && !mContext)
		return;

	mIsPlaying = false;
	mIsWaitingForVideoToStart = false;
	mStartDelayed = false;

	if (mPlayer != nullptr)
		release_async(mContext, mPlayer);
	else if (mContext)
		delete mContext;

	mPlayer = nullptr;
	mContext = nullptr;

	if (mVideoHasAudio)
	{
		mVideoHasAudio = false;
		AudioManager::setVideoPlaying(false);
	}

	if (mMediaOpen)
	{
		mMediaOpen = false;
		PowerSaver::resume();
	}

	if (mIsTopWindow) // Release texture memory -> except if mDisable by topWindow ( ex: menu was poped )
		mTexture = nullptr;
}

void VideoVlcComponent::pauseVideo()
{
	if (!mIsPlaying && !mIsWaitingForVideoToStart && !mStartDelayed)
		return;

	mIsPlaying = false;
	mIsWaitingForVideoToStart = false;
	mStartDelayed = false;

	if (mPlayer == nullptr)
		stopVideo();
	else
	{
		mPlayer->pause();
		PowerSaver::resume();

		if (mVideoHasAudio)
			AudioManager::setVideoPlaying(false);
	}
}

void VideoVlcComponent::resumeVideo()
{
	if (mIsPlaying)
		return;

	if (mPlayer == nullptr)
	{
		startVideoWithDelay();
		return;
	}

	mIsPlaying = true;
	mPlayer->resume();
	PowerSaver::pause();

	if (mVideoHasAudio)
		AudioManager::setVideoPlaying(true);
}

bool VideoVlcComponent::isPaused()
{
	return !mIsPlaying && !mIsWaitingForVideoToStart && !mStartDelayed && mMediaOpen;
}
