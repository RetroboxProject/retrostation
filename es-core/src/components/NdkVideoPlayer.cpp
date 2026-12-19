#include "components/NdkVideoPlayer.h"

#include "Log.h"

#include <android/native_window.h>
#include <fcntl.h>
#include <media/NdkImage.h>
#include <media/NdkImageReader.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaExtractor.h>
#include <media/NdkMediaFormat.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <vector>

namespace
{
	typedef std::chrono::steady_clock Clock;

	// A frame later than this is not shown
	const int64_t MAX_LATE_US = 150 * 1000;

	// The file, open for the extractor (which wants the descriptor, not the path)
	struct Source
	{
		int fd = -1;
		AMediaExtractor* extractor = nullptr;

		~Source()
		{
			if (extractor != nullptr)
				AMediaExtractor_delete(extractor);
			if (fd >= 0)
				close(fd);
		}

		bool open(const std::string& path)
		{
			fd = ::open(path.c_str(), O_RDONLY);
			if (fd < 0)
				return false;

			struct stat st;
			if (fstat(fd, &st) != 0 || st.st_size <= 0)
				return false;

			extractor = AMediaExtractor_new();
			if (extractor == nullptr)
				return false;

			return AMediaExtractor_setDataSourceFd(extractor, fd, 0, st.st_size) == AMEDIA_OK;
		}
	};

	inline uint8_t clamp8(int v)
	{
		return (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
	}

	// YUV 4:2:0 (any layout: the planes say their strides) to RGBA, nearest neighbour (it also scales down)
	void convert(AImage* image, uint8_t* out, int outWidth, int outHeight)
	{
		int32_t srcWidth = 0, srcHeight = 0;
		AImage_getWidth(image, &srcWidth);
		AImage_getHeight(image, &srcHeight);
		if (srcWidth <= 0 || srcHeight <= 0)
			return;

		uint8_t* planes[3] = { nullptr, nullptr, nullptr };
		int32_t rowStride[3] = { 0, 0, 0 };
		int32_t pixelStride[3] = { 1, 1, 1 };
		int length = 0;

		for (int i = 0; i < 3; i++)
		{
			if (AImage_getPlaneData(image, i, &planes[i], &length) != AMEDIA_OK || planes[i] == nullptr)
				return;

			AImage_getPlaneRowStride(image, i, &rowStride[i]);
			AImage_getPlanePixelStride(image, i, &pixelStride[i]);
		}

		// BT.709 for HD, BT.601 for the rest (limited range both)
		const bool hd = srcHeight >= 720;
		const int crv = hd ? 459 : 409;
		const int cgu = hd ? 55 : 100;
		const int cgv = hd ? 136 : 208;
		const int cbu = hd ? 541 : 516;

		std::vector<int> sx(outWidth);
		for (int x = 0; x < outWidth; x++)
			sx[x] = (int)((int64_t)x * srcWidth / outWidth);

		for (int y = 0; y < outHeight; y++)
		{
			const int sy = (int)((int64_t)y * srcHeight / outHeight);

			const uint8_t* yRow = planes[0] + (size_t)sy * rowStride[0];
			const uint8_t* uRow = planes[1] + (size_t)(sy >> 1) * rowStride[1];
			const uint8_t* vRow = planes[2] + (size_t)(sy >> 1) * rowStride[2];

			uint8_t* dst = out + (size_t)y * outWidth * 4;

			for (int x = 0; x < outWidth; x++)
			{
				const int px = sx[x];
				const int c = 298 * ((int)yRow[px * pixelStride[0]] - 16);
				const int d = (int)uRow[(px >> 1) * pixelStride[1]] - 128;
				const int e = (int)vRow[(px >> 1) * pixelStride[2]] - 128;

				dst[0] = clamp8((c + crv * e + 128) >> 8);
				dst[1] = clamp8((c - cgu * d - cgv * e + 128) >> 8);
				dst[2] = clamp8((c + cbu * d + 128) >> 8);
				dst[3] = 255;
				dst += 4;
			}
		}
	}
}

bool NdkVideoPlayer::probe(const std::string& path, Info& info)
{
	Source source;
	if (!source.open(path))
		return false;

	info = Info();

	const size_t tracks = AMediaExtractor_getTrackCount(source.extractor);
	for (size_t i = 0; i < tracks; i++)
	{
		AMediaFormat* format = AMediaExtractor_getTrackFormat(source.extractor, i);
		if (format == nullptr)
			continue;

		const char* mime = nullptr;
		if (AMediaFormat_getString(format, AMEDIAFORMAT_KEY_MIME, &mime) && mime != nullptr)
		{
			if (strncmp(mime, "video/", 6) == 0 && info.width == 0)
			{
				AMediaFormat_getInt32(format, AMEDIAFORMAT_KEY_WIDTH, &info.width);
				AMediaFormat_getInt32(format, AMEDIAFORMAT_KEY_HEIGHT, &info.height);
			}
			else if (strncmp(mime, "audio/", 6) == 0)
				info.hasAudio = true;
		}

		AMediaFormat_delete(format);
	}

	return info.width > 0 && info.height > 0;
}

NdkVideoPlayer::NdkVideoPlayer(const std::string& path, int outWidth, int outHeight, int64_t startUs, LockFn lock, UnlockFn unlock, DisplayFn display, void* data)
	: mPath(path), mOutWidth(outWidth), mOutHeight(outHeight), mStartUs(startUs),
	  mLock(lock), mUnlock(unlock), mDisplay(display), mData(data),
	  mStop(false), mPaused(false), mRestart(false), mEnded(false), mFailed(false)
{
	mThread = std::thread([this] { run(); });
}

NdkVideoPlayer::~NdkVideoPlayer()
{
	mStop = true;

	if (mThread.joinable())
		mThread.join();
}

void NdkVideoPlayer::run()
{
	Source source;
	if (!source.open(mPath))
	{
		LOG(LogError) << "NdkVideoPlayer: cannot open " << mPath;
		mFailed = true;
		return;
	}

	// The video track
	AMediaFormat* format = nullptr;
	const char* mime = nullptr;
	const size_t tracks = AMediaExtractor_getTrackCount(source.extractor);
	for (size_t i = 0; i < tracks && format == nullptr; i++)
	{
		AMediaFormat* candidate = AMediaExtractor_getTrackFormat(source.extractor, i);
		const char* candidateMime = nullptr;

		if (candidate != nullptr && AMediaFormat_getString(candidate, AMEDIAFORMAT_KEY_MIME, &candidateMime) && candidateMime != nullptr && strncmp(candidateMime, "video/", 6) == 0)
		{
			AMediaExtractor_selectTrack(source.extractor, i);
			format = candidate;
			mime = candidateMime;
		}
		else if (candidate != nullptr)
			AMediaFormat_delete(candidate);
	}

	if (format == nullptr)
	{
		mFailed = true;
		return;
	}

	int32_t width = 0, height = 0;
	AMediaFormat_getInt32(format, AMEDIAFORMAT_KEY_WIDTH, &width);
	AMediaFormat_getInt32(format, AMEDIAFORMAT_KEY_HEIGHT, &height);

	// The decoder writes its frames into this reader, which gives them to us with the layout of its planes
	AImageReader* reader = nullptr;
	ANativeWindow* window = nullptr;
	AMediaCodec* codec = nullptr;
	bool started = false;

	if (AImageReader_new(width, height, AIMAGE_FORMAT_YUV_420_888, 4, &reader) == AMEDIA_OK && reader != nullptr && AImageReader_getWindow(reader, &window) == AMEDIA_OK)
		codec = AMediaCodec_createDecoderByType(mime);

	if (codec != nullptr && AMediaCodec_configure(codec, format, window, nullptr, 0) == AMEDIA_OK && AMediaCodec_start(codec) == AMEDIA_OK)
		started = true;

	if (!started)
	{
		LOG(LogError) << "NdkVideoPlayer: no decoder for " << mPath;
		mFailed = true;
	}

	bool inputDone = false;
	bool outputDone = false;
	bool clockSet = false;
	Clock::time_point clockStart;
	int64_t clockPts = 0;

	auto rewind = [&]()
	{
		AMediaExtractor_seekTo(source.extractor, mStartUs, AMEDIAEXTRACTOR_SEEK_CLOSEST_SYNC);
		AMediaCodec_flush(codec);
		inputDone = false;
		outputDone = false;
		clockSet = false;
		mEnded = false;
	};

	if (started && mStartUs > 0)
		AMediaExtractor_seekTo(source.extractor, mStartUs, AMEDIAEXTRACTOR_SEEK_CLOSEST_SYNC);

	while (started && !mStop)
	{
		if (mRestart.exchange(false))
			rewind();

		if (mPaused || (inputDone && outputDone))
		{
			clockSet = false; // the time stopped does not count
			std::this_thread::sleep_for(std::chrono::milliseconds(10));
			continue;
		}

		if (!inputDone)
		{
			const ssize_t index = AMediaCodec_dequeueInputBuffer(codec, 0);
			if (index >= 0)
			{
				size_t capacity = 0;
				uint8_t* buffer = AMediaCodec_getInputBuffer(codec, index, &capacity);
				const ssize_t size = buffer != nullptr ? AMediaExtractor_readSampleData(source.extractor, buffer, capacity) : -1;

				if (size < 0)
				{
					AMediaCodec_queueInputBuffer(codec, index, 0, 0, 0, AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM);
					inputDone = true;
				}
				else
				{
					AMediaCodec_queueInputBuffer(codec, index, 0, size, AMediaExtractor_getSampleTime(source.extractor), 0);
					AMediaExtractor_advance(source.extractor);
				}
			}
		}

		AMediaCodecBufferInfo info;
		const ssize_t out = AMediaCodec_dequeueOutputBuffer(codec, &info, 5000);
		if (out < 0)
			continue; // no output yet (or its format changed: the reader knows the layout of every frame)

		const bool eos = (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) != 0;
		bool show = info.size > 0;

		if (show)
		{
			// the frames go out at their time
			if (!clockSet)
			{
				clockStart = Clock::now();
				clockPts = info.presentationTimeUs;
				clockSet = true;
			}

			const Clock::time_point due = clockStart + std::chrono::microseconds(info.presentationTimeUs - clockPts);
			while (!mStop && !mPaused && Clock::now() < due)
				std::this_thread::sleep_for(std::min<Clock::duration>(due - Clock::now(), std::chrono::milliseconds(10)));

			if (Clock::now() - due > std::chrono::microseconds(MAX_LATE_US))
				show = false;
		}

		AMediaCodec_releaseOutputBuffer(codec, out, show);

		if (show && !mStop)
		{
			AImage* image = nullptr;

			// the frame reaches the reader a moment after it is released
			for (int tries = 0; tries < 25 && !mStop; tries++)
			{
				if (AImageReader_acquireLatestImage(reader, &image) == AMEDIA_OK && image != nullptr)
					break;

				image = nullptr;
				std::this_thread::sleep_for(std::chrono::milliseconds(2));
			}

			if (image != nullptr)
			{
				void* pixels = nullptr;
				mLock(mData, &pixels);
				if (pixels != nullptr)
					convert(image, (uint8_t*)pixels, mOutWidth, mOutHeight);
				mUnlock(mData, nullptr, nullptr);
				mDisplay(mData, nullptr);

				AImage_delete(image);
			}
		}

		if (eos)
		{
			outputDone = true;
			mEnded = true;
		}
	}

	if (codec != nullptr)
	{
		if (started)
			AMediaCodec_stop(codec);
		AMediaCodec_delete(codec);
	}

	if (reader != nullptr)
		AImageReader_delete(reader);

	AMediaFormat_delete(format);
}
