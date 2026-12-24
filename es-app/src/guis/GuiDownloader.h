#pragma once
#ifndef ES_APP_GUIS_GUI_DOWNLOADER_H
#define ES_APP_GUIS_GUI_DOWNLOADER_H

#include "ContentInstaller.h"
#include "components/ComponentGrid.h"
#include "guis/GuiSettings.h"

#include <atomic>

class ImageComponent;
class TextComponent;

// What the menus that download something have in common (the content, the themes, the bezels): a list of what there is, each one
// with its state, its details and maybe a picture; and what can be done with it. A menu as any other: see GuiSettings
class GuiDownloader : public GuiSettings, IContentInstalledNotify
{
public:
	~GuiDownloader();

	void update(int deltaTime) override;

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
	GuiDownloader(Window* window, const std::string& title, const std::string& subtitle, bool tabbedUI, ContentInstaller::ContentType install, ContentInstaller::ContentType uninstall);

	virtual void load(Reload what) = 0;
	virtual void remove(const Content& content) = 0;

	void reload(Reload what) { mReload = what; }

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
};

#endif // ES_APP_GUIS_GUI_DOWNLOADER_H
