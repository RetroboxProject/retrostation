#pragma once

#include <mutex>
#include <string>
#include "GuiComponent.h"

class ImageComponent;
class TextComponent;
class Window;

// Base of every on-screen notification (OSD): downloads, scrapers, volume, track changes,
// controllers connecting... Icon (or image) on the left, up to three lines of text and an
// optional progress bar. What is in progress and the volume sit on the corner chosen in the "OsdPosition"
// setting; the messages (information, errors, the song) come down from the top, in the middle.
class AsyncNotificationComponent : public GuiComponent
{
	friend class Window;

protected:
	AsyncNotificationComponent(Window* window, bool actionLine = true);
	~AsyncNotificationComponent();

public:
	void update(int deltaTime) override;
	void render(const Transform4x4f& parentTrans) override;

	void updateTitle(const std::string text);
	void updateText(const std::string text, const std::string action = "");
	void updatePercent(int percent);

	// A task that goes on in the background (a download, the scraper, the indexing): on Android the system can show it in its
	// notifications (setting "AndroidNotifications"), and then nothing of it is drawn here
	void setTask();
	bool isInSystem() const { return mTaskId != 0; }
	// takes that notification away, until there is something new to tell of the task
	void clearTask();
	// what came of it: a message here (`say`), and a notification of Android when the app is not what is seen
	void report(const std::string& message, bool say = true);

	// glyph of the icon font shown on the left, or an image that takes its place
	void setIcon(const std::string& glyph);
	void setImage(const std::string& path);

	// a toast closes by itself after the given time (ms), and is only as wide as its text
	void setToast(int duration);
	// meter layout (volume): only the icon, a bar and the value in the text line, at the width of a normal notification
	void setMeter(bool meter);
	// shows it again for a full duration (used when the same toast gets new data)
	void refresh(int duration);

	void setTag(const std::string& tag) { mTag = tag; }
	const std::string& getTag() const { return mTag; }
	bool isToast() const { return mDuration > 0; }
	bool isCentered() const { return isToast() && !mMeter; }

	float getFading() { return mFadeOut; }
	bool isClosing() { return mClosing; };
	bool isRunning() { return mRunning; };
	void close();

private:
	void layout();
	void post();

	static const int LINES = 3;

	TextComponent* mIcon;
	ImageComponent* mImage;
	TextComponent* mLines[LINES]; // title, text, action

	std::string mNextLines[LINES];
	std::string mNextIcon;
	std::string mNextImage;
	std::string mShownImage;
	std::string mTag;

	std::mutex mMutex;

	int mPercent;
	int mTaskId = 0; // of its notification of Android (0: it is drawn here)
	bool mDirty;
	float mMinTextWidth;
	float mStdTextWidth;
	bool mMeter;
	float mBarY;
	float mBarW;
	float mBarH;
	float mBarX;

	bool mRunning;
	bool mClosing;
	float mFadeOut;
	int mFadeTime;
	int mFadeOutOpacity;
	int mDuration;
	int mLife;
	int mReadTime = 0; // what its scrolling texts need to be read to the end (ms)

	Vector2f mFullSize;
};
