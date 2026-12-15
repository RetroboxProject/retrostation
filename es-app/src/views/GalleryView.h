#pragma once
#ifndef ES_APP_VIEWS_GALLERY_VIEW_H
#define ES_APP_VIEWS_GALLERY_VIEW_H

#include "GuiComponent.h"
#include "components/ImageComponent.h"
#include "components/TextComponent.h"
#include "MultiStateInput.h"
#include "views/SlideIn.h"
#include "views/Wallpaper.h"

#include <map>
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
	// Opens it over what is on screen
	static void open(Window* window);

	~GalleryView() override;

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

	explicit GalleryView(Window* window);

	void load();
	void relayout();
	void move(int dx, int dy);
	void refreshName();
	void openMenu();
	void confirmDelete();
	void deleteSelected();
	void startClose();
	ImageComponent* thumbnail(int index);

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
	SlideIn mSlide;
	bool mDeleting;
};

#endif
