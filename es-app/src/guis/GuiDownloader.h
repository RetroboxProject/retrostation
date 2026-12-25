#pragma once
#ifndef ES_APP_GUIS_GUI_DOWNLOADER_H
#define ES_APP_GUIS_GUI_DOWNLOADER_H

#include "ContentInstaller.h"
#include "components/BusyComponent.h"
#include "components/ComponentGrid.h"
#include "guis/GuiSettings.h"

#include <atomic>
#include <chrono>
#include <functional>
#include <future>
#include <memory>
#include <thread>

// What the menus that download something have in common (the content, the themes, the bezels): a list of what there is, each one
// with its state, its details and maybe a picture; and what can be done with it. A menu as any other: see GuiSettings
class GuiDownloader : public GuiSettings, IContentInstalledNotify
{
public:
	~GuiDownloader();

	void update(int deltaTime) override;
	void render(const Transform4x4f& parentTrans) override;

	// (from the thread of the downloads)
	void OnContentInstalled(int contentType, std::string contentName, bool success) override;

protected:
	enum class Reload { NOTHING, DOWNLOAD, STATE, LIST }; // everything, what is installed, or only what is seen

	struct Content
	{
		std::string id;       // for the installer
		std::string name;
		std::string details;
		std::string picture;  // the address of one
		std::string about;    // over what can be done with it
		bool installed = false;
		bool fixed = false;   // in use: it cannot be removed
	};

	// "install" and "uninstall" are the kinds of content it has, for ContentInstaller
	GuiDownloader(Window* window, const std::string& title, bool tabbedUI, ContentInstaller::ContentType install, ContentInstaller::ContentType uninstall);

	virtual void load(Reload what) = 0;
	virtual void remove(const Content& content) = 0;

	void reload(Reload what) { mReload = what; }

	// Does "work" (that takes long: it asks the network) in a thread of its own while the menu, that is there and can be left, says
	// to wait; and then "done" with what it gives, once the menu is in its place. One at a time
	template<typename T>
	void loadWith(const std::function<T()>& work, const std::function<void(const T&)>& done)
	{
		if (mBusy != nullptr)
			return;

		auto result = std::make_shared<std::promise<T>>();
		std::shared_future<T> ready = result->get_future();
		std::thread([work, result] { result->set_value(work()); }).detach();

		mIsReady = [ready] { return ready.wait_for(std::chrono::seconds(0)) == std::future_status::ready; };
		mDone = [ready, done] { done(ready.get()); };
		mBusy = std::make_unique<BusyComponent>(mWindow, _("PLEASE WAIT"));
		mBusy->setSize(getSize());
	}

	// The list is made between these two
	void beginList(bool keepCursor = true);
	void endList();
	void addContent(const Content& content, bool pictures);

	void OnTabChanged(int newIndex) override { reload(Reload::LIST); }

private:
	void showOptions(const Content& content);

	const ContentInstaller::ContentType mInstall;
	const ContentInstaller::ContentType mUninstall;
	std::atomic<Reload> mReload { Reload::DOWNLOAD };
	int mCursorToKeep = -1;

	// What is being loaded (see loadWith)
	std::unique_ptr<BusyComponent> mBusy;
	std::function<bool()> mIsReady;
	std::function<void()> mDone;
};

#endif // ES_APP_GUIS_GUI_DOWNLOADER_H
