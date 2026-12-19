#include "components/NdkVideoPlayer.h"

#include "Log.h"

#include <aaudio/AAudio.h>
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


	// The sound goes out through AAudio. It takes what it can (no waiting) and the rest stays here
	class AudioSink
	{
	public:
		~AudioSink() { close(); }

		// Opens the stream if it is not (false: it cannot be)
		bool ensureOpen()
		{
			if (mStream != nullptr)
				return true;

			if (mRate <= 0 || mChannels <= 0 || mFailed)
				return false;

			AAudioStreamBuilder* builder = nullptr;
			if (AAudio_createStreamBuilder(&builder) != AAUDIO_OK || builder == nullptr)
			{
				mFailed = true;
				return false;
			}

			AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
			AAudioStreamBuilder_setSampleRate(builder, mRate);
			AAudioStreamBuilder_setChannelCount(builder, mChannels);
			AAudioStreamBuilder_setFormat(builder, mFloat ? AAUDIO_FORMAT_PCM_FLOAT : AAUDIO_FORMAT_PCM_I16);
			AAudioStreamBuilder_setUsage(builder, AAUDIO_USAGE_MEDIA);

			const aaudio_result_t result = AAudioStreamBuilder_openStream(builder, &mStream);
			AAudioStreamBuilder_delete(builder);

			if (result != AAUDIO_OK || mStream == nullptr)
			{
				LOG(LogError) << "NdkVideoPlayer: cannot open the audio (" << AAudio_convertResultToText(result) << ", " << mRate << " Hz, " << mChannels << " channels)";
				mStream = nullptr;
				mFailed = true;
				return false;
			}

			mBytesPerFrame = mChannels * (mFloat ? 4 : 2);
			if (!mPaused)
				AAudioStream_requestStart(mStream);

			return true;
		}

		// The format of what the decoder gives (the stream is opened again if it changes)
		void setFormat(int rate, int channels, bool isFloat)
		{
			if (rate == mRate && channels == mChannels && isFloat == mFloat)
				return;

			close();
			mRate = rate;
			mChannels = channels;
			mFloat = isFloat;
		}

		void close()
		{
			if (mStream != nullptr)
			{
				AAudioStream_requestStop(mStream);
				AAudioStream_close(mStream);
				mStream = nullptr;
			}

			clear();
		}

		// What was not played yet is dropped (the stream stays as it is, or closed: it opens again with the next data)
		void clear()
		{
			mPending.clear();
			mOffset = 0;
		}

		void setPaused(bool paused)
		{
			mPaused = paused;
			if (mStream == nullptr)
				return;

			if (paused)
				AAudioStream_requestPause(mStream);
			else
				AAudioStream_requestStart(mStream);
		}

		void push(const uint8_t* data, size_t size)
		{
			mPending.insert(mPending.end(), data, data + size);
		}

		// Gives the stream what it accepts without waiting
		void flush()
		{
			if (mStream == nullptr || mPaused || mOffset >= mPending.size())
				return;

			const int32_t frames = (int32_t)((mPending.size() - mOffset) / mBytesPerFrame);
			if (frames > 0)
			{
				const aaudio_result_t written = AAudioStream_write(mStream, mPending.data() + mOffset, frames, 0);
				if (written > 0)
					mOffset += (size_t)written * mBytesPerFrame;
				else if (written < 0)
				{
					LOG(LogError) << "NdkVideoPlayer: audio lost (" << AAudio_convertResultToText(written) << ")";
					mFailed = true;
					close();
					return;
				}
			}

			if (mOffset >= mPending.size())
				clear();
			else if (mOffset > (1u << 20))
			{
				mPending.erase(mPending.begin(), mPending.begin() + mOffset);
				mOffset = 0;
			}
		}

		// Seconds of sound that wait here to be accepted
		double pendingSeconds() const
		{
			if (mRate <= 0 || mBytesPerFrame <= 0)
				return 0;

			return (double)(mPending.size() - mOffset) / mBytesPerFrame / mRate;
		}

		bool failed() const { return mFailed; }

	private:
		AAudioStream* mStream = nullptr;
		int mRate = 0;
		int mChannels = 0;
		int mBytesPerFrame = 4;
		bool mFloat = false;
		bool mPaused = false;
		bool mFailed = false;

		std::vector<uint8_t> mPending;
		size_t mOffset = 0;
	};

	// The most sound waiting to be played that the decoder is allowed to produce ahead
	const double MAX_AUDIO_AHEAD_SECONDS = 2.0;

	// The sound of a decoder's output format: false if it has none of what is needed
	bool audioFormatOf(AMediaFormat* format, int& rate, int& channels, bool& isFloat)
	{
		int32_t r = 0, c = 0, encoding = 2; // 2: ENCODING_PCM_16BIT, 4: ENCODING_PCM_FLOAT
		if (!AMediaFormat_getInt32(format, AMEDIAFORMAT_KEY_SAMPLE_RATE, &r) || !AMediaFormat_getInt32(format, AMEDIAFORMAT_KEY_CHANNEL_COUNT, &c) || r <= 0 || c <= 0)
			return false;

		AMediaFormat_getInt32(format, "pcm-encoding", &encoding);
		rate = r;
		channels = c;
		isFloat = encoding == 4;
		return true;
	}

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

NdkVideoPlayer::NdkVideoPlayer(const std::string& path, int outWidth, int outHeight, int64_t startUs, bool playAudio, LockFn lock, UnlockFn unlock, DisplayFn display, void* data)
	: mPath(path), mOutWidth(outWidth), mOutHeight(outHeight), mStartUs(startUs), mPlayAudio(playAudio),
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

	// The first video track, and the first audio one if the sound is wanted
	AMediaFormat* format = nullptr;
	const char* mime = nullptr;
	AMediaFormat* audioFormat = nullptr;
	const char* audioMime = nullptr;
	int videoTrack = -1;
	int audioTrack = -1;

	const size_t tracks = AMediaExtractor_getTrackCount(source.extractor);
	for (size_t i = 0; i < tracks; i++)
	{
		AMediaFormat* candidate = AMediaExtractor_getTrackFormat(source.extractor, i);
		const char* candidateMime = nullptr;
		bool used = false;

		if (candidate != nullptr && AMediaFormat_getString(candidate, AMEDIAFORMAT_KEY_MIME, &candidateMime) && candidateMime != nullptr)
		{
			if (format == nullptr && strncmp(candidateMime, "video/", 6) == 0)
			{
				format = candidate;
				mime = candidateMime;
				videoTrack = (int)i;
				used = true;
			}
			else if (mPlayAudio && audioFormat == nullptr && strncmp(candidateMime, "audio/", 6) == 0)
			{
				audioFormat = candidate;
				audioMime = candidateMime;
				audioTrack = (int)i;
				used = true;
			}
		}

		if (candidate != nullptr && !used)
			AMediaFormat_delete(candidate);
	}

	if (format == nullptr)
	{
		if (audioFormat != nullptr)
			AMediaFormat_delete(audioFormat);

		mFailed = true;
		return;
	}

	AMediaExtractor_selectTrack(source.extractor, videoTrack);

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

	// The sound: without a decoder (or without a way out) the video plays mute
	AMediaCodec* audioCodec = nullptr;
	AudioSink audio;
	bool audioEnabled = false;

	if (started && audioFormat != nullptr)
	{
		audioCodec = AMediaCodec_createDecoderByType(audioMime);
		if (audioCodec != nullptr && AMediaCodec_configure(audioCodec, audioFormat, nullptr, nullptr, 0) == AMEDIA_OK && AMediaCodec_start(audioCodec) == AMEDIA_OK)
		{
			int rate = 0, channels = 0;
			bool isFloat = false;
			if (audioFormatOf(audioFormat, rate, channels, isFloat))
				audio.setFormat(rate, channels, false); // (until the decoder says what it gives)

			AMediaExtractor_selectTrack(source.extractor, audioTrack);
			audioEnabled = true;
		}
		else
		{
			LOG(LogWarning) << "NdkVideoPlayer: no audio decoder for " << mPath << ", it plays mute";
			if (audioCodec != nullptr)
			{
				AMediaCodec_delete(audioCodec);
				audioCodec = nullptr;
			}
		}
	}

	bool extractorDone = false;   // there are no more samples to read
	bool videoEosSent = false;    // the end was told to the decoders
	bool audioEosSent = false;
	bool outputDone = false;      // the video decoder gave its last frame
	bool audioOutputDone = false;
	bool clockSet = false;
	bool audioPaused = false;
	Clock::time_point clockStart;
	int64_t clockPts = 0;

	// One sample from the file to the decoder it belongs to. False: nothing was moved now
	auto feedOne = [&]() -> bool
	{
		if (extractorDone)
		{
			bool sent = false;
			if (!videoEosSent)
			{
				const ssize_t index = AMediaCodec_dequeueInputBuffer(codec, 0);
				if (index >= 0)
				{
					AMediaCodec_queueInputBuffer(codec, index, 0, 0, 0, AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM);
					videoEosSent = true;
					sent = true;
				}
			}

			if (audioEnabled && !audioEosSent)
			{
				const ssize_t index = AMediaCodec_dequeueInputBuffer(audioCodec, 0);
				if (index >= 0)
				{
					AMediaCodec_queueInputBuffer(audioCodec, index, 0, 0, 0, AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM);
					audioEosSent = true;
					sent = true;
				}
			}

			return sent;
		}

		const int track = AMediaExtractor_getSampleTrackIndex(source.extractor);
		if (track < 0)
		{
			extractorDone = true;
			return true;
		}

		AMediaCodec* target = track == videoTrack ? codec : (track == audioTrack && audioEnabled ? audioCodec : nullptr);
		if (target == nullptr)
		{
			AMediaExtractor_advance(source.extractor); // a track nobody wants
			return true;
		}

		const ssize_t index = AMediaCodec_dequeueInputBuffer(target, 0);
		if (index < 0)
			return false;

		size_t capacity = 0;
		uint8_t* buffer = AMediaCodec_getInputBuffer(target, index, &capacity);
		const ssize_t size = buffer != nullptr ? AMediaExtractor_readSampleData(source.extractor, buffer, capacity) : -1;

		if (size < 0)
		{
			// the buffer is given back as the end of this decoder's stream
			AMediaCodec_queueInputBuffer(target, index, 0, 0, 0, AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM);
			(target == codec ? videoEosSent : audioEosSent) = true;
			extractorDone = true;
			return true;
		}

		AMediaCodec_queueInputBuffer(target, index, 0, size, AMediaExtractor_getSampleTime(source.extractor), 0);
		AMediaExtractor_advance(source.extractor);
		return true;
	};

	// What the sound decoder has, to the stream
	auto drainAudio = [&]()
	{
		if (!audioEnabled)
			return;

		audio.flush();

		while (!audioOutputDone && audio.pendingSeconds() < MAX_AUDIO_AHEAD_SECONDS)
		{
			AMediaCodecBufferInfo info;
			const ssize_t out = AMediaCodec_dequeueOutputBuffer(audioCodec, &info, 0);

			if (out == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED)
			{
				AMediaFormat* changed = AMediaCodec_getOutputFormat(audioCodec);
				if (changed != nullptr)
				{
					int rate = 0, channels = 0;
					bool isFloat = false;
					if (audioFormatOf(changed, rate, channels, isFloat))
						audio.setFormat(rate, channels, isFloat);

					AMediaFormat_delete(changed);
				}
				continue;
			}

			if (out < 0)
				break;

			if (info.size > 0 && audio.ensureOpen())
			{
				size_t capacity = 0;
				const uint8_t* data = AMediaCodec_getOutputBuffer(audioCodec, out, &capacity);
				if (data != nullptr && (size_t)(info.offset + info.size) <= capacity)
					audio.push(data + info.offset, (size_t)info.size);
			}

			if (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM)
				audioOutputDone = true;

			AMediaCodec_releaseOutputBuffer(audioCodec, out, false);
		}

		audio.flush();

		if (audio.failed())
		{
			// the picture goes on without it
			audioEnabled = false;
			audio.close();
		}
	};

	// What keeps the sound alive while the picture waits for its time
	auto pump = [&]()
	{
		for (int i = 0; i < 4 && feedOne(); i++)
			;

		drainAudio();
	};

	auto rewind = [&]()
	{
		AMediaExtractor_seekTo(source.extractor, mStartUs, AMEDIAEXTRACTOR_SEEK_CLOSEST_SYNC);
		AMediaCodec_flush(codec);

		if (audioEnabled)
		{
			AMediaCodec_flush(audioCodec);
			audio.close(); // (what the stream still held would be heard after the restart; it opens again with the next data)
		}

		extractorDone = false;
		videoEosSent = false;
		audioEosSent = false;
		outputDone = false;
		audioOutputDone = false;
		clockSet = false;
		mEnded = false;
	};

	if (started && mStartUs > 0)
		AMediaExtractor_seekTo(source.extractor, mStartUs, AMEDIAEXTRACTOR_SEEK_CLOSEST_SYNC);

	while (started && !mStop)
	{
		if (mRestart.exchange(false))
			rewind();

		if (audioEnabled && audioPaused != mPaused.load())
		{
			audioPaused = mPaused;
			audio.setPaused(audioPaused);
		}

		if (mPaused)
		{
			clockSet = false; // the time stopped does not count
			std::this_thread::sleep_for(std::chrono::milliseconds(10));
			continue;
		}

		if (outputDone)
		{
			// the picture is over: what is left of the sound plays out
			drainAudio();
			std::this_thread::sleep_for(std::chrono::milliseconds(10));
			continue;
		}

		pump();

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
			{
				pump();
				std::this_thread::sleep_for(std::min<Clock::duration>(due - Clock::now(), std::chrono::milliseconds(4)));
			}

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

	audio.close();

	if (audioCodec != nullptr)
	{
		AMediaCodec_stop(audioCodec);
		AMediaCodec_delete(audioCodec);
	}

	if (codec != nullptr)
	{
		if (started)
			AMediaCodec_stop(codec);
		AMediaCodec_delete(codec);
	}

	if (reader != nullptr)
		AImageReader_delete(reader);

	if (audioFormat != nullptr)
		AMediaFormat_delete(audioFormat);

	AMediaFormat_delete(format);
}
