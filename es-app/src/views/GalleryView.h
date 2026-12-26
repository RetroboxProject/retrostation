#pragma once
#ifndef ES_APP_VIEWS_GALLERY_VIEW_H
#define ES_APP_VIEWS_GALLERY_VIEW_H

#include "CacheMaker.h"
#include "components/ImageComponent.h"
#include "components/TextComponent.h"
#include "views/ScrollPage.h"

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
class GalleryView : public ScrollPage
{
public:
	explicit GalleryView(Window* window);
	~GalleryView() override;

	static bool hasScreenshots();

	// The library changed (a game was added, renamed or taken away): the names of the games are made again
	static void libraryChanged();

	void onShow() override;
	bool input(InputConfig* config, Input input) override;
	std::vector<HelpPrompt> getHelpPrompts() override;
	void openOptions() override;

protected:
	void renderPage(const Transform4x4f& trans) override;
	void updatePage(int deltaTime) override;
	void move(int dx, int dy) override;
	float scrollTop() const override { return mTop - mGap * 0.5f; }
	float scrollRoom() const override { return mRows * (mCell + mGap); }
	float contentHeight() const override { return mContentH; }
	float wheelStep() const override { return (mCell + mGap) * 0.5f; }
	int itemAt(int x, int y) const override;
	void select(int index) override;
	void open() override;
	void openMenu() override;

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
	void openCalendar();
	void goToDay(int day);
	Group group() const;
	void relayout();
	void refreshName();
	void confirmDelete();
	void deleteSelected();
	ImageComponent* thumbnail(int index);
	void stashThumbs();
	void restoreThumbs();

	// The thumbnails are small pictures kept in the cache folder, made one by one in a thread of their own: the
	// screenshots are big and decoding twenty of them to fill the first screen would stop everything
	std::string thumbnailPath(const Entry& entry) const;

	CacheMaker mThumbMaker;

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
	std::unique_ptr<TextComponent> mGroupTitle;
	std::unique_ptr<TextComponent> mGroupCount; // how many captures it has
	std::unique_ptr<TextComponent> mEmpty;

	int mSelected;
	int mColumns;
	int mRows;      // the rows that fit
	float mCell;
	float mGap;
	float mLeft;
	float mTop;
};

#endif
