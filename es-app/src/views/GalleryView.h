#pragma once
#ifndef ES_APP_VIEWS_GALLERY_VIEW_H
#define ES_APP_VIEWS_GALLERY_VIEW_H

#include "GuiComponent.h"
#include "components/ImageComponent.h"
#include "components/TextComponent.h"
#include "MultiStateInput.h"
#include "views/Wallpaper.h"

#include <atomic>
#include <condition_variable>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include <memory>
#include <string>
#include <vector>

class FileData;
class SystemData;

// A photo gallery of the screenshots: thumbnails in a grid, like the tiles of Home, and under them the full
// name of the file that has the cursor (usually the game and the date and time of the capture)
class GalleryView : public GuiComponent
{
public:
	explicit GalleryView(Window* window);
	~GalleryView() override;

	static bool hasScreenshots();

	void onShow() override;
	bool input(InputConfig* config, Input input) override;
	void update(int deltaTime) override;
	void render(const Transform4x4f& parentTrans) override;
	std::vector<HelpPrompt> getHelpPrompts() override;

private:
	struct Entry
	{
		std::string path;
		std::string name;
		long modified;
		FileData* file;
	};

	void load();
	void relayout();
	void move(int dx, int dy);
	void refreshName();
	void openMenu();
	void confirmDelete();
	void deleteSelected();
	void close();
	ImageComponent* thumbnail(int index);

	// The thumbnails are small pictures kept in the cache folder, made one by one in a thread of their own: the
	// screenshots are big and decoding twenty of them to fill the first screen would stop everything
	std::string thumbnailPath(const Entry& entry) const;
	void workerLoop();

	std::thread mWorker;
	std::mutex mLock;
	std::condition_variable mWake;
	std::vector<std::pair<std::string, std::string>> mJobs; // the picture and where its thumbnail goes; the newest asked goes first
	std::set<std::string> mQueued, mDone, mFailed;
	bool mStop = false;

	std::vector<Entry> mEntries;
	std::map<int, std::unique_ptr<ImageComponent>> mThumbs;
	std::unique_ptr<TextComponent> mName;
	std::unique_ptr<TextComponent> mCount;
	std::unique_ptr<TextComponent> mEmpty;
	std::unique_ptr<WallpaperView> mWallpaper;

	int mSelected;
	int mColumns;
	int mRows;      // the rows that fit
	float mCell;
	float mGap;
	float mLeft;
	float mTop;
	float mScroll;  // in rows, it follows mTarget
	float mTarget;
	int mHeldDx, mHeldDy, mHeldMs;
	MultiStateInput mOKButton;
};

#endif
