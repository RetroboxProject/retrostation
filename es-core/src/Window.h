#pragma once
#ifndef ES_CORE_WINDOW_H
#define ES_CORE_WInDOW_H

#include "Fling.h"
#include "HelpPrompt.h"
#include "InputConfig.h"
#include "Settings.h"
#include "math/Vector2f.h"
#include "math/Vector2i.h"
#include <memory>
#include <functional>

class FileData;
class Font;
class GuiComponent;
class HelpComponent;
class ImageComponent;
class InputConfig;
class TextCache;
class Transform4x4f;
struct HelpStyle;
class TextureResource;
class AsyncNotificationComponent;
class ThemeData;
class TextComponent;
class ControllerActivityComponent;
class VolumeInfoComponent;
class BatteryIndicatorComponent;
class Splash;
class IBindable;

class Window
{
public:
	class ScreenSaver {
	public:
		virtual void startScreenSaver() = 0;
		virtual void stopScreenSaver() = 0;
		virtual void nextVideo() = 0;
		virtual void renderScreenSaver() = 0;
		virtual bool allowSleep() = 0;
		virtual void update(int deltaTime) = 0;
		virtual bool isScreenSaverActive() = 0;
		virtual int getNextUpdateTimeout() = 0; // ms until what it shows changes (0: it is always changing, or there is none)
		virtual FileData* getCurrentGame() = 0;
		virtual void launchGame() = 0;
		virtual void resetCounts() = 0;
		// true while the screensaver hides everything behind black (so leaving it fades back in)
		virtual bool isBlackScreen() { return false; }
	};

	Window();
	~Window();

	void pushGui(GuiComponent* gui);
	void displayNotificationMessage(std::string message, int duration = -1, const std::string& image = "");
	void removeGui(GuiComponent* gui);
	GuiComponent* peekGui();
	inline int getGuiStackSize() { return (int)mGuiStack.size(); }

	void textInput(const char* text);
	void input(InputConfig* config, Input input);
	// What has no controller presses a button (or a key), or lets it go: a click on the help, the right one, the back of Android.
	// (A click on what is chosen is not a button: see choose)
	void pressButton(const std::string& name, bool down);
	void update(int deltaTime);
	void render();

	bool init(bool initRenderer = true, bool initInputManager = true);
	void deinit(bool deinitRenderer = true);

	void normalizeNextUpdate();

	inline bool isSleeping() const { return mSleeping; }
	
	// Splash screen
	std::string getCustomSplashScreenImage();
	void setCustomSplashScreen(std::string imagePath, std::string customText, IBindable* bindable = nullptr);
	void renderSplashScreen(std::string text, float percent = -1, float opacity = 1);
	void renderSplashScreen(float opacity = 1, bool swapBuffers = true);
	void closeSplashScreen();

	void renderHelpPromptsEarly(const Transform4x4f& transform, unsigned char opacity = 255); // used to render HelpPrompts before a fade
	void renderMenuFade(const Transform4x4f& transform); // what the theme puts behind its menus, over what is drawn
	void setHelpPrompts(const std::vector<HelpPrompt>& prompts, const HelpStyle& style);

	void setScreenSaver(ScreenSaver* screenSaver) { mScreenSaver = screenSaver; }
	int nextScreenSaverUpdate() { return mScreenSaver == nullptr ? 0 : mScreenSaver->getNextUpdateTimeout(); }

	void stopNotificationPopups();

	void startScreenSaver();
	bool cancelScreenSaver();
	void renderScreenSaver();

	// Shows the window from black: a black layer over everything that fades away. Used when
	// ES comes back (focus regained, game over, black screensaver left).
	void fadeFromBlack(float milliseconds = 0); // 0: the usual time
	bool isFadingFromBlack() const { return mFadeFromBlack > 0.0f; }

	// Fades the screen to black, at the pace it fades back in, and keeps it black: the wait of
	// a game that is starting. It is shown again (from black) when the window gets the focus
	// back, with releaseBlack, or after timeoutMs with the window focused and nothing taking
	// over (0: never). The fade is drawn right here, so what follows (the launch) may block.
	void fadeToBlackNow(int timeoutMs);
	bool isInputBlocked() const;
	void releaseBlack();
	bool isScreenSaverRendering() const { return mRenderScreenSaver; }

	void postToUiThread(const std::function<void()>& func, void* data = nullptr);
	void unregisterPostedFunctions(void* data);
	void reactivateGui();

	// Hides every component as deinit() does, but keeps the renderer and the resources:
	// for a window that stays alive behind a running game.
	void suspendGui();
	void setStatusHidden(bool hidden) { mStatusHidden = hidden; }
	void setStatusBarOverlayCallback(const std::function<bool(const Transform4x4f&)>& callback) { mStatusBarOverlayCallback = callback; }
	void setStatusBarUpdateCallback(const std::function<void(int)>& callback) { mStatusBarUpdateCallback = callback; }

	void onThemeChanged(const std::shared_ptr<ThemeData>& theme);

	AsyncNotificationComponent* createAsyncNotificationComponent(bool actionLine = false);

	// OSD toast: with a tag, a toast that is already on screen is updated instead of stacking another one
	AsyncNotificationComponent* showOsd(const std::string& tag, const std::string& icon, const std::string& title, const std::string& text, int duration, int percent = -1, const std::string& image = "", bool meter = false);

	void setGunCalibrationState(bool isCalibrating);

	// Mouse management
	void processMouseMove(int x, int y, bool touchScreen, unsigned int time);
	void processMouseWheel(int delta);	
	// A click (or a touch) chooses a component: it, or the first that has it and knows what to do, does it. With the sound of the menus
	void choose(GuiComponent* component);
	bool processMouseButton(int button, bool down, int x, int y, unsigned int time);
	void releaseMouseCapture() { mMouseCapture = nullptr; }
	void setMouseCapture(GuiComponent* mouseCapture) { mMouseCapture = mouseCapture; }
	bool hasMouseCapture(GuiComponent* mouseCapture) { return mMouseCapture == mouseCapture; }
	bool hasMouseCapture() const { return mMouseCapture != nullptr; } // (something is pressed, or goes on from a drag)

	void processStorageRequest(std::string line);
	void setReloadGamelistsCallback(const std::function<void()>& func);

	// Runs what postToUiThread queued; update() does it every frame (see GameSession::shutdown)
	void processPostedFunctions();

private:
	bool click(int button, bool down, int x, int y, unsigned int time);

	// What the buttons do may be another thing after an input or a click: a click on the help has to do what it says
	void refreshHelp();

	std::vector<GuiComponent*> hitTest(int x, int y);

	void renderSindenBorders();

	std::vector<AsyncNotificationComponent*> mAsyncNotificationComponent;
	void updateAsyncNotifications(int deltaTime);
	void renderAsyncNotifications(const Transform4x4f& trans);
	
	struct PostedFunction
	{
		std::function<void()> func;
		void* container;
	};

	std::vector<PostedFunction> mFunctions;

	void processNotificationMessages();
	void processSongTitleNotifications();

	void onSleep();
	void onWake();

	HelpComponent*	mHelp;
	ImageComponent* mBackgroundOverlay;
	ScreenSaver*	mScreenSaver;	
	bool			mRenderScreenSaver;
	float			mFadeFromBlack;
	float			mFadeFromBlackTime = 500.0f;
	float			mFadeToBlack = 0.0f;
	bool			mHoldBlack = false;
	int				mHoldBlackElapsed = 0;
	int				mHoldBlackTimeout = 0;
	bool			mHadFocus = true; // to notice the focus coming back

	std::vector<GuiComponent*> mScreenExtras;
	std::vector<GuiComponent*> mGuiStack;

	struct NotificationMessage
	{
		std::string message;
		int duration;
		std::string image;
	};
	std::vector<NotificationMessage> mNotificationMessages; 

	std::vector< std::shared_ptr<Font> > mDefaultFonts;
	std::shared_ptr<Splash> mSplash;

	int mFrameTimeElapsed;
	int mFrameCountElapsed;
	int mAverageDeltaTime;

	std::unique_ptr<TextCache> mFrameDataText;

	int mClockElapsed;
	std::shared_ptr<TextComponent>	mClock;
	std::shared_ptr<ControllerActivityComponent>	mControllerActivity;
	std::shared_ptr<VolumeInfoComponent> mVolumeInfo;
	std::shared_ptr<BatteryIndicatorComponent>	mBatteryIndicator;	

	bool mNormalizeNextUpdate;

	bool mAllowSleep;
	bool mStatusHidden = false; // the frontend draws the controllers, clock and battery itself
	std::function<bool(const Transform4x4f&)> mStatusBarOverlayCallback;
	std::function<void(int)> mStatusBarUpdateCallback;
	bool mSleeping;
	unsigned int mTimeSinceLastInput;

	bool mRenderedHelpPrompts;

	std::shared_ptr<TextComponent>	mCalibrationText;

	int mTransitionOffset;

	std::shared_ptr<TextureResource> mGunAimTexture;
	std::shared_ptr<TextureResource> mMouseCursorTexture;

	GuiComponent* mMouseCapture;
	Vector2i	  mLastMousePoint;
	Fling		  mFling;
	void updateFling();
	void endFling();
	int			  mLastShowCursor;

	void renderMenuBackgroundShader();
	void resetMenuBackgroundShader();
	unsigned int mMenuBackgroundShaderTextureCache;

	std::function<void()> mReloadGamelistsCallback;
};

#endif // ES_CORE_WINDOW_H
