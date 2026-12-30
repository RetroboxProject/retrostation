#include "ContentInstaller.h"
#include "Window.h"
#include "components/AsyncNotificationComponent.h"
#include "utils/StringUtil.h"
#include "ApiSystem.h"
#include "LocaleES.h"
#ifdef __ANDROID__
#include "guis/GuiMsgBox.h"
#include "platform/android/AndroidBridge.h"
#endif

#define ICONINDEX _U("\uF019 ")

ContentInstaller*						ContentInstaller::mInstance = nullptr;
std::mutex								ContentInstaller::mLock;
std::list<std::pair<int, std::string>>	ContentInstaller::mQueue;
std::list<std::pair<int, std::string>>	ContentInstaller::mProcessingQueue;
std::list<IContentInstalledNotify*>		ContentInstaller::mNotification;

void ContentInstaller::Enqueue(Window* window, ContentType type, const std::string contentName)
{
	std::unique_lock<std::mutex> lock(mLock);

	for (auto item : mProcessingQueue)
		if (item.first == type && item.second == contentName)
			return;

	for (auto item : mQueue)
		if (item.first == type && item.second == contentName)
			return;

	mQueue.push_back(std::pair<int, std::string>(type, contentName));

	if (mInstance == nullptr)
		mInstance = new ContentInstaller(window);

	mInstance->updateNotificationComponentTitle(true);
}

bool ContentInstaller::IsInQueue(ContentType type, const std::string contentName)
{
	std::unique_lock<std::mutex> lock(mLock);

	for (auto item : mProcessingQueue)
		if (item.first == type && item.second == contentName)
			return true;

	for (auto item : mQueue)
		if (item.first == type && item.second == contentName)
			return true;

	return false;
}

ContentInstaller::ContentInstaller(Window* window)
{
	mInstance = this;

	mCurrent = 0;
	mQueueSize = 0;

	mWindow = window;

	mWndNotification = mWindow->createAsyncNotificationComponent();
	mHandle = new std::thread(&ContentInstaller::threadUpdate, this);
}

ContentInstaller::~ContentInstaller()
{
	mHandle = nullptr;

	mWndNotification->close();
	mWndNotification = nullptr;
}

void ContentInstaller::updateNotificationComponentTitle(bool incQueueSize)
{
	if (incQueueSize)
		mQueueSize++;

	std::string cnt = " " + std::to_string(mCurrent) + "/" + std::to_string(mQueueSize);
	mWndNotification->updateTitle(ICONINDEX + _("DOWNLOADING")+ cnt);
}

void ContentInstaller::updateNotificationComponentContent(const std::string info)
{
	auto pos = info.find(">>>");
	if (pos != std::string::npos)
	{
		std::string percent(info.substr(pos));
		percent = Utils::String::replace(percent, ">", "");
		percent = Utils::String::replace(percent, "%", "");
		percent = Utils::String::replace(percent, " ", "");

		int value = atoi(percent.c_str());

		std::string text(info.substr(0, pos));
		text = Utils::String::trim(text);

		mWndNotification->updatePercent(value);
		mWndNotification->updateText(text);
	}
	else
	{
		mWndNotification->updatePercent(-1);
		mWndNotification->updateText(info);
	}
}

void ContentInstaller::threadUpdate()
{
	mCurrent = 0;

	// Wait for an event to say there is something in the queue
	std::unique_lock<std::mutex> lock(mLock);

	while (true)
	{
		if (mQueue.empty())
			break;

		mCurrent++;
		updateNotificationComponentTitle(false);

		auto data = mQueue.front();
		mQueue.pop_front();
		mProcessingQueue.push_back(data);

		lock.unlock();

		std::pair<std::string, int> updateStatus;
		bool success = false;

		if (data.first == ContentType::CONTENT_THEME_INSTALL)
		{
			updateStatus = ApiSystem::getInstance()->installBatoceraTheme(data.second, [this](const std::string info)
			{
				updateNotificationComponentContent(info);
			});

			if (updateStatus.second == 0)
			{
				success = true;
				mWindow->displayNotificationMessage(ICONINDEX + data.second + " : " + _("THEME INSTALLED SUCCESSFULLY"));
			}
			else
			{
				std::string error = _("AN ERROR OCCURRED") + std::string(": ") + updateStatus.first;
				mWindow->displayNotificationMessage(ICONINDEX + error);
			}

		}
		else if (data.first == ContentType::CONTENT_THEME_UNINSTALL)
		{
			updateStatus = ApiSystem::getInstance()->uninstallBatoceraTheme(data.second, [this](const std::string info)
			{
				updateNotificationComponentContent(info);
			});

			if (updateStatus.second == 0)
			{
				success = true;
				mWindow->displayNotificationMessage(ICONINDEX + data.second + " : " + _("THEME UNINSTALLED SUCCESSFULLY"));
			}
			else
			{
				std::string error = _("AN ERROR OCCURRED") + std::string(": ") + updateStatus.first;
				mWindow->displayNotificationMessage(ICONINDEX + error);
			}

		}
		else if (data.first == ContentType::CONTENT_BEZEL_INSTALL)
		{
			updateStatus = ApiSystem::getInstance()->installBatoceraBezel(data.second, [this](const std::string info)
			{
				updateNotificationComponentContent(info);
			});

			if (updateStatus.second == 0)
			{
				success = true;
				mWindow->displayNotificationMessage(ICONINDEX + data.second + " : " + _("BEZELS INSTALLED SUCCESSFULLY"));
			}
			else
			{
				std::string error = _("AN ERROR OCCURRED") + std::string(": ") + updateStatus.first;
				mWindow->displayNotificationMessage(ICONINDEX + error);
			}
		}
		else if (data.first == ContentType::CONTENT_BEZEL_UNINSTALL)
		{
			updateStatus = ApiSystem::getInstance()->uninstallBatoceraBezel(data.second, [this](const std::string info)
			{
				updateNotificationComponentContent(info);
			});

			if (updateStatus.second == 0)
			{
				success = true;
				mWindow->displayNotificationMessage(ICONINDEX + data.second + " : " + _("BEZELS UNINSTALLED SUCCESSFULLY"));
			}
			else
			{
				std::string error = _("AN ERROR OCCURRED") + std::string(": ") + updateStatus.first;
				mWindow->displayNotificationMessage(ICONINDEX + error);
			}
		}
		else if (data.first == ContentType::CONTENT_STORE_INSTALL)
		{
			updateStatus = ApiSystem::getInstance()->installBatoceraStorePackage(data.second, [this](const std::string info)
			{
				updateNotificationComponentContent(info);
			});

			if (updateStatus.second == 0)
			{
				success = true;
				mWindow->displayNotificationMessage(ICONINDEX + data.second + " : " + _("PACKAGE INSTALLED SUCCESSFULLY"));
			}
			else
			{
				std::string error = _("AN ERROR OCCURRED") + std::string(": ") + updateStatus.first;
				mWindow->displayNotificationMessage(ICONINDEX + error);
			}
		}
		else if (data.first == ContentType::CONTENT_STORE_UNINSTALL)
		{
			updateStatus = ApiSystem::getInstance()->uninstallBatoceraStorePackage(data.second, [this](const std::string info)
			{
				updateNotificationComponentContent(info);
			});

			if (updateStatus.second == 0)
			{
				success = true;
				mWindow->displayNotificationMessage(ICONINDEX + data.second + " : " + _("PACKAGE REMOVED SUCCESSFULLY"));
			}
			else
			{
				std::string error = _("AN ERROR OCCURRED") + std::string(": ") + updateStatus.first;
				mWindow->displayNotificationMessage(ICONINDEX + error);
			}
		}
#ifdef __ANDROID__
		else if (data.first == ContentType::CONTENT_APP_UPDATE || data.first == ContentType::CONTENT_APK_INSTALL)
		{
			const bool itself = data.first == ContentType::CONTENT_APP_UPDATE;
			const size_t url = data.second.find(' ') + 1, label = data.second.find(' ', url) + 1;
			const std::string package = itself ? "" : data.second.substr(0, url - 1);
			const std::string name = itself ? "RetroStation" : data.second.substr(label);
			const bool update = itself || AndroidBridge::run("android-installed " + package) == 0;

			updateStatus = ApiSystem::getInstance()->installApk(
				itself ? "android-update " + data.second : "android-install " + data.second.substr(0, label - 1), name, [this](const std::string info)
			{
				updateNotificationComponentContent(info);
			});

			success = updateStatus.second == 0;

			Window* window = mWindow;
			if (updateStatus.second == AndroidBridge::RESULT_DENIED)
				window->postToUiThread([window, updateStatus]
				{
					window->pushGui(new GuiMsgBox(window, updateStatus.first,
						_("OPEN SETTINGS"), [] { AndroidBridge::run("android-permission updates ask"); },
						_("CANCEL"), nullptr, ICON_INFORMATION));
				});
			else if (updateStatus.second == AndroidBridge::RESULT_CONFLICT)
				window->postToUiThread([window, updateStatus] { window->pushGui(new GuiMsgBox(window, updateStatus.first, _("OK"), nullptr, ICON_ERROR)); });
			else if (!success && !updateStatus.first.empty())
				window->displayNotificationMessage(ICONINDEX + updateStatus.first);
			else if (success && update)
				window->displayNotificationMessage(ICONINDEX + Utils::String::replace(_("%s IS UP TO DATE"), "%s", name));
			else if (success) // (RetroArch: it comes without cores)
				window->postToUiThread([window, package, name]
				{
					window->pushGui(new GuiMsgBox(window, Utils::String::replace(_("%s IS INSTALLED"), "%s", name) + "\n\n" +
						_("Open it and download the cores of your games: Main Menu > Online Updater > Core Downloader"),
						_("OPEN RETROARCH"), [package] { AndroidBridge::run("android-launch " + package); },
						_("CLOSE"), nullptr, ICON_INFORMATION));
				});
		}
#endif

		OnContentInstalled(data.first, data.second, success);

		lock.lock();
		mProcessingQueue.remove(data);
	}

	delete this;
	mInstance = nullptr;
}

void ContentInstaller::OnContentInstalled(int contentType, std::string contentName, bool success)
{
	std::unique_lock<std::mutex> lock(mLock);

	for (IContentInstalledNotify* n : mNotification)
		n->OnContentInstalled(contentType, contentName, success);
}

void ContentInstaller::RegisterNotify(IContentInstalledNotify* instance)
{
	std::unique_lock<std::mutex> lock(mLock);
	mNotification.push_back(instance);
}

void ContentInstaller::UnregisterNotify(IContentInstalledNotify* instance)
{
	std::unique_lock<std::mutex> lock(mLock);

	for (auto it = mNotification.cbegin(); it != mNotification.cend(); it++)
	{
		if ((*it) == instance)
		{
			mNotification.erase(it);
			return;
		}
	}
}
