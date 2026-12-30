#include "Window.h"
#include "WindowFocus.h"
#include <algorithm>

#define FADE_FROM_BLACK_TIME (500.0f)
// the black of a game that is starting comes quicker than the way back from it
#define FADE_TO_BLACK_TIME (100.0f)

#include "components/HelpComponent.h"
#include "components/ImageComponent.h"
#include "components/TextComponent.h"
#include "resources/Font.h"
#include "resources/TextureResource.h"
#include "InputManager.h"
#include "Log.h"
#include "Scripting.h"
#include <algorithm>
#include <iomanip>
#include "TextToSpeech.h"
#include "SystemConf.h"
#include "LocaleES.h"
#include "AudioManager.h"
#include "Sound.h"
#include <SDL_events.h>
#include <SDL_timer.h>
#include "ThemeData.h"
#include <mutex>
#include "components/AsyncNotificationComponent.h"
#include "components/ControllerActivityComponent.h"
#include "components/BatteryIndicatorComponent.h"
#include "guis/GuiMsgBox.h"
#include "components/VolumeInfoComponent.h"
#include "Splash.h"
#include "PowerSaver.h"
#include "renderers/Renderer.h"
#include <thread>
#include "../es-app/src/ApiSystem.h"
#include "utils/StringUtil.h"

#if WIN32
#include <SDL_syswm.h>
#endif

Window::Window() : mNormalizeNextUpdate(false), mFrameTimeElapsed(0), mFrameCountElapsed(0), mAverageDeltaTime(10),
  mAllowSleep(true), mSleeping(false), mTimeSinceLastInput(0), mScreenSaver(NULL), mRenderScreenSaver(false), mFadeFromBlack(0.0f), mClockElapsed(0), mMouseCapture(nullptr), mMenuBackgroundShaderTextureCache(-1)
{			
	mTransitionOffset = 0;

	mHelp = new HelpComponent(this);
	mBackgroundOverlay = new ImageComponent(this);
	mBackgroundOverlay->setImage(":/scroll_gradient.png"); 

	mSplash = nullptr;
	mLastShowCursor = -2;
}

Window::~Window()
{
	resetMenuBackgroundShader();

	for (auto extra : mScreenExtras)
		delete extra;

	delete mBackgroundOverlay;

	// delete all our GUIs
	while(peekGui())
		delete peekGui();

	delete mHelp;
}

void Window::pushGui(GuiComponent* gui)
{
	endFling();
	resetMenuBackgroundShader();

	if (mGuiStack.size() > 0)
	{
		auto& top = mGuiStack.back();
		top->topWindow(false);		
	}

	hitTest(-1, -1);

	gui->onShow();
	mGuiStack.push_back(gui);
	gui->updateHelpPrompts();
}

void Window::removeGui(GuiComponent* gui)
{
	resetMenuBackgroundShader();

	if (mMouseCapture == gui)
		mMouseCapture = nullptr;

	for(auto i = mGuiStack.cbegin(); i != mGuiStack.cend(); i++)
	{
		if(*i == gui)
		{						
			gui->onHide();
			i = mGuiStack.erase(i);

			if(i == mGuiStack.cend() && mGuiStack.size()) // we just popped the stack and the stack is not empty
			{
				mGuiStack.back()->updateHelpPrompts();
				mGuiStack.back()->topWindow(true);
			}

			return;
		}
	}
}

bool Window::isPageInFront()
{
	return std::any_of(mGuiStack.cbegin(), mGuiStack.cend(), [](const GuiComponent* gui) { return gui->isPage(); });
}

GuiComponent* Window::peekGui()
{
	if(mGuiStack.size() == 0)
		return NULL;

	return mGuiStack.back();
}

bool Window::init(bool initRenderer, bool initInputManager)
{
	LOG(LogInfo) << "Window::init";

	if (initRenderer)
	{
		if (!Renderer::init())
		{
			LOG(LogError) << "Renderer failed to initialize!";
			return false;
		}
	}
	else 
		Renderer::activateWindow();

	if (initInputManager)
		InputManager::getInstance()->init();

	ResourceManager::getInstance()->reloadAll();

	//keep a reference to the default fonts, so they don't keep getting destroyed/recreated
	if(mDefaultFonts.empty())
	{
		mDefaultFonts.push_back(Font::get(FONT_SIZE_SMALL));
		mDefaultFonts.push_back(Font::get(FONT_SIZE_MEDIUM));
		mDefaultFonts.push_back(Font::get(FONT_SIZE_LARGE));
		mDefaultFonts.push_back(Font::get(FONT_SIZE_MINI));
	}

	mBackgroundOverlay->setImage(":/scroll_gradient.png");
	mBackgroundOverlay->setResize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());

	if (mClock == nullptr)
	{
		mClock = std::make_shared<TextComponent>(this);
		mClock->setFont(Font::get(FONT_SIZE_SMALL));
		mClock->setHorizontalAlignment(ALIGN_LEFT);
		mClock->setVerticalAlignment(ALIGN_TOP);
		const float statusMargin = Renderer::getScreenWidth() * 0.008f;
		const float statusWidth = Renderer::getScreenWidth() * 0.085f;
		const float clockWidth = Renderer::getScreenWidth() * 0.08f;
		mClock->setPosition(Renderer::getScreenWidth() - statusMargin - statusWidth - statusMargin - clockWidth, statusMargin);
		mClock->setSize(clockWidth, 0);
		mClock->setColor(0x777777FF);
	}

	if (mControllerActivity == nullptr)
		mControllerActivity = std::make_shared<ControllerActivityComponent>(this);

	if (mBatteryIndicator == nullptr)
		mBatteryIndicator = std::make_shared<BatteryIndicatorComponent>(this);
	mBatteryIndicator->setClock(mClock);

	if (mVolumeInfo == nullptr)
		mVolumeInfo = std::make_shared<VolumeInfoComponent>(this);
	else
		mVolumeInfo->reset();

	// update our help because font sizes probably changed
	if (peekGui())
		peekGui()->updateHelpPrompts();

	return true;
}

void Window::reactivateGui()
{
	for (auto extra : mScreenExtras)
		extra->onShow();

	for (auto i = mGuiStack.cbegin(); i != mGuiStack.cend(); i++)
		(*i)->onShow();

	if (peekGui())
		peekGui()->updateHelpPrompts();
}

void Window::suspendGui()
{
	resetMenuBackgroundShader();

	for (auto extra : mScreenExtras)
		extra->onHide();

	for (auto i = mGuiStack.cbegin(); i != mGuiStack.cend(); i++)
		(*i)->onHide();
}

void Window::deinit(bool deinitRenderer)
{
	resetMenuBackgroundShader();

	for (auto extra : mScreenExtras)
		extra->onHide();

	// Hide all GUI elements on uninitialisation - this disable
	for(auto i = mGuiStack.cbegin(); i != mGuiStack.cend(); i++)
		(*i)->onHide();

	if (deinitRenderer)
		InputManager::getInstance()->deinit();

	TextureResource::clearQueue();
	ResourceManager::getInstance()->unloadAll();

	if (deinitRenderer)
		Renderer::deinit();
}

void Window::textInput(const char* text)
{
	if(peekGui())
		peekGui()->textInput(text);
}

// ES does not take input while it is not in front (a game has the screen), nor while the black of a
// game that is starting is held: the pads reach it anyway, and what is pressed is for the game
bool Window::isInputBlocked() const
{
	return mHoldBlack || !WindowFocus::hasFocus();
}

void Window::input(InputConfig* config, Input input)
{
	if (config == nullptr || isInputBlocked())
		return;

	if (input.value != 0)
		endFling();

	if (config->getDeviceIndex() >= 0 && Settings::getInstance()->getBool("FirstJoystickOnly"))
	{
		// Find first player controller info
		auto playerDevices = InputManager::getInstance()->lastKnownPlayersDeviceIndexes();
		auto playerDevice = playerDevices.find(0); 
		if (playerDevice != playerDevices.cend())
		{
			if (config->getDeviceIndex() != playerDevice->second.index)
				return;
		}
		else if (config->getDeviceIndex() > 0) // Not found ? Use SDL device index
			return;
	}

	if (mScreenSaver) 
	{
		if (mScreenSaver->isScreenSaverActive() && !mScreenSaver->isBlackScreen() && Settings::getInstance()->getBool("ScreenSaverControls") &&
			((Settings::getInstance()->getString("ScreenSaverBehavior") == "slideshow") || 			
			(Settings::getInstance()->getString("ScreenSaverBehavior") == "random video")))
		{
			if (config->isMappedLike("right", input) || config->isMappedTo("select", input))
			{
				if (input.value != 0) // handle screensaver control
					mScreenSaver->nextVideo();
					
				mTimeSinceLastInput = 0;
				return;
			}
			else if (config->isMappedTo("start", input) && input.value != 0 && mScreenSaver->getCurrentGame() != nullptr)
			{
				// launch game!				
				cancelScreenSaver();
				mScreenSaver->launchGame();
				// to force handling the wake up process
				mSleeping = true;
			}
		}
	}

	if (cancelScreenSaver())
		return;

	if (config->getDeviceId() == DEVICE_KEYBOARD && input.value && input.id == SDLK_g && SDL_GetModState() & KMOD_LCTRL && !(SDL_GetModState() & KMOD_SHIFT)) // && Settings::getInstance()->getBool("Debug"))
	{
		// toggle debug grid with Ctrl-G
		Settings::setDebugGrid(!Settings::DebugGrid());
	}
	else if (config->getDeviceId() == DEVICE_KEYBOARD && input.value && input.id == SDLK_t && SDL_GetModState() & KMOD_LCTRL) // && Settings::getInstance()->getBool("Debug"))
	{
		// toggle TextComponent debug view with Ctrl-T
		Settings::setDebugText(!Settings::DebugText());
	}
	else if (config->getDeviceId() == DEVICE_KEYBOARD && input.value && input.id == SDLK_i && SDL_GetModState() & KMOD_LCTRL) // && Settings::getInstance()->getBool("Debug"))
	{
		// toggle TextComponent debug view with Ctrl-I
		Settings::setDebugImage(!Settings::DebugImage());
	}
	else if (config->getDeviceId() == DEVICE_KEYBOARD && input.value && input.id == SDLK_m && SDL_GetModState() & KMOD_LCTRL) // && Settings::getInstance()->getBool("Debug"))
	{
		// toggle TextComponent debug view with Ctrl-I
		Settings::setDebugMouse(!Settings::DebugMouse());
	}
	else
	{
		if (mControllerActivity != nullptr)
			mControllerActivity->input(config, input);

		GuiComponent* top = peekGui();
		if (top != nullptr)
		{
			// (after its input the component may be gone, and so may the configuration of the controllers when it was the
			// start of a game: what is needed is read first)
			const bool ownSounds = top->ownsNavigationSounds();
			const bool sounds = input.value != 0 && Settings::getInstance()->getBool("EnableSounds");
			const bool back = sounds && config->isMappedTo(BUTTON_BACK, input);
			const bool ok = sounds && config->isMappedTo(BUTTON_OK, input);
			const bool sideways = sounds && (config->isMappedLike("left", input) || config->isMappedLike("right", input));
			const bool menu = sounds && (config->isMappedTo("select", input) || config->isMappedTo("start", input));

			const bool handled = top->input(config, input); // this is where the majority of inputs will be consumed: the GuiComponent Stack

			if (handled && !ownSounds)
			{
				// the menus and the popups: choosing, going back, and the options that change with left and right
				// (up and down sound in the lists themselves)
				if (back)
					Sound::navigation(Sound::Nav::Back);
				else if (ok)
					Sound::navigation(Sound::Nav::Select);
				else if (sideways)
					Sound::navigation(Sound::Nav::Scroll);
			}
			else if (handled && peekGui() != top && (menu || ok))
				Sound::navigation(Sound::Nav::Select); // a menu opened over a view

			if (handled)
				refreshHelp();
		}
	}
}

void Window::refreshHelp()
{
	if (peekGui() != nullptr)
		peekGui()->updateHelpPrompts();
}

void Window::pressButton(const std::string& name, bool down)
{
	InputConfig* buttons = InputManager::getInstance()->getInputConfigByDevice(DEVICE_MOUSE);

	Input button;
	if (buttons->getInputByName(name, &button))
	{
		button.value = down;
		input(buttons, button);
	}
	else if (const SDL_Keycode key = SDL_GetKeyFromName(name.c_str()))
		input(InputManager::getInstance()->getInputConfigByDevice(DEVICE_KEYBOARD), Input(DEVICE_KEYBOARD, TYPE_KEY, key, down, false));
}

// Notification messages
static std::mutex mNotificationMessagesLock;

void Window::displayNotificationMessage(std::string message, int duration, const std::string& image)
{
	std::unique_lock<std::mutex> lock(mNotificationMessagesLock);

	if (duration <= 0)
		duration = 4000;

	NotificationMessage msg;
	msg.message = message;
	msg.duration = duration;
	msg.image = image;
	mNotificationMessages.push_back(msg);
}

// Every notification is an OSD toast: a leading icon-font glyph in the message becomes its icon
AsyncNotificationComponent* Window::showOsd(const std::string& tag, const std::string& icon, const std::string& title, const std::string& text, int duration, int percent, const std::string& image, bool meter)
{
	std::unique_lock<std::mutex> lock(mNotificationMessagesLock);

	AsyncNotificationComponent* osd = nullptr;
	if (!tag.empty())
		for (auto child : mAsyncNotificationComponent)
			if (child->getTag() == tag && !child->isClosing())
				osd = child;

	if (osd != nullptr)
		osd->refresh(duration);
	else
	{
		osd = new AsyncNotificationComponent(this, false);
		osd->setTag(tag);
		osd->setToast(duration);
		mAsyncNotificationComponent.push_back(osd);

		if (mAsyncNotificationComponent.size() == 1)
			PowerSaver::pause();
	}

	osd->setMeter(meter);
	osd->setIcon(icon);
	osd->setImage(image);
	osd->updateTitle(title);
	osd->updateText(text);
	osd->updatePercent(percent);
	return osd;
}

void Window::processNotificationMessages()
{
	NotificationMessage msg;

	{
		std::unique_lock<std::mutex> lock(mNotificationMessagesLock);

		if (mNotificationMessages.empty())
			return;

		msg = mNotificationMessages.front();
		mNotificationMessages.erase(mNotificationMessages.begin());
	}

	LOG(LogDebug) << "Notification message :" << msg.message.c_str();

	TextToSpeech::getInstance()->say(msg.message, true);

	// icon-font glyphs live in the private use area (U+F000..U+F8FF)
	std::string icon = _U("\uF05A"); // information
	std::string text = Utils::String::trim(msg.message);
	if (text.size() > 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] >= 0x80 && (unsigned char)text[1] <= 0xA3)
	{
		icon = text.substr(0, 3);
		text = Utils::String::trim(text.substr(3));
	}

	// the controller glyph of the icon font is replaced by the one of the menus
	std::string image = msg.image;
	if (image.empty() && icon == _U("\uF11B"))
	{
		image = ":/icons/retrobox-gamepad.svg";
		icon.clear();
	}

	showOsd("", icon, "", text, msg.duration, -1, image);
}

// closes the toasts right away (for instance before a game starts)
void Window::stopNotificationPopups()
{
	std::unique_lock<std::mutex> lock(mNotificationMessagesLock);

	bool removed = false;
	for (int i = (int)mAsyncNotificationComponent.size() - 1; i >= 0; i--)
		if (mAsyncNotificationComponent[i]->isToast())
		{
			delete mAsyncNotificationComponent[i];
			mAsyncNotificationComponent.erase(mAsyncNotificationComponent.begin() + i);
			removed = true;
		}

	if (removed && mAsyncNotificationComponent.empty())
		PowerSaver::resume();
}

void Window::processSongTitleNotifications()
{
	// (getInstance() opens the audio device)
	if (AudioManager::isInitialized())
	{
		std::string streamError = AudioManager::getInstance()->takeStreamError();
		if (!streamError.empty())
			displayNotificationMessage(streamError);
	}

	if (AudioManager::isInitialized() && AudioManager::getInstance()->songNameChanged())
	{
		if (Settings::getInstance()->getBool("audio.display_titles"))
		{
			std::string songName = AudioManager::getInstance()->getSongName();
			if (!songName.empty())
			{
				int duration = Settings::getInstance()->getInt("audio.display_titles_time");
				if (duration <= 2 || duration > 120)
					duration = 10;

				// the same toast is reused, so the last track replaces the previous one
				showOsd("music", _U("\uF001"), "", songName, duration * 1000);
			}
		}

		AudioManager::getInstance()->resetSongNameChangedFlag();
	}	
}

// A drag that was let go goes on: who has it sees the pointer move, and the end of the press comes when it stops
void Window::updateFling()
{
	if (!mFling.running())
		return;

	const bool goesOn = mFling.step();
	if (mMouseCapture != nullptr)
		mMouseCapture->onMouseMove(mFling.point().x(), mFling.point().y());

	if (!goesOn || mMouseCapture == nullptr || !mMouseCapture->flings() || isInputBlocked())
		endFling();
}

void Window::endFling()
{
	if (!mFling.running())
		return;

	mFling.stop();
	PowerSaver::resume();
	if (mMouseCapture != nullptr)
		mMouseCapture->onMouseClick(1, false, mFling.point().x(), mFling.point().y());
}

void Window::update(int deltaTime)
{
	updateFling();
	TextureResource::cleanupVRAM();

	if (mLastShowCursor >= 0)
	{
		mLastShowCursor += deltaTime;
		if (mLastShowCursor > 5000)
		{
			SDL_ShowCursor(0);
			mLastShowCursor = -1;
		}
	}

	processPostedFunctions();
	processSongTitleNotifications();
	processNotificationMessages();

	if (mNormalizeNextUpdate)
	{
		mNormalizeNextUpdate = false;
		if (deltaTime > mAverageDeltaTime)
			deltaTime = mAverageDeltaTime;
	}

	for (auto extra : mScreenExtras)
		extra->update(deltaTime);

	if (mVolumeInfo)
		mVolumeInfo->update(deltaTime);

	mFrameTimeElapsed += deltaTime;
	mFrameCountElapsed++;
	if (mFrameTimeElapsed > 250)
	{
		mAverageDeltaTime = mFrameTimeElapsed / mFrameCountElapsed;

		if (Settings::DrawFramerate())
		{
			std::stringstream ss;

			// fps
			ss << std::fixed << std::setprecision(1) << (1000.0f * (float)mFrameCountElapsed / (float)mFrameTimeElapsed) << "fps, ";
			ss << std::fixed << std::setprecision(2) << ((float)mFrameTimeElapsed / (float)mFrameCountElapsed) << "ms";

			// vram
			float textureVramUsageMb = TextureResource::getTotalMemoryUsage(MemoryUsageType::VRAM) / 1024.0f / 1024.0f;
			float textureKnownUsageMb = TextureResource::getTotalMemoryUsage(MemoryUsageType::Estimated) / 1024.0f / 1024.0f;
			float textureCacheUsageMb = TextureResource::getTotalMemoryUsage(MemoryUsageType::RAM) / 1024.0f / 1024.0f;
			float fontVramUsageMb = Font::getTotalMemoryUsage() / 1024.0f / 1024.0f;
			size_t max_texture = Settings::getInstance()->getInt("MaxVRAM");

			int queueSize = TextureResource::getQueueSize();

			ss << "\nFont VRAM: " << fontVramUsageMb << " Tex VRAM: " << textureVramUsageMb << " Cached Tex RAM: " << textureCacheUsageMb << " Known Tex: " << textureKnownUsageMb << " Max VRAM: " << max_texture << " Queued : " << queueSize;
			
			mFrameDataText = std::unique_ptr<TextCache>(mDefaultFonts[3]->buildTextCache(ss.str(), Vector2f(50.f, 50.f), 0xFFFF40FF, 0.0f, ALIGN_LEFT, 1.2f));
		}

		mFrameTimeElapsed = 0;
		mFrameCountElapsed = 0;
	}

	/* draw the clock */ 
	if (Settings::DrawClock() && mClock) 
	{
		mClockElapsed -= deltaTime;
		if (mClockElapsed <= 0)
		{
			time_t     clockNow = time(0);
			struct tm  clockTstruct = *localtime(&clockNow);

			if (clockTstruct.tm_year > 100) 
			{ 
				// Display the clock only if year is more than 1900+100 ; rpi have no internal clock and out of the networks, the date time information has no value
				// Visit http://en.cppreference.com/w/cpp/chrono/c/strftime for more information about date/time format

				std::string clockBuf;
				if (Settings::ClockMode12())
					clockBuf = Utils::Time::timeToString(clockNow, Settings::getInstance()->getBool("ClockSeconds") ? "%I:%M:%S %p" : "%I:%M %p");
				else
					clockBuf = Utils::Time::timeToString(clockNow, Settings::getInstance()->getBool("ClockSeconds") ? "%H:%M:%S" : "%H:%M");

				mClock->setText(clockBuf);
			}

			mClockElapsed = 1000; // next update in 1000ms
		}
	}

	// the idle time is ES's own: it does not run while the window is away behind a game
	const bool hasFocus = WindowFocus::hasFocus();
	if (hasFocus)
		mTimeSinceLastInput += deltaTime;

	if (peekGui())
		peekGui()->update(deltaTime);

	if (mStatusBarUpdateCallback)
		mStatusBarUpdateCallback(deltaTime);

	if (AudioManager::isInitialized())
		AudioManager::getInstance()->updateFade(deltaTime);

	// Update the screensaver
	if (mScreenSaver)
		mScreenSaver->update(deltaTime);

	// something else (a game, the overlay) takes the focus, or it is back: the one place that sees every way
	if (hasFocus != mHadFocus)
	{
		// the count starts again from zero on both sides of the change (a screensaver
		// that was on goes off, so it does not show up the moment the window is back)
		cancelScreenSaver();
		mTimeSinceLastInput = 0;

		// as with a menu in front: the videos wait
		if (peekGui())
			peekGui()->topWindow(hasFocus);

		// ES is there at once when it is back, whatever black it went away with (the one of a game that starts stays behind it)
		mFadeFromBlack = 0.0f;
		if (hasFocus)
		{
			mHoldBlack = false;
			mFadeToBlack = 0.0f;
		}
	}
	mHadFocus = hasFocus;

	// the black of a game that is starting: it goes on until the game has the screen
	if (mHoldBlack)
	{
		mFadeToBlack = std::min(1.0f, mFadeToBlack + (float)deltaTime / FADE_TO_BLACK_TIME);

		// the game that never shows up: ES comes back (the time only counts while it has the focus)
		if (hasFocus && mHoldBlackTimeout > 0)
		{
			mHoldBlackElapsed += deltaTime;
			if (mHoldBlackElapsed >= mHoldBlackTimeout)
				releaseBlack();
		}
	}

	// it only runs while the window is shown: nothing is seen of it otherwise
	if (mFadeFromBlack > 0.0f && WindowFocus::hasFocus())
		mFadeFromBlack = std::max(0.0f, mFadeFromBlack - (float)deltaTime / mFadeFromBlackTime);

	// update pads 
	if (mControllerActivity)
		mControllerActivity->update(deltaTime);

	if (mBatteryIndicator)
		mBatteryIndicator->update(deltaTime);

	updateAsyncNotifications(deltaTime);

	AudioManager::update(deltaTime);
}

static std::vector<unsigned int> _gunAimColors = { 0xFFFFFF00, 0xFFFF00FF, 0xFF00FFFF, 0xFF0000FF, 0xFFFF0000, 0xFF00FF00 };

void Window::renderSindenBorders()
{
	bool drawGunBorders = false;

	for (auto gun : InputManager::getInstance()->getGuns())
		if (gun->needBorders()) 
			drawGunBorders = true;		

	// normal (default) : draw borders when required
	// hidden : the border are not displayed (assume that there are provided by an other way like bezels)
	// force  : force even if no gun requires it (or even no gun at all)
	// gameonly : borders are not visible in es, just in game (for boards having a sinden gun alway plugged in)
	auto bordersMode = SystemConf::getInstance()->get("controllers.guns.bordersmode");
	if (drawGunBorders)
	  if(bordersMode == "hidden" || bordersMode == "gameonly")
	    drawGunBorders = false;

	if (!drawGunBorders)
	  if(bordersMode == "force")
	    // SETTING FOR DEBUGGING BORDERS
	    drawGunBorders = true;

	if (drawGunBorders && !mRenderScreenSaver)
	{
		int outerBorderWidth = ceil(Renderer::getScreenWidth() * 0.00f);
		int innerBorderWidth = ceil(Renderer::getScreenWidth() * 0.02f);

		// sinden.bordersize=thin/big/medium
		auto bordersize = SystemConf::getInstance()->get("controllers.guns.borderssize");
		if (bordersize == "thin")
		{
			outerBorderWidth = ceil(Renderer::getScreenWidth() * 0.00f);
			innerBorderWidth = ceil(Renderer::getScreenWidth() * 0.01f);
		}
		else if (bordersize == "big")
		{
			outerBorderWidth = ceil(Renderer::getScreenWidth() * 0.01f);
			innerBorderWidth = ceil(Renderer::getScreenWidth() * 0.02f);
		}

		Renderer::setScreenMargin(0, 0);
		Renderer::setMatrix(Transform4x4f::Identity());

		const unsigned int outerBorderColor = 0x000000FF;
		unsigned int innerBorderColor = 0xFFFFFFFF;
		unsigned int externalBorderColor = 0x000000CC;

		auto bordersColor = SystemConf::getInstance()->get("controllers.guns.borderscolor");
		if (bordersColor == "red")   innerBorderColor = 0xFF0000FF;
		if (bordersColor == "green") innerBorderColor = 0x00FF00FF;
		if (bordersColor == "blue")  innerBorderColor = 0x0000FFFF;
		if (bordersColor == "white") innerBorderColor = 0xFFFFFFFF;

		int borderWidth = 0;
		int borderOffset = 0;

		std::string bordersRatio = SystemConf::getInstance()->get("controllers.guns.bordersratio");
		if(bordersRatio == "4:3") {
		  borderWidth = Renderer::getScreenHeight() / 3 * 4;
		  borderOffset = (Renderer::getScreenWidth() - borderWidth) / 2;
		} else {
		  borderWidth = Renderer::getScreenWidth();
		  borderOffset = 0;
		}

		// outer border
		Renderer::drawRect(borderOffset, 0, borderWidth, outerBorderWidth, outerBorderColor);
		Renderer::drawRect(borderOffset + borderWidth - outerBorderWidth, 0, outerBorderWidth, Renderer::getScreenHeight(), outerBorderColor);
		Renderer::drawRect(borderOffset, Renderer::getScreenHeight() - outerBorderWidth, borderWidth, outerBorderWidth, outerBorderColor);
		Renderer::drawRect(borderOffset, 0, outerBorderWidth, Renderer::getScreenHeight(), outerBorderColor);

		// inner border
		Renderer::drawRect(borderOffset + outerBorderWidth, outerBorderWidth, borderWidth - outerBorderWidth * 2, innerBorderWidth, innerBorderColor);
		Renderer::drawRect(borderOffset + borderWidth - outerBorderWidth - innerBorderWidth, outerBorderWidth, innerBorderWidth, Renderer::getScreenHeight() - outerBorderWidth * 2, innerBorderColor);
		Renderer::drawRect(borderOffset + outerBorderWidth, Renderer::getScreenHeight() - outerBorderWidth - innerBorderWidth, borderWidth - outerBorderWidth * 2, innerBorderWidth, innerBorderColor);
		Renderer::drawRect(borderOffset + outerBorderWidth, outerBorderWidth, innerBorderWidth, Renderer::getScreenHeight() - outerBorderWidth * 2, innerBorderColor);

		Renderer::setScreenMargin(borderOffset + outerBorderWidth + innerBorderWidth, outerBorderWidth + innerBorderWidth);
		Renderer::setMatrix(Transform4x4f::Identity());
	}
	else
		Renderer::setScreenMargin(0, 0);
}

void Window::renderMenuBackgroundShader()
{
	auto menuBackground = ThemeData::getMenuTheme()->Background;

	const Renderer::ShaderInfo& info = menuBackground.shader;
	if (!info.path.empty())
	{
		if (mMenuBackgroundShaderTextureCache == -1)
			Renderer::postProcessShader(info.path, 0, 0, Renderer::getScreenWidth(), Renderer::getScreenHeight(), info.parameters, &mMenuBackgroundShaderTextureCache);

		if (mMenuBackgroundShaderTextureCache != -1)
		{
			Renderer::bindTexture(mMenuBackgroundShaderTextureCache);
			Renderer::setMatrix(Transform4x4f::Identity());

			int w = Renderer::getScreenWidth();
			int h = Renderer::getScreenHeight();

			Renderer::Vertex vertices[4];
			vertices[0] = { { (float)0    , (float)0       }, { 0.0f, 1.0f }, 0xFFFFFFFF };
			vertices[1] = { { (float)0    , (float)0 + h   }, { 0.0f, 0.0f }, 0xFFFFFFFF };
			vertices[2] = { { (float)0 + w, (float)0       }, { 1.0f, 1.0f }, 0xFFFFFFFF };
			vertices[3] = { { (float)0 + w, (float)0 + h   }, { 1.0f, 0.0f }, 0xFFFFFFFF };

			Renderer::drawTriangleStrips(&vertices[0], 4, Renderer::Blend::ONE, Renderer::Blend::ONE);
			Renderer::bindTexture(0);
		}
	}
	else
		resetMenuBackgroundShader();
}

void Window::resetMenuBackgroundShader()
{
	if (mMenuBackgroundShaderTextureCache != -1)
	{
		Renderer::destroyTexture(mMenuBackgroundShaderTextureCache);
		mMenuBackgroundShaderTextureCache = -1;
	}
}

void Window::render()
{
	Transform4x4f transform = Transform4x4f::Identity();

	mRenderedHelpPrompts = false;
	
	// draw only bottom and top of GuiStack (if they are different)
	if (mGuiStack.size())
	{
		auto& top = mGuiStack.back();

		// a page of the menus takes the whole screen: what is seen while it slides is the one that it comes from, as it is,
		// and under a window that is over a page there is that page
		const bool page = mGuiStack.size() > 1 && top->isPage();
		size_t under = page ? mGuiStack.size() - 2 : mGuiStack.size() - 1;
		while (!page && under > 0 && (under == mGuiStack.size() - 1 || !mGuiStack[under]->isPage()))
			under--;
		auto& bottom = mGuiStack[under];

		// (the shader is only for what is under a window)
		if (page)
			resetMenuBackgroundShader();

		auto menuBackground = ThemeData::getMenuTheme()->Background;

		// Don't render bottom if we have a MenuBackgroundShaderTextureCache, nor if it is not seen
		if (mMenuBackgroundShaderTextureCache == -1 && !(page && top->coversScreen()))
			bottom->render(transform);

		if (bottom != top)
		{
			if ((top->getTag() == "GuiLoading") && mGuiStack.size() > 2)
			{
				mBackgroundOverlay->render(transform);
				renderMenuBackgroundShader();

				auto& middle = mGuiStack.at(mGuiStack.size() - 2);
				if (middle != bottom)
					middle->render(transform);

				top->render(transform);
			}
			else
			{
				if ((top->isKindOf<GuiMsgBox>() || top->getTag() == "popup") && mGuiStack.size() > 2)
				{
					auto& middle = mGuiStack.at(mGuiStack.size() - 2);
					if (middle != bottom)
						middle->render(transform);
				}

				if (!page)
				{
					mBackgroundOverlay->render(transform);
					renderMenuBackgroundShader();
				}

				top->render(transform);
			}
		}
		else  
			resetMenuBackgroundShader();
	}
	else 
		resetMenuBackgroundShader();

	renderSindenBorders();

	if (mGuiStack.size() < 2 || !Renderer::ScreenSettings::fullScreenMenus())
		if (!mRenderedHelpPrompts)
			renderHelpPromptsEarly(transform);

	// FPS overlay
	if (Settings::DrawFramerate() && mFrameDataText)
	{
		Renderer::setMatrix(transform);
		Renderer::drawSolidRectangle(40.f, 45.f, mFrameDataText->metrics.size.x() + 10.f, mFrameDataText->metrics.size.y() + 10.f, 0x00000080, 0xFFFFFF30, 2.0f, 3.0f);

		auto trans = transform;
		trans.translate(1, 1);
		Renderer::setMatrix(trans);

		mFrameDataText->setColor(0x000000FF);
		mDefaultFonts.at(1)->renderTextCache(mFrameDataText.get());
		Renderer::setMatrix(transform);

		mFrameDataText->setColor(0xFFFF40FF);		
		mDefaultFonts.at(1)->renderTextCache(mFrameDataText.get());
	}

	// Keep the status line above menus and dialogs too. The library is the only base view
	// that hides it; an overlay on top of that view is a screen in its own right.
	const bool hasOverlay = mGuiStack.size() > 1;
	const bool overlayOwnsStatus = hasOverlay && mStatusBarOverlayCallback && mStatusBarOverlayCallback(transform);

	if (!overlayOwnsStatus && !mStatusHidden)
	{
		if (Settings::ShowControllerActivity() && mControllerActivity != nullptr && !peekGui()->showsControllers())
			mControllerActivity->render(transform);

		if (mBatteryIndicator != nullptr)
			mBatteryIndicator->render(transform);
	}

	Renderer::setMatrix(transform);

	unsigned int screensaverTime = (unsigned int)Settings::ScreenSaverTime();
	// not while the window is away behind a game: nothing of it is shown then
	if (mTimeSinceLastInput >= screensaverTime && screensaverTime != 0 && WindowFocus::hasFocus())
		startScreenSaver();

	// Render notifications
	if (!mRenderScreenSaver)
	{
		renderAsyncNotifications(transform);
	}

	// Always call the screensaver render function regardless of whether the screensaver is active
	// or not because it may perform a fade on transition
	renderScreenSaver();

	if (!mRenderScreenSaver)
	{
		for (auto extra : mScreenExtras)
			extra->render(transform);
	}

	if (mTimeSinceLastInput >= screensaverTime && screensaverTime != 0)
	{
		if (mAllowSleep && (!mScreenSaver || mScreenSaver->allowSleep()))
		{
			// go to sleep
			if (mSleeping == false) {
				mSleeping = true;
				onSleep();
			}
		}
	}

	// Fade from (or to) black: over everything but the screensaver's own fade (that one is black anyway)
	const float black = std::max(mFadeFromBlack, mHoldBlack ? mFadeToBlack : 0.0f);
	if (black > 0.0f)
	{
		Renderer::setMatrix(Transform4x4f::Identity());
		Renderer::drawRect(0.0f, 0.0f, (float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight(), (unsigned int)(black * 255.0f));
	}

	// Render calibration dark background & text
	if (mCalibrationText)
	{
		Renderer::setMatrix(transform);
		Renderer::drawRect(0, 0, Renderer::getScreenWidth(), Renderer::getScreenHeight(), 0x000000A0);
		mCalibrationText->render(transform);
	}

	// Render guns aims
	auto guns = InputManager::getInstance()->getGuns();
	if (!mRenderScreenSaver && guns.size() && Settings::DrawGunCrosshair())
	{
		auto margin = Renderer::setScreenMargin(0, 0);
		Renderer::setMatrix(Transform4x4f::Identity());

		bool hasMousePointer = false;

		if (mGunAimTexture == nullptr)
			mGunAimTexture = TextureResource::get(":/gun.png", false, false, true, false);

		if (mGunAimTexture->bind())
		{
			for (auto gun : guns)
			{
				if (gun->isMouse())
				{
					hasMousePointer = true;
					continue;
				}

				if (gun->isLastTickElapsed())
					continue;

				int pointerSize = (Renderer::isVerticalScreen() ? Renderer::getScreenWidth() : Renderer::getScreenHeight()) / 32;

				Vector2f topLeft = { gun->x() - pointerSize, gun->y() - pointerSize };
				Vector2f bottomRight = { gun->x() + pointerSize, gun->y() + pointerSize };

				auto aimColor = guns.size() == 1 ? 0xFFFFFFFF : _gunAimColors[gun->index() % _gunAimColors.size()];

				if (gun->isLButtonDown() || gun->isRButtonDown())
				{
					auto mixIndex = (gun->index() + 3) % _gunAimColors.size();
					auto invertColor = _gunAimColors[mixIndex];

					aimColor = Renderer::mixColors(aimColor, invertColor, 0.5);
				}

				Renderer::Vertex vertices[4];
				vertices[0] = { { topLeft.x() ,     topLeft.y() }, { 0.0f,          0.0f }, aimColor };
				vertices[1] = { { topLeft.x() ,     bottomRight.y() }, { 0.0f,          1.0f }, aimColor };
				vertices[2] = { { bottomRight.x(), topLeft.y() }, { 1.0f, 0.0f }, aimColor };
				vertices[3] = { { bottomRight.x(), bottomRight.y() }, { 1.0f, 1.0f }, aimColor };

				Renderer::drawTriangleStrips(&vertices[0], 4);
			}
		}	

#if WIN32
		if (hasMousePointer)
		{
			if (mMouseCursorTexture == nullptr)
				mMouseCursorTexture = TextureResource::get(":/cursor.png", false, true, true, false);

			if (mMouseCursorTexture->bind())
			{
				for (auto gun : guns)
				{
					if (!gun->isMouse())
						continue;

					if (gun->isLastTickElapsed())
						break;

					SDL_SysWMinfo wmInfo;
					SDL_VERSION(&wmInfo.version);
					if (SDL_GetWindowWMInfo(Renderer::getSDLWindow(), &wmInfo))
					{
						HWND hWnd = wmInfo.info.win.window;

						POINT cursorPos;
						GetCursorPos(&cursorPos);

						// Convert screen coordinates to client coordinates
						ScreenToClient(hWnd, &cursorPos);

						// Get the client rectangle of the window
						RECT clientRect;
						GetClientRect(hWnd, &clientRect);

						// Check if the cursor is within the client area
						if (!PtInRect(&clientRect, cursorPos))
							continue;
					}					

					int pointerSize = (Renderer::isVerticalScreen() ? Renderer::getScreenWidth() : Renderer::getScreenHeight()) / 38;
					
					Vector2i sz = ImageIO::adjustPictureSize(mMouseCursorTexture->getSize(), Vector2i(pointerSize, pointerSize));

					Vector2f topLeft = { gun->x(), gun->y() };
					Vector2f bottomRight = { gun->x() + sz.x(), gun->y() + sz.y() };

					auto aimColor = 0xFFFFFFFF;
					
					if (gun->isLButtonDown() || gun->isRButtonDown())
						aimColor = 0xC0FAFAFF;

					Renderer::Vertex vertices[4];
					vertices[0] = { { topLeft.x() ,     topLeft.y() }, { 0.0f,          1.0f }, aimColor };
					vertices[1] = { { topLeft.x() ,     bottomRight.y() }, { 0.0f,          0.0f }, aimColor };
					vertices[2] = { { bottomRight.x(), topLeft.y() }, { 1.0f, 1.0f }, aimColor };
					vertices[3] = { { bottomRight.x(), bottomRight.y() }, { 1.0f, 0.0f }, aimColor };

					Renderer::drawTriangleStrips(&vertices[0], 4);
					break;
				}
			}
		}
#endif

		Renderer::setScreenMargin(margin.x(), margin.y());
	}
}

void Window::normalizeNextUpdate()
{
	mNormalizeNextUpdate = true;
}

std::string Window::getCustomSplashScreenImage() {
  std::string alternateSplashScreen = Settings::getInstance()->getString("AlternateSplashScreen");
  if(alternateSplashScreen != "" && Utils::FileSystem::exists(alternateSplashScreen))
    return alternateSplashScreen;
  return DEFAULT_SPLASH_IMAGE;
}

void Window::setCustomSplashScreen(std::string imagePath, std::string customText, IBindable* bindable)
{
	if (Settings::getInstance()->getBool("HideWindow"))
		return;

	if (!Utils::FileSystem::exists(imagePath))
		mSplash = std::make_shared<Splash>(this, getCustomSplashScreenImage(), false, bindable);
	else
		mSplash = std::make_shared<Splash>(this, imagePath, false, bindable);

	mSplash->update(customText);
}

void Window::renderSplashScreen(std::string text, float percent, float opacity)
{
	if (mSplash == NULL)
		mSplash = std::make_shared<Splash>(this, getCustomSplashScreenImage());

	mSplash->update(text, percent);
	mSplash->render(opacity);

#if WIN32
	SDL_Event evt;
	SDL_PollEvent(&evt);
#endif
}

void Window::renderSplashScreen(float opacity, bool swapBuffers)
{
	if (mSplash != nullptr)
		mSplash->render(opacity, swapBuffers);
}

void Window::closeSplashScreen()
{
	mSplash = nullptr;
}

void Window::renderHelpPromptsEarly(const Transform4x4f& transform, unsigned char opacity)
{
	if (opacity == 255)
		mHelp->render(transform);
	else if (opacity > 0)
	{
		auto previous = mHelp->getOpacity();
		mHelp->setOpacity(opacity);
		mHelp->render(transform);
		mHelp->setOpacity(previous);
	}

	mRenderedHelpPrompts = true;
}

void Window::setHelpPrompts(const std::vector<HelpPrompt>& prompts, const HelpStyle& style)
{
	mHelp->setStyle(style);

	mClockElapsed = -1;

	std::vector<HelpPrompt> addPrompts;

	std::map<std::string, bool> inputSeenMap;
	std::map<std::string, int> mappedToSeenMap;
	for(auto it = prompts.cbegin(); it != prompts.cend(); it++)
	{
		// only add it if the same icon hasn't already been added
		if(inputSeenMap.emplace(it->first, true).second)
		{
			// this symbol hasn't been seen yet, what about the action name?
			auto mappedTo = mappedToSeenMap.find(it->second);
			if(mappedTo != mappedToSeenMap.cend())
			{
				// yes, it has!

				// can we combine? (dpad only)
				if((it->first == "up/down" && addPrompts.at(mappedTo->second).first == "left/right") ||
					(it->first == "left/right" && addPrompts.at(mappedTo->second).first == "up/down"))
				{
					// yes!
					addPrompts.at(mappedTo->second).first = "up/down/left/right";
					// don't need to add this to addPrompts since we just merged
				}else{
					// no, we can't combine!
					addPrompts.push_back(*it);
				}
			}else{
				// no, it hasn't!
				mappedToSeenMap.emplace(it->second, (int)addPrompts.size());
				addPrompts.push_back(*it);
			}
		}
	}

	// sort prompts so it goes [dpad_all] [dpad_u/d] [dpad_l/r] [a/b/x/y/l/r] [start/select]
	std::sort(addPrompts.begin(), addPrompts.end(), [](const HelpPrompt& a, const HelpPrompt& b) -> bool {

		static const char* map[] = {
			"up/down/left/right",
			"up/down",
			"left/right",
			BUTTON_OK, "x", "y", "l", "r", BUTTON_BACK,
			"start", "select",
			NULL
		};

		int i = 0;
		int aVal = 0;
		int bVal = 0;
		while(map[i] != NULL)
		{
			if(a.first == map[i])
				aVal = i;
			if(b.first == map[i])
				bVal = i;
			i++;
		}

		return aVal > bVal;
	});

	mHelp->setPrompts(addPrompts);
}


void Window::onSleep()
{
	Scripting::fireEvent("sleep");
}

void Window::onWake()
{
	Scripting::fireEvent("wake");
}

void Window::startScreenSaver()
{
	if (mScreenSaver && !mRenderScreenSaver)
	{
		for (auto extra : mScreenExtras)
			extra->onScreenSaverActivate();

		// Tell the GUI components the screensaver is starting
		for(auto i = mGuiStack.cbegin(); i != mGuiStack.cend(); i++)
			(*i)->onScreenSaverActivate();

		mScreenSaver->startScreenSaver();

		mRenderScreenSaver = true;
	}
}

bool Window::cancelScreenSaver()
{
	bool ret = false;

	mTimeSinceLastInput = 0;

	if (mScreenSaver && mRenderScreenSaver)
	{
		const bool wasBlack = mScreenSaver->isBlackScreen();

		mScreenSaver->stopScreenSaver();
		mRenderScreenSaver = false;
		mScreenSaver->resetCounts();

		// Tell the GUI components the screensaver has stopped
		for(auto i = mGuiStack.cbegin(); i != mGuiStack.cend(); i++)
			(*i)->onScreenSaverDeactivate();

		for (auto extra : mScreenExtras)
			extra->onScreenSaverDeactivate();

		if (wasBlack)
			fadeFromBlack();

		ret = true;
	}

	if (mSleeping)
	{
		mSleeping = false;
		onWake();

		ret = true;
	}

	return ret;
}

void Window::fadeFromBlack(float milliseconds)
{
#ifdef __ANDROID__
	// No fades on Android: what the screen shows when the frontend comes back is what it showed when it went away
	mHoldBlack = false;
	mFadeToBlack = 0.0f;
	mFadeFromBlack = 0.0f;
	(void)milliseconds;
	return;
#endif
	mFadeFromBlackTime = milliseconds > 0 ? milliseconds : FADE_FROM_BLACK_TIME;
	mHoldBlack = false;
	mFadeToBlack = 0.0f;
	mFadeFromBlack = 1.0f;
}

void Window::fadeToBlackNow(int timeoutMs)
{
#ifdef __ANDROID__
	// (see fadeFromBlack: the screen is not taken to black before a game starts)
	(void)timeoutMs;
	mHoldBlack = false;
	mFadeToBlack = 0.0f;
	mFadeFromBlack = 0.0f;
	return;
#endif
	mHoldBlack = true;
	mFadeToBlack = 0.0f;
	mHoldBlackElapsed = 0;
	mHoldBlackTimeout = timeoutMs;
	mFadeFromBlack = 0.0f;

	unsigned int last = SDL_GetTicks();
	while (mFadeToBlack < 1.0f)
	{
		const unsigned int now = SDL_GetTicks();
		update((int)(now - last));
		last = now;

		render();
		Renderer::swapBuffers();
		SDL_Delay(2);
	}
}

// ES shows up again from the black it was held in, unless it already does (the focus came back)
void Window::releaseBlack()
{
	if (!mHoldBlack)
		return;

	mHoldBlack = false;
	mFadeFromBlack = std::max(mFadeFromBlack, mFadeToBlack);
	mFadeToBlack = 0.0f;
}

void Window::renderScreenSaver()
{
	if (mScreenSaver)
		mScreenSaver->renderScreenSaver();
}

AsyncNotificationComponent* Window::createAsyncNotificationComponent(bool actionLine)
{
	std::unique_lock<std::mutex> lock(mNotificationMessagesLock);

	AsyncNotificationComponent* pc = new AsyncNotificationComponent(this, actionLine);
	mAsyncNotificationComponent.push_back(pc);
	
	if (mAsyncNotificationComponent.size() == 1)
		PowerSaver::pause();

	return pc;
}

void Window::renderAsyncNotifications(const Transform4x4f& trans)
{
	std::unique_lock<std::mutex> lock(mNotificationMessagesLock);

#define PADDING_H  (Renderer::getScreenWidth()*0.01)

	// the corner is a global appearance setting
	const bool left = Settings::getInstance()->getString("OsdPosition") == "topleft";
	const float side = Renderer::getScreenWidth() * 0.01f;

	// below the status bar (clock, network, battery)
	float cornerY = Renderer::getScreenHeight() * 0.07f;
	float centerY = side;

	bool firstCorner = true, firstCenter = true;
	for (auto child : mAsyncNotificationComponent)
	{
		const float width = child->getSize().x();
		const bool center = child->isCentered();
		float& posY = center ? centerY : cornerY;
		bool& first = center ? firstCenter : firstCorner;
		const float posX = center ? (Renderer::getScreenWidth() - width) / 2.0f : (left ? side : Renderer::getScreenWidth() - side - width);

		float offset = child->getSize().y() + PADDING_H;

		float fadingOut = child->getFading();
		if (fadingOut != 0)
		{
			// cubic ease
			fadingOut = fadingOut - 1;
			fadingOut = Math::lerp(0, 1, fadingOut*fadingOut*fadingOut + 1);

			if (child->isClosing())
			{
				child->setPosition(posX, posY - (offset * fadingOut), 0);
				offset = offset - (offset * fadingOut);

				auto sz = child->getSize();
				Renderer::pushClipRect(Vector2i(
					(int)trans.translation()[0] + posX - PADDING_H,
					(int)trans.translation()[1] + (first ? 0 : posY)),
					Vector2i(
					(int)sz.x() + 2 * PADDING_H,
					(int)sz.y() + (first ? posY : 0)));
			}
			else
			{
				// slides in from the side it is on, or from the top
				const float hidden = 1.0f - fadingOut;
				const float slide = width * hidden;
				if (center)
					child->setPosition(posX, posY - (posY + child->getSize().y()) * hidden, 0);
				else
					child->setPosition(left ? posX - slide : posX + slide, posY, 0);
			}
		}
		else
			child->setPosition(posX, posY, 0);

		child->render(trans);

		if (fadingOut != 0 && child->isClosing())
			Renderer::popClipRect();

		posY += offset;
		first = false;
	}
}

void Window::updateAsyncNotifications(int deltaTime)
{
	std::unique_lock<std::mutex> lock(mNotificationMessagesLock);

	bool changed = false;

	for (int i = mAsyncNotificationComponent.size() - 1; i >= 0; i--)
	{
		mAsyncNotificationComponent[i]->update(deltaTime);

		if (!mAsyncNotificationComponent[i]->isRunning())
		{
			delete mAsyncNotificationComponent[i];

			auto it = mAsyncNotificationComponent.begin();
			std::advance(it, i);
			mAsyncNotificationComponent.erase(it);

			changed = true;
		}
	}

	if (changed && mAsyncNotificationComponent.size() == 0)
		PowerSaver::resume();
}

void Window::unregisterPostedFunctions(void* data)
{
	if (data == nullptr)
		return;

	std::unique_lock<std::mutex> lock(mNotificationMessagesLock);
	for (auto it = mFunctions.cbegin(); it != mFunctions.cend(); )
	{
		if ((*it).container == data)
			it = mFunctions.erase(it);
		else
			it++;
	}
}

void Window::postToUiThread(const std::function<void()>& func, void* data)
{	
	std::unique_lock<std::mutex> lock(mNotificationMessagesLock);

	PostedFunction pf;
	pf.func = func;
	pf.container = data;
	mFunctions.push_back(pf);
	if (mSleeping || !PowerSaver::getState())
	{
		mSleeping = false;
		mTimeSinceLastInput = 0;
	}

	// In power saver standby the main loop blocks in SDL_WaitEventTimeout
	// until the screensaver timeout: wake it, or the function waits for input.
	PowerSaver::pushRefreshEvent();
}

void Window::processPostedFunctions()
{
	std::unique_lock<std::mutex> lock(mNotificationMessagesLock);

	// One at a time, so what one of them deletes can still take out the ones that wait (see unregisterPostedFunctions).
	// The ones that are posted meanwhile are left for the next time
	for (size_t left = mFunctions.size(); left > 0 && !mFunctions.empty(); left--)
	{
		std::function<void()> func = std::move(mFunctions.front().func);
		mFunctions.erase(mFunctions.begin());

		lock.unlock();
		TRYCATCH("processPostedFunction", func())
		func = nullptr; // (what it holds may ask for the lock when it goes away)
		lock.lock();
	}
}

void Window::onThemeChanged(const std::shared_ptr<ThemeData>& theme)
{
	for (auto extra : mScreenExtras)
		delete extra;

	mScreenExtras.clear();

	Renderer::WholeScreen whole;
	// (the ones of the views of the library are always made: they are only seen there, where the theme draws them)
	ThemeData::setStatusElementsHidden(mStatusHidden);
	mScreenExtras = ThemeData::makeExtras(theme, "screen", this);
	ThemeData::setStatusElementsHidden(false);
	
	std::stable_sort(mScreenExtras.begin(), mScreenExtras.end(), [](GuiComponent* a, GuiComponent* b) { return b->getZIndex() > a->getZIndex(); });

	if (mBackgroundOverlay)
	{
		mBackgroundOverlay->setImage(ThemeData::getMenuTheme()->Background.fadePath);
		mBackgroundOverlay->setResize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());
	}

	if (mClock)
	{
		mClock->setFont(Font::get(FONT_SIZE_SMALL));
		mClock->setColor(0x777777FF);		
		mClock->setOrigin(Vector2f::Zero());
		mClock->setHorizontalAlignment(ALIGN_LEFT);
		mClock->setVerticalAlignment(ALIGN_TOP);
		
		// if clock element does not exist in screen view -> <view name="screen"><text name="clock"> 
		// skin it from system.helpsystem -> <view name="system"><helpsystem name="help"> )
		if (!theme->getElement("screen", "clock", "text"))
		{
			auto elem = theme->getElement("system", "help", "helpsystem");
			if (elem && elem->has("textColor"))
				mClock->setColor(elem->get<unsigned int>("textColor"));

			if (elem && (elem->has("fontPath") || elem->has("fontSize")))
				mClock->setFont(Font::getFromTheme(elem, ThemeFlags::ALL, Font::get(FONT_SIZE_MEDIUM)));
		}
		
		mClock->setPosition(Renderer::getScreenWidth()*0.92f, Renderer::getScreenHeight()*0.9965 - mClock->getFont()->getHeight());
		mClock->setSize(Renderer::getScreenWidth()*0.07f, 0);

		mClock->applyTheme(theme, "screen", "clock", ThemeFlags::ALL ^ (ThemeFlags::TEXT));
	}

	if (mControllerActivity)
		mControllerActivity->applyTheme(theme, "screen", "controllerActivity", ThemeFlags::ALL ^ (ThemeFlags::TEXT));

	if (mBatteryIndicator)
		mBatteryIndicator->applyTheme(theme, "screen", "batteryIndicator", ThemeFlags::ALL);
	
	mVolumeInfo = std::make_shared<VolumeInfoComponent>(this);
}

void Window::setGunCalibrationState(bool isCalibrating)
{
	if (isCalibrating)
	{
		if (mCalibrationText == nullptr)
		{
			mCalibrationText = std::make_shared<TextComponent>(this);
			mCalibrationText->setText(_("CALIBRATING GUN\nFire on targets to calibrate"));
			mCalibrationText->setFont(Font::get(FONT_SIZE_MEDIUM));
			mCalibrationText->setHorizontalAlignment(ALIGN_CENTER);
			mCalibrationText->setVerticalAlignment(ALIGN_CENTER);
			mCalibrationText->setPosition(0.0f, 0.0f);
			mCalibrationText->setSize(Renderer::getScreenWidth(), Renderer::getScreenHeight() / 2.1f);
			mCalibrationText->setColor(0xFFFFFFFF);
			mCalibrationText->setGlowSize(1);
			mCalibrationText->setGlowColor(0x00000040);			
		}
	}
	else
		mCalibrationText = nullptr;	
}

std::vector<GuiComponent*> Window::hitTest(int x, int y)
{
	GuiComponent* gui = peekGui();
	if (!gui)
		return std::vector<GuiComponent*>();

	auto trans = Transform4x4f::Identity();

	std::vector<GuiComponent*> ret;

	gui->hitTest(x, y, trans, &ret);

	if (mClock && mClock->isVisible())
		mClock->hitTest(x, y, trans, &ret);

	if (mRenderedHelpPrompts) // (what is not seen is not clicked)
		mHelp->hitTest(x, y, trans, &ret);

	return ret;
}

void Window::processMouseWheel(int delta)
{
	GuiComponent* gui = peekGui();
	if (!gui || isInputBlocked())
		return;

	endFling();
	auto hits = hitTest(mLastMousePoint.x(), mLastMousePoint.y());

	if (mMouseCapture != nullptr)
	{
		mMouseCapture->onMouseWheel(delta);
		return;
	}
	else
	{
		std::reverse(hits.begin(), hits.end());

		for (auto hit : hits)
			if (hit->onMouseWheel(delta))
				break;

		hitTest(mLastMousePoint.x(), mLastMousePoint.y());
	}
}

void Window::processMouseMove(int x, int y, bool touchScreen, unsigned int time)
{
	if (isInputBlocked())
		return;

	if (!touchScreen && (mLastShowCursor != -2 || x != 0 || y != 0))
	{
#if WIN32
		auto guns = InputManager::getInstance()->getGuns();
		if (guns.size() == 0 || std::find_if(guns.cbegin(), guns.cend(), [](Gun* x) { return x->name() == "Wiimote Gun"; }) == guns.cend())
#endif
		SDL_ShowCursor(1);

		mLastShowCursor = 0;
	}

	auto point = Renderer::physicalScreenToRotatedScreen(x, y);

	mLastMousePoint.x() = point.x(); mLastMousePoint.y() = point.y();

	GuiComponent* gui = peekGui();
	if (!gui || mFling.running())
		return;

	if (mMouseCapture != nullptr)
	{
		const Vector2i dragged = mFling.move(point, time);
		if (mFling.grabbed()) // (it is not where the pointer is)
		{
			mMouseCapture->onMouseMove(dragged.x(), dragged.y());
			return;
		}
	}

	auto hits = hitTest(point.x(), point.y());

	if (mMouseCapture != nullptr)
	{
		mMouseCapture->onMouseMove(point.x(), point.y());
		return;
	}
	else
	{
		std::reverse(hits.begin(), hits.end());

		for(auto hit : hits)
			hit->onMouseMove(point.x(), point.y());
	}
}

void Window::choose(GuiComponent* component)
{
	const bool ownSounds = peekGui() != nullptr && peekGui()->ownsNavigationSounds(); // (after it nothing of this may be there)

	for (; component != nullptr; component = component->getParent())
		if (component->accept())
		{
			if (!ownSounds)
				Sound::navigation(Sound::Nav::Select);
			return;
		}
}

// What opens or closes something sounds, as it does with the buttons, if what was clicked had no sound of its own
bool Window::processMouseButton(int button, bool down, int x, int y, unsigned int time)
{
	const size_t open = mGuiStack.size();
	const unsigned int sounds = Sound::navigations();

	const bool handled = click(button, down, x, y, time);

	if (mGuiStack.size() != open && Sound::navigations() == sounds)
		Sound::navigation(mGuiStack.size() > open ? Sound::Nav::Select : Sound::Nav::Back);

	return handled;
}

bool Window::click(int button, bool down, int x, int y, unsigned int time)
{
	// (the button of the help goes up wherever the pointer is now, and whatever its press did)
	if (button == 1 && mHelp->release() && !down)
		return true;

	if (isInputBlocked())
		return false;

	if (down && cancelScreenSaver())
		return true;

	auto point = Renderer::physicalScreenToRotatedScreen(x, y);

	mLastMousePoint.x() = point.x(); mLastMousePoint.y() = point.y();

	// (what has all but stopped is not taken: the press is a new one, and it can be a tap)
	if (down && button == 1 && mFling.running() && !mFling.fading())
	{
		PowerSaver::resume();
		mFling.grab(point, time);
		return true;
	}

	if (down)
	{
		endFling();
		mFling.press(point, time);
	}
	else if (button == 1 && mMouseCapture != nullptr && mMouseCapture->flings() && mFling.release(time))
	{
		PowerSaver::pause(); // (it moves with no events)
		return true;
	}

	if (mMouseCapture != nullptr)
	{
	//	auto hits = hitTest(x, y);
		mMouseCapture->onMouseClick(button, down, point.x(), point.y());
		refreshHelp();
		return true;
	}

	auto ctrls = hitTest(point.x(), point.y());
	std::reverse(ctrls.begin(), ctrls.end());

	for (auto ctrl : ctrls)		
		if (ctrl->onMouseClick(button, down, point.x(), point.y()))
		{
			refreshHelp();
			return true;
		}

	// (a click on nothing is for the whole screen, if it has something to do with it: a video that closes)
	if (button == 1 && down && peekGui() != nullptr)
		peekGui()->accept();

	return button == 1;
}

void Window::setReloadGamelistsCallback(const std::function<void()>& func)
{
    mReloadGamelistsCallback = func;
}

void Window::processStorageRequest(std::string line)
{
	static std::vector<std::string> storageQueue;
	static bool isProcessing = false;
	static bool needReload = false;

	// Helper function to process the next item in the queue
	auto processNext = [this]() {
		if (storageQueue.empty()) {
			isProcessing = false;
			if (needReload && mReloadGamelistsCallback) {
				mReloadGamelistsCallback();
				this->displayNotificationMessage(_("Reloaded the games list..."));
				needReload = false;
			}
			return;
		}
		
		// Trigger the logic for the next item
		this->processStorageRequest(""); 
	};

	// Add new incoming API request to the queue
	if (!line.empty()) {
		LOG(LogInfo) << "Storage Request Received via API: " << line;
		storageQueue.push_back(line);
		if (isProcessing) return;
	}

	if (storageQueue.empty()) return;

	// Start processing the front of the queue
	isProcessing = true;
	std::string currentTask = storageQueue.front();
	storageQueue.erase(storageQueue.begin());

	std::vector<std::string> parts = Utils::String::split(currentTask, ':');
	if (parts.empty()) { processNext(); return; }

	std::string type = parts[0];
	
	if (type == "REQUEST_MERGE" && parts.size() >= 5)
	{
		std::string deviceName  = parts[1];
		std::string deviceModel = parts[2];
		std::string deviceSize  = parts[3];
		std::string mountPoint  = parts[4];
		std::string uniqueId    = (parts.size() > 5 && !parts[5].empty()) ? parts[5] : "";

		std::string message = _("GAME DRIVE DETECTED") + "\n\n" +
							  _("DEVICE") + ": " + deviceName + "\n" +
							  _("MODEL")  + ": " + deviceModel + "\n" +
							  _("SIZE")   + ": " + deviceSize + "\n" +
							  _("MOUNT")  + ": " + mountPoint + "\n\n" +
							  _("Merge games from this drive partition now?") + "\n" + 
							  _("(This will also apply on future boots)");

		auto mergeLambda = [this, mountPoint, processNext] {
				this->displayNotificationMessage(_("Merge requested... Please wait."));
				needReload = true;

				std::thread([this, mountPoint, processNext]() {
					bool success = ApiSystem::getInstance()->mergeDrive(mountPoint);
					this->postToUiThread([this, success, processNext]() {
						if (!success) {
							this->pushGui(new GuiMsgBox(this, _("MERGE FAILED") + "\n" + _("Please check the logs."), _("OK"), [processNext] { processNext(); }));
						} else {
							processNext(); 
						}
					});
				}).detach();
		};

		if (!uniqueId.empty())
		{
			auto* msg = new GuiMsgBox(this, message,
				_("NO, IGNORE THIS TIME"), [processNext] { processNext(); },
				_("NO, IGNORE FOREVER"), [this, uniqueId, processNext] {
					this->displayNotificationMessage(_("Adding drive to ignore list..."));
					std::thread([uniqueId, processNext, this]() {
						ApiSystem::getInstance()->ignoreDevicePermanently(uniqueId);
						this->postToUiThread([processNext] { processNext(); });
					}).detach();
				},
				_("YES, MERGE DRIVE"), mergeLambda
			);
			pushGui(msg);
		}
		else
		{
			auto* msg = new GuiMsgBox(this, message,
				_("YES"), mergeLambda, 
				_("NO"), [processNext] { processNext(); }
			);
			pushGui(msg);
		}
	}
	else if (type == "REQUEST_FORMAT" && parts.size() >= 2)
	{
		std::string deviceName = parts[1];
		std::string deviceModel = (parts.size() > 2 && !parts[2].empty()) ? parts[2] : _("N/A");
		std::string deviceSize = (parts.size() > 3 && !parts[3].empty()) ? parts[3] : _("N/A");
		std::string uniqueId = (parts.size() > 4 && !parts[4].empty()) ? parts[4] : "";

		std::string message = _("NEW DRIVE DETECTED") + "\n\n" +
							_("DEVICE") + ": " + deviceName + "\n" +
							_("MODEL") + ": " + deviceModel + "\n" +
							_("SIZE") + ": " + deviceSize + "\n\n" +
							_("Format and prepare this drive for game storage?") + "\n" +
							_("(ALL EXISTING DATA WILL BE ERASED)");
		
		auto formatLambda = [this, deviceName, processNext] {
			this->displayNotificationMessage(_("Starting format process..."));
			needReload = true;

			std::thread([this, deviceName, processNext]() {
				std::string fsType = SystemConf::getInstance()->get("system.external_disk_format");
				if (fsType.empty()) fsType = "btrfs";
				bool success = ApiSystem::getInstance()->prepareDrive(deviceName, fsType);
				this->postToUiThread([this, success, processNext]() {
					if (!success) {
						this->pushGui(new GuiMsgBox(this, _("FORMAT FAILED") + "\n" + _("Please check the logs."), _("OK"), [processNext] { processNext(); }));
					} else {
						processNext();
					}
				});
			}).detach(); 
		};

		auto confirmLambda = [this, formatLambda, processNext] {
			this->pushGui(new GuiMsgBox(this, _("Are you sure?"), 
				_("NO"), [processNext] { processNext(); }, 
				_("YES"), formatLambda));
		};

		if (!uniqueId.empty())
		{
			auto* msg = new GuiMsgBox(this, message,
				_("NO, IGNORE THIS TIME"), [processNext] { processNext(); },
				_("NO, IGNORE FOREVER"), [this, uniqueId, processNext] {
					this->displayNotificationMessage(_("Adding drive to ignore list..."));
					std::thread([uniqueId, processNext, this]() {
						ApiSystem::getInstance()->ignoreDevicePermanently(uniqueId);
						this->postToUiThread([processNext] { processNext(); });
					}).detach();
				},
				_("YES, FORMAT & MERGE"), confirmLambda
			);
			pushGui(msg);
		}
		else
		{
			auto* msg = new GuiMsgBox(this, message,
				_("NO, IGNORE"), [processNext] { processNext(); },
				_("YES, FORMAT & MERGE"), confirmLambda
			);
			pushGui(msg);
		}
	}
	else {
		// Cleanup
		processNext();
	}
}
