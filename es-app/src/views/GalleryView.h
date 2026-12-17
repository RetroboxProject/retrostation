#pragma once
#ifndef ES_APP_VIEWS_GALLERY_VIEW_H
#define ES_APP_VIEWS_GALLERY_VIEW_H

#include "GuiComponent.h"
#include "components/ImageComponent.h"
#include "components/TextComponent.h"
#include "MultiStateInput.h"
#include "views/HeldDirection.h"
#include "views/PointerScroll.h"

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

	// The library changed (a game was added, renamed or taken away): the names of the games are made again
	static void libraryChanged();

	void onShow() override;
	bool input(InputConfig* config, Input input) override;
	bool onMouseClick(int button, bool pressed, int x, int y) override;
	void onMouseMove(int x, int y) override;
	bool onMouseWheel(int delta) override;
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
		int day;          // year * 10000 + month * 100 + day, of the capture
		std::string game; // the game it is of ("Name (Console)"), for the groups
		std::string gameKey; // the same in lowercase, to sort them
	};

	// What is on the screen is a list of rows: the headers of the groups and the rows of thumbnails
	struct Row
	{
		bool header;
		std::string text;
		std::string total; // (headers) how many captures the group has
		int first;   // the first capture of a row of thumbnails
		int count;   // how many it has
		float y;     // from the top of the content
		float h;
	};

	enum class Group { NONE, GAME, DATE };

	void load();
	void regroup(const std::string& keepPath);
	void ensureVisible();
	void openOptions();
	void openCalendar();
	void goToDay(int day);
	Group group() const;
	void relayout();
	void move(int dx, int dy);
	void refreshName();
	void openMenu();
	void openViewer();
	float maxScroll() const;
	int itemAt(int x, int y) const;
	void confirmDelete();
	void deleteSelected();
	void close();
	ImageComponent* thumbnail(int index);
	void stashThumbs();
	void restoreThumbs();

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
	std::vector<Row> mRowList;
	std::vector<int> mRowOf; // the row of each capture
	float mContentH = 0;
	std::map<std::string, std::string> mGameNames; // file name without extension (lower case) -> "Name (Console)"
	bool mGameNamesBuilt = false;
	unsigned int mNamesRevision = 0;
	std::map<int, std::unique_ptr<ImageComponent>> mThumbs;
	std::map<std::string, std::unique_ptr<ImageComponent>> mStash; // the pictures kept while the captures are put in another order
	std::unique_ptr<TextComponent> mName;
	std::unique_ptr<TextComponent> mCount;
	std::unique_ptr<TextComponent> mHeader;      // the title of a group
	std::unique_ptr<TextComponent> mHeaderCount; // and how many captures it has
	std::unique_ptr<TextComponent> mEmpty;

	int mSelected;
	int mColumns;
	int mRows;      // the rows that fit
	float mCell;
	float mGap;
	float mLeft;
	float mTop;
	float mScroll;  // in pixels, it follows mTarget
	float mTarget;
	HeldDirection mHeld;
	MultiStateInput mOKButton;
	PointerScroll mPointer;
};

#endif
