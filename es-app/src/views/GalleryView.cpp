#include "Sound.h"
#include "views/GalleryView.h"

#include "guis/GuiGalleryCalendar.h"
#include "guis/GuiGameOptions.h"
#include "guis/GuiMenu.h"
#include "guis/GuiSettings.h"
#include "Settings.h"
#include "guis/GuiImageViewer.h"
#include "guis/GuiMsgBox.h"
#include "guis/GuiSideMenu.h"
#include "views/MainTabs.h"
#include "views/ViewController.h"
#include "FileData.h"
#include "InputConfig.h"
#include "LocaleES.h"
#include "PlatformId.h"
#include "SystemData.h"
#include "ThemeData.h"
#include "Window.h"
#include "renderers/Renderer.h"
#include "resources/Font.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"

#include "Paths.h"
#include <FreeImage.h>
#include <algorithm>
#include <cmath>
#include <functional>

// The directions that are held repeat, as in the game lists
static const int REPEAT_DELAY = 380;
static const int REPEAT_RATE = 85;

static unsigned int sLibraryRevision = 0;

void GalleryView::libraryChanged()
{
	sLibraryRevision++;
}

// Whether there is any screenshot to show
bool GalleryView::hasScreenshots()
{
	for (SystemData* system : SystemData::sSystemVector)
		if (system->hasPlatformId(PlatformIds::IMAGEVIEWER) && !system->getRootFolder()->getFilesRecursive(GAME).empty())
			return true;

	return false;
}

GalleryView::GalleryView(Window* window)
	: GuiComponent(window), mSelected(0), mColumns(1), mRows(1), mCell(100), mGap(10), mLeft(0), mTop(0), mScroll(0), mTarget(0),
	mHeldDx(0), mHeldDy(0), mHeldMs(0), mOKButton("OK")
{
	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());

	mName = std::unique_ptr<TextComponent>(new TextComponent(window));
	mCount = std::unique_ptr<TextComponent>(new TextComponent(window));
	mHeader = std::unique_ptr<TextComponent>(new TextComponent(window));
	mHeaderCount = std::unique_ptr<TextComponent>(new TextComponent(window));
	mEmpty = std::unique_ptr<TextComponent>(new TextComponent(window));
	mEmpty->setText(_("THERE ARE NO SCREENSHOTS"));

	load();
	relayout();
	refreshName();
}

GalleryView::~GalleryView()
{
	{
		std::unique_lock<std::mutex> lock(mLock);
		mStop = true;
		mJobs.clear();
	}

	mWake.notify_all();
	if (mWorker.joinable())
		mWorker.join();
}

// Where the thumbnail of a screenshot is (it changes with the file, so a replaced picture is made again)
std::string GalleryView::thumbnailPath(const Entry& entry) const
{
	const size_t hash = std::hash<std::string>()(entry.path + "|" + std::to_string(entry.modified));
	return Paths::getUserEmulationStationPath() + "/cache/gallery/" + std::to_string(hash) + ".jpg";
}

// Makes the thumbnails that are asked for, the last asked first (what is on the screen)
void GalleryView::workerLoop()
{
	for (;;)
	{
		std::pair<std::string, std::string> job;
		{
			std::unique_lock<std::mutex> lock(mLock);
			mWake.wait(lock, [this] { return mStop || !mJobs.empty(); });
			if (mStop)
				return;

			job = mJobs.back();
			mJobs.pop_back();
		}

		bool made = false;
		FREE_IMAGE_FORMAT format = FIF_UNKNOWN;
#if WIN32
		format = FreeImage_GetFileTypeU(Utils::String::convertToWideString(job.first).c_str(), 0);
		FIBITMAP* image = format == FIF_UNKNOWN ? nullptr : FreeImage_LoadU(format, Utils::String::convertToWideString(job.first).c_str());
#else
		format = FreeImage_GetFileType(job.first.c_str(), 0);
		FIBITMAP* image = format == FIF_UNKNOWN ? nullptr : FreeImage_Load(format, job.first.c_str());
#endif
		if (image != nullptr)
		{
			const int width = (int)FreeImage_GetWidth(image), height = (int)FreeImage_GetHeight(image);
			const int side = 480; // enough for a cell at 1080p, and light
			const float ratio = std::min(1.0f, (float)side / (float)std::max(1, std::max(width, height)));

			FIBITMAP* small = FreeImage_Rescale(image, std::max(1, (int)(width * ratio)), std::max(1, (int)(height * ratio)), FILTER_BILINEAR);
			FreeImage_Unload(image);

			if (small != nullptr)
			{
				FIBITMAP* flat = FreeImage_ConvertTo24Bits(small);
				FreeImage_Unload(small);

				if (flat != nullptr)
				{
#if WIN32
					made = FreeImage_SaveU(FIF_JPEG, flat, Utils::String::convertToWideString(job.second).c_str(), JPEG_QUALITYGOOD) != 0;
#else
					made = FreeImage_Save(FIF_JPEG, flat, job.second.c_str(), JPEG_QUALITYGOOD) != 0;
#endif
					FreeImage_Unload(flat);
				}
			}
		}

		if (made)
			Utils::FileSystem::forgetFile(job.second); // (it was asked for before it existed)

		std::unique_lock<std::mutex> lock(mLock);
		// (a picture that could not be made small is shown as it is: its thumbnail is itself)
		mDone.insert(job.second);
		if (!made)
			mFailed.insert(job.second);
	}
}

// The files of the screenshots system, the newest first
void GalleryView::load()
{
	for (SystemData* system : SystemData::sSystemVector)
	{
		if (!system->hasPlatformId(PlatformIds::IMAGEVIEWER))
			continue;

		for (FileData* file : system->getRootFolder()->getFilesRecursive(GAME))
		{
			Entry entry;
			entry.path = file->getPath();
			entry.name = Utils::FileSystem::getFileName(entry.path);
			entry.modified = (long)Utils::FileSystem::getFileModificationDate(entry.path).getTime();
			entry.file = file;

			const time_t when = (time_t)entry.modified;
			tm local = *localtime(&when);
			entry.day = (local.tm_year + 1900) * 10000 + (local.tm_mon + 1) * 100 + local.tm_mday;
			mEntries.push_back(entry);
		}
	}

	std::stable_sort(mEntries.begin(), mEntries.end(), [](const Entry& a, const Entry& b)
	{
		return a.modified != b.modified ? a.modified > b.modified : a.name < b.name;
	});
}

void GalleryView::relayout()
{
	auto theme = ThemeData::getMenuTheme();
	const float W = mSize.x(), H = mSize.y();

	const float topSpace = H * 0.11f;
	const float bottomSpace = H * 0.17f; // the name and the help bar
	mGap = H * 0.02f;
	mCell = H * 0.2f;

	mColumns = std::max(1, (int)((W * 0.94f + mGap) / (mCell + mGap)));
	mRows = std::max(1, (int)((H - topSpace - bottomSpace + mGap) / (mCell + mGap)));

	// the cells share the width
	mCell = std::min(mCell, (W * 0.94f - (mColumns - 1) * mGap) / mColumns);
	mLeft = (W - (mColumns * mCell + (mColumns - 1) * mGap)) / 2;
	mTop = topSpace;

	float nameH = std::max(16.0f, H * 0.045f);
	mName->setFont(Font::get((int)(nameH * 0.7f), theme->Title.font->getPath()));
	mName->setHorizontalAlignment(ALIGN_CENTER);
	mName->setVerticalAlignment(ALIGN_CENTER);
	mName->setPosition(W * 0.03f, H - bottomSpace + H * 0.01f);
	mName->setSize(W * 0.94f, nameH);

	mCount->setFont(theme->TextSmall.font);
	mCount->setHorizontalAlignment(ALIGN_CENTER);
	mCount->setVerticalAlignment(ALIGN_CENTER);
	mCount->setPosition(W * 0.03f, H - bottomSpace + H * 0.01f + nameH);
	mCount->setSize(W * 0.94f, nameH * 0.7f);

	mHeader->setFont(theme->Title.font);
	mHeader->setColor(theme->Text.color);
	mHeader->setHorizontalAlignment(ALIGN_LEFT);
	mHeader->setVerticalAlignment(ALIGN_CENTER);
	mHeaderCount->setFont(theme->TextSmall.font);
	mHeaderCount->setColor(faintText(0xA0));
	mHeaderCount->setHorizontalAlignment(ALIGN_RIGHT);
	mHeaderCount->setVerticalAlignment(ALIGN_CENTER);

	mEmpty->setFont(theme->Text.font);
	mEmpty->setHorizontalAlignment(ALIGN_CENTER);
	mEmpty->setPosition(0, H * 0.45f);
	mEmpty->setSize(W, H * 0.1f);

	mThumbs.clear();
	mStash.clear(); // (the cells have another size)
	regroup(mEntries.empty() || mSelected >= (int)mEntries.size() ? "" : mEntries[mSelected].path);
}

// The name of a capture without what the emulator adds to it (the date and the time: "Game-20261216-203055")
static std::string gameStem(const std::string& fileName)
{
	std::string stem = Utils::FileSystem::getStem(fileName);

	for (int i = 0; i < 2; i++)
	{
		const size_t dash = stem.rfind('-');
		if (dash == std::string::npos || dash == 0 || stem.size() - dash - 1 < 4)
			break;

		bool digits = true;
		for (size_t j = dash + 1; j < stem.size(); j++)
			digits = digits && stem[j] >= '0' && stem[j] <= '9';

		if (!digits)
			break;

		stem = stem.substr(0, dash);
	}

	return stem;
}

GalleryView::Group GalleryView::group() const
{
	const std::string value = Settings::getInstance()->getString("GalleryGroup");
	return value == "game" ? Group::GAME : value == "date" ? Group::DATE : Group::NONE;
}

// Puts the captures in order for the way they are grouped (by game, by day, or all together) and makes the rows:
// the headers of the groups and the rows of thumbnails. The cursor stays on the capture it had.
void GalleryView::regroup(const std::string& keepPath)
{
	const Group mode = group();
	stashThumbs();

	if (mode == Group::GAME)
	{
		// the games of the library, to put the name and the console of each capture (built again only when the library changes, it is a lot of files)
		if (!mGameNamesBuilt || mNamesRevision != sLibraryRevision)
		{
			mGameNamesBuilt = true;
			mNamesRevision = sLibraryRevision;
			mGameNames.clear();

			for (SystemData* system : SystemData::sSystemVector)
			{
				if (system->isCollection() || system->hasPlatformId(PlatformIds::IMAGEVIEWER))
					continue;

				for (FileData* file : system->getRootFolder()->getFilesRecursive(GAME))
					mGameNames.insert(std::make_pair(Utils::String::toLower(Utils::FileSystem::getStem(file->getPath())), file->getName() + " (" + system->getFullName() + ")"));
			}
		}

		for (Entry& entry : mEntries)
		{
			const std::string stem = gameStem(entry.name);
			auto found = mGameNames.find(Utils::String::toLower(stem));
			entry.game = found != mGameNames.end() ? found->second : stem;
			entry.gameKey = Utils::String::toLower(entry.game);
		}

		std::stable_sort(mEntries.begin(), mEntries.end(), [](const Entry& a, const Entry& b)
		{
			if (a.gameKey != b.gameKey)
				return a.gameKey < b.gameKey;

			return a.modified != b.modified ? a.modified > b.modified : a.name < b.name;
		});
	}
	else
	{
		std::stable_sort(mEntries.begin(), mEntries.end(), [](const Entry& a, const Entry& b)
		{
			return a.modified != b.modified ? a.modified > b.modified : a.name < b.name;
		});
	}

	mSelected = 0;
	for (int i = 0; i < (int)mEntries.size(); i++)
		if (mEntries[i].path == keepPath)
			mSelected = i;

	// the rows
	mRowList.clear();
	mRowOf.assign(mEntries.size(), 0);
	restoreThumbs();

	const float headerH = mSize.y() * 0.055f;
	float y = 0;
	std::string key;
	int headerIndex = -1;
	int inGroup = 0;

	const auto closeGroup = [&]
	{
		if (headerIndex >= 0)
			mRowList[headerIndex].total = std::to_string(inGroup);
	};

	for (int i = 0; i < (int)mEntries.size();)
	{
		const Entry& entry = mEntries[i];

		std::string wanted;
		std::string title;
		if (mode == Group::GAME)
			wanted = title = entry.game;
		else if (mode == Group::DATE)
		{
			wanted = std::to_string(entry.day);

			tm local = {};
			local.tm_year = entry.day / 10000 - 1900;
			local.tm_mon = (entry.day / 100) % 100 - 1;
			local.tm_mday = entry.day % 100;
			local.tm_hour = 12;
			mktime(&local);

			char buffer[96];
			strftime(buffer, sizeof(buffer), "%A %d %B %Y", &local);
			title = Utils::String::toUpper(buffer);
		}

		if (mode != Group::NONE && (headerIndex < 0 || wanted != key))
		{
			closeGroup();
			key = wanted;
			inGroup = 0;

			Row header = { true, title, "", 0, 0, y, headerH };
			mRowList.push_back(header);
			headerIndex = (int)mRowList.size() - 1;
			y += headerH;
		}

		// the row: up to a row of thumbnails of the same group
		int count = 0;
		while (i + count < (int)mEntries.size() && count < mColumns)
		{
			const Entry& next = mEntries[i + count];
			if (mode == Group::GAME && next.game != key)
				break;
			if (mode == Group::DATE && std::to_string(next.day) != key)
				break;

			mRowOf[i + count] = (int)mRowList.size();
			count++;
		}

		Row row = { false, "", "", i, count, y, mCell + mGap };
		mRowList.push_back(row);
		y += mCell + mGap;
		inGroup += count;
		i += count;
	}

	closeGroup();
	mContentH = y;

	mTarget = std::min(mTarget, maxScroll());
	ensureVisible();
	mScroll = std::min(mScroll, mTarget);
	refreshName();
}

// The rows scroll so that the one with the cursor (and the header of its group, when it is the first one) is in sight
void GalleryView::ensureVisible()
{
	if (mEntries.empty() || mSelected < 0 || mSelected >= (int)mEntries.size())
	{
		mTarget = 0;
		return;
	}

	const int index = mRowOf[mSelected];
	float top = mRowList[index].y;
	if (index > 0 && mRowList[index - 1].header)
		top = mRowList[index - 1].y;

	const float bottom = mRowList[index].y + mCell;
	const float view = mRows * (mCell + mGap) - mGap;

	if (top < mTarget)
		mTarget = top;
	else if (bottom > mTarget + view)
		mTarget = bottom - view;

	mTarget = std::max(0.0f, std::min(mTarget, maxScroll()));
}

// How far the rows can go up: the last one ends at the bottom of the band they glide in
float GalleryView::maxScroll() const
{
	return std::max(0.0f, mContentH - mRows * (mCell + mGap));
}

// The pictures of the thumbnails are kept by file while the captures change place (grouping them another way,
// showing the gallery again), so that they are not loaded again: the ones that are still there get them back
void GalleryView::stashThumbs()
{
	for (auto& thumb : mThumbs)
		if (thumb.first < (int)mEntries.size())
			mStash[thumbnailPath(mEntries[thumb.first])] = std::move(thumb.second);

	mThumbs.clear();
}

void GalleryView::restoreThumbs()
{
	for (int i = 0; i < (int)mEntries.size(); i++)
	{
		auto kept = mStash.find(thumbnailPath(mEntries[i]));
		if (kept != mStash.end())
			mThumbs[i] = std::move(kept->second);
	}

	mStash.clear();
}

ImageComponent* GalleryView::thumbnail(int index)
{
	auto it = mThumbs.find(index);
	if (it != mThumbs.end())
		return it->second.get();

	// the small one, if it is made (else it is asked for, and the cell is empty until then)
	std::string source = thumbnailPath(mEntries[index]);
	{
		std::unique_lock<std::mutex> lock(mLock);

		if (mFailed.count(source) != 0)
			source = mEntries[index].path;
		else if (mDone.count(source) == 0)
		{
			if (mQueued.count(source) != 0 || !Utils::FileSystem::exists(source))
			{
				if (mQueued.insert(source).second)
				{
					Utils::FileSystem::createDirectory(Utils::FileSystem::getParent(source));
					mJobs.push_back(std::make_pair(mEntries[index].path, source));

					if (!mWorker.joinable())
						mWorker = std::thread(&GalleryView::workerLoop, this);

					mWake.notify_one();
				}
				else
				{
					// asked already (maybe when it was on the screen before): it goes first again
					auto found = std::find_if(mJobs.begin(), mJobs.end(), [&source](const std::pair<std::string, std::string>& job) { return job.second == source; });
					if (found != mJobs.end())
						std::rotate(found, found + 1, mJobs.end());
				}

				return nullptr;
			}

			mDone.insert(source);
		}
	}

	// a picture covers its cell, and what is outside it is cropped when drawn
	std::unique_ptr<ImageComponent> image(new ImageComponent(mWindow));
	image->setOrigin(0.5f, 0.5f);
	image->setImage(source, false, MaxSizeInfo(mCell * 1.2f, mCell * 1.2f));
	image->setMinSize(mCell, mCell);
	image->setPosition(mCell / 2, mCell / 2);

	ImageComponent* raw = image.get();
	mThumbs[index] = std::move(image);
	return raw;
}

void GalleryView::refreshName()
{
	if (mEntries.empty())
		return;

	mName->setText(mEntries[mSelected].name);
	mCount->setText(std::to_string(mSelected + 1) + " / " + std::to_string(mEntries.size()));
}

void GalleryView::move(int dx, int dy)
{
	const int count = (int)mEntries.size();
	if (count == 0)
		return;

	int next = mSelected;

	if (dx != 0)
	{
		// along the row, and from one row to the next (and from a group to the next)
		next = std::min(std::max(mSelected + dx, 0), count - 1);
	}
	else if (dy != 0)
	{
		// the row above or below (the headers of the groups are skipped), in the same column when it has it
		const int rowIndex = mRowOf[mSelected];
		const int column = mSelected - mRowList[rowIndex].first;

		int other = rowIndex + dy;
		while (other >= 0 && other < (int)mRowList.size() && mRowList[other].header)
			other += dy;

		if (other < 0)
			return;

		if (other >= (int)mRowList.size())
		{
			// down from the last row: the last one
			if (mSelected == count - 1)
				return;

			next = count - 1;
		}
		else
			next = mRowList[other].first + std::min(column, mRowList[other].count - 1);
	}

	if (next == mSelected)
		return;

	mSelected = next;
	Sound::navigation(Sound::Nav::Scroll);

	ensureVisible();
	refreshName();
}

// Back to Home, which is where the gallery hangs from
void GalleryView::close()
{
	mHeldDx = mHeldDy = 0;
	ViewController::get()->goToTab(TAB_HOME);
}

// The screenshots may have changed since it was last shown: the cursor stays on the same one if it is still there
void GalleryView::onShow()
{
	GuiComponent::onShow();
	mHeldDx = mHeldDy = 0;

	const std::string current = mEntries.empty() ? "" : mEntries[mSelected].path;
	stashThumbs();
	mEntries.clear();
	load();

	regroup(current);
}

// All the captures in the viewer, on the one with the cursor
void GalleryView::openViewer()
{
	std::vector<std::string> images;
	for (const Entry& entry : mEntries)
		images.push_back(entry.path);

	GuiImageViewer::showImages(mWindow, images, mEntries[mSelected].path);
}

// Holding A: what can be done with the capture
void GalleryView::openMenu()
{
	if (mEntries.empty())
		return;

	auto menu = new GuiSideMenu(mWindow, mEntries[mSelected].name);
	menu->addEntry(_("OPEN"), [this] { openViewer(); });
	menu->addEntry(_("DELETE"), [this] { confirmDelete(); });
	menu->open();
}

void GalleryView::confirmDelete()
{
	mWindow->pushGui(new GuiMsgBox(mWindow, _("DELETE THIS SCREENSHOT?") + "\n" + mEntries[mSelected].name,
		_("YES"), [this] { deleteSelected(); }, _("NO"), nullptr));
}

void GalleryView::deleteSelected()
{
	if (mEntries.empty())
		return;

	const Entry entry = mEntries[mSelected];
	if (entry.file != nullptr)
		GuiGameOptions::deleteGame(entry.file);

	// (a file that the list did not take away)
	if (Utils::FileSystem::exists(entry.path, false))
		Utils::FileSystem::removeFile(entry.path);

	stashThumbs(); // (the ones after it change index)
	mEntries.erase(mEntries.begin() + mSelected);

	if (mEntries.empty())
	{
		mStash.clear();
		close();
		return;
	}

	// the same place, or the one that was after it
	const int keep = std::min(mSelected, (int)mEntries.size() - 1);
	regroup(mEntries[keep].path);
}

bool GalleryView::input(InputConfig* config, Input input)
{
	if (mOKButton.isShortPressed(config, input) && !mEntries.empty())
	{
		openViewer();
		return true;
	}

	const int dx = config->isMappedLike("right", input) ? 1 : config->isMappedLike("left", input) ? -1 : 0;
	const int dy = config->isMappedLike("down", input) ? 1 : config->isMappedLike("up", input) ? -1 : 0;

	if (dx != 0 || dy != 0)
	{
		if (input.value != 0)
		{
			move(dx, dy);
			mHeldDx = dx;
			mHeldDy = dy;
			mHeldMs = -REPEAT_DELAY;
		}
		else
			mHeldDx = mHeldDy = 0; // (the release of a hat or an axis matches all of its directions)

		return true;
	}

	if (input.value == 0)
		return GuiComponent::input(config, input);

	if (config->isMappedTo(BUTTON_BACK, input))
	{
		close();
		return true;
	}

	if (config->isMappedTo("select", input))
	{
		openOptions();
		return true;
	}

	if (config->isMappedTo("y", input) && !mEntries.empty())
	{
		openCalendar();
		return true;
	}

	return GuiComponent::input(config, input);
}

// ---------------------------------------------------------------------------------------------
// touch and mouse

// The capture under a point of the screen, or -1 (the band the rows glide in, not the headers of the groups)
int GalleryView::itemAt(int x, int y) const
{
	const float bandTop = mTop - mGap * 0.5f;
	if (y < bandTop || y >= bandTop + mRows * (mCell + mGap))
		return -1;

	for (const Row& row : mRowList)
	{
		const float rowY = mTop + row.y - mScroll;
		if (row.header || y < rowY || y >= rowY + mCell)
			continue;

		const float inRow = x - mLeft;
		const int col = (int)(inRow / (mCell + mGap));
		if (inRow < 0 || col >= row.count || inRow - col * (mCell + mGap) >= mCell)
			return -1;

		return row.first + col;
	}

	return -1;
}

bool GalleryView::onMouseClick(int button, bool pressed, int x, int y)
{
	if (button != 1)
		return false;

	if (pressed)
	{
		mPointer.press(x, y, mScroll);
		mWindow->setMouseCapture(this);
		return true;
	}

	if (!mPointer.pressed)
		return false;

	mWindow->releaseMouseCapture();

	// a tap opens the capture
	if (mPointer.release())
	{
		const int index = itemAt(x, y);
		if (index >= 0)
		{
			mSelected = index;
			refreshName();
			openViewer();
		}
	}

	return true;
}

void GalleryView::onMouseMove(int x, int y)
{
	// a press that travels is a scroll, not a tap: the rows go with the finger
	if (mPointer.drag(x, y, false, mSize.y(), mScroll))
		mTarget = mScroll = std::max(0.0f, std::min(mScroll, maxScroll()));
}

bool GalleryView::onMouseWheel(int delta)
{
	mTarget = std::max(0.0f, std::min(mTarget - delta * (mCell + mGap) * 0.5f, maxScroll()));
	return true;
}

// ---------------------------------------------------------------------------------------------
// Select: how the captures are grouped, and the way to a date

void GalleryView::openOptions()
{
	mHeldDx = mHeldDy = 0;

	auto s = new GuiSettings(mWindow, _("SCREENSHOTS"), "", nullptr, true);

	s->addGroup(_("LOOK"));
	s->addOptionList(_("GROUP BY"), { { _("NONE"), "none" }, { _("GAME"), "game" }, { _("DATE"), "date" } }, "GalleryGroup", true);

	s->onFinalize([this]
	{
		regroup(mEntries.empty() ? "" : mEntries[mSelected].path);
	});

	if (!mEntries.empty())
	{
		s->addGroup(_("NAVIGATION"));
		s->addEntry(_("GO TO DATE"), false, [this, s]
		{
			GalleryView* self = this;
			s->close();
			self->openCalendar();
		});
	}

	GuiMenu::addQuickAccessEntries(s, mWindow, [this] { openOptions(); });

	mWindow->pushGui(s);
}

// The calendar: the days that have captures have a dot; choosing one goes to its first capture
void GalleryView::openCalendar()
{
	if (mEntries.empty())
		return;

	mHeldDx = mHeldDy = 0;

	std::set<int> days;
	for (const Entry& entry : mEntries)
		days.insert(entry.day);

	mWindow->pushGui(new GuiGalleryCalendar(mWindow, days, mEntries[mSelected].day, [this](int day) { goToDay(day); }));
}

void GalleryView::goToDay(int day)
{
	for (int i = 0; i < (int)mEntries.size(); i++)
		if (mEntries[i].day == day)
		{
			mSelected = i;
			ensureVisible();
			refreshName();
			Sound::navigation(Sound::Nav::Select);
			return;
		}
}

void GalleryView::update(int deltaTime)
{
	GuiComponent::update(deltaTime);

	// the repeat ends when something else has the input (its release would not come here)
	if (mWindow->peekGui() != ViewController::get())
		mHeldDx = mHeldDy = 0;

	if (mOKButton.isLongPressed(deltaTime) && mWindow->peekGui() == ViewController::get())
	{
		openMenu();
		return;
	}

	// the same with a finger that stays on a capture
	if (mPointer.longPress(deltaTime))
	{
		const int index = itemAt(mPointer.pressX, mPointer.pressY);
		if (index >= 0)
		{
			mSelected = index;
			refreshName();
			mPointer.cancel();
			mWindow->releaseMouseCapture();
			openMenu();
			return;
		}
	}

	if (mHeldDx != 0 || mHeldDy != 0)
	{
		mHeldMs += deltaTime;
		while (mHeldMs >= REPEAT_RATE)
		{
			mHeldMs -= REPEAT_RATE;
			move(mHeldDx, mHeldDy);
		}
	}

	// the rows glide to where they have to be
	const float step = std::min(1.0f, deltaTime / 90.0f);
	mScroll += (mTarget - mScroll) * step;
	if (fabsf(mTarget - mScroll) < 0.5f)
		mScroll = mTarget;

	// only what is on screen keeps its picture
	const float view = mRows * (mCell + mGap);
	int first = (int)mEntries.size(), last = 0;
	for (const Row& row : mRowList)
		if (!row.header && row.y + row.h >= mScroll - (mCell + mGap) && row.y <= mScroll + view + (mCell + mGap))
		{
			first = std::min(first, row.first);
			last = std::max(last, row.first + row.count);
		}

	for (auto it = mThumbs.begin(); it != mThumbs.end();)
		it = (it->first < first - mColumns || it->first > last + mColumns) ? mThumbs.erase(it) : std::next(it);
}

void GalleryView::render(const Transform4x4f& parentTrans)
{
	const Transform4x4f trans = parentTrans * getTransform();
	Renderer::setMatrix(trans);
	drawViewBackground(mSize.x(), mSize.y());

	auto theme = ThemeData::getMenuTheme();
	const float radius = uiRadius();

	// the cells are cut at the band the rows glide in
	const float bandTop = mTop - mGap * 0.5f;
	const float bandH = mRows * (mCell + mGap);
	Renderer::pushClipRect(Renderer::Rect((int)(trans.translation().x()), (int)(trans.translation().y() + bandTop), (int)mSize.x(), (int)bandH));

	const float gridW = mColumns * mCell + (mColumns - 1) * mGap;

	for (const Row& row : mRowList)
	{
		const float rowY = mTop + row.y - mScroll;
		if (rowY + row.h < bandTop || rowY > bandTop + bandH)
			continue;

		if (row.header)
		{
			// the title of the group at the left and how many captures it has at the right
			mHeader->setText(row.text);
			mHeader->setPosition(mLeft, rowY);
			mHeader->setSize(gridW * 0.8f, row.h - mGap * 0.4f);
			mHeader->render(trans);

			mHeaderCount->setText(row.total);
			mHeaderCount->setPosition(mLeft + gridW * 0.8f, rowY);
			mHeaderCount->setSize(gridW * 0.2f, row.h - mGap * 0.4f);
			mHeaderCount->render(trans);
			continue;
		}

		for (int col = 0; col < row.count; col++)
		{
			const int index = row.first + col;
			const float x = mLeft + col * (mCell + mGap);
			const float y = rowY;

			Transform4x4f cellTrans = trans;
			cellTrans.translate(Vector3f(x, y, 0));
			Renderer::setMatrix(cellTrans);

			drawShadow(0, 0, mCell, mCell, radius, mCell * 0.08f, 0.14f);
			drawPanel(0, 0, mCell, mCell, faintText(0x18), radius);

			ImageComponent* image = thumbnail(index);
			if (image != nullptr)
			{
				Renderer::pushClipRect(Renderer::Rect((int)cellTrans.translation().x(), (int)cellTrans.translation().y(), (int)mCell, (int)mCell));
				image->render(cellTrans);
				Renderer::popClipRect();
			}

			if (index == mSelected)
			{
				Renderer::setMatrix(cellTrans);
				drawOutline(0, 0, mCell, mCell, theme->Text.color, uiLine(), radius);
			}
		}
	}

	Renderer::popClipRect();
	Renderer::setMatrix(trans);

	if (mEntries.empty())
		mEmpty->render(trans);
	else
	{
		mName->setColor(theme->Text.color);
		mName->render(trans);
		mCount->setColor((theme->Text.color & 0xFFFFFF00) | 0xA0);
		mCount->render(trans);
	}

}

std::vector<HelpPrompt> GalleryView::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;
	prompts.push_back(HelpPrompt("up/down/left/right", _("CHOOSE")));
	prompts.push_back(HelpPrompt(BUTTON_OK, _("OPEN")));
	prompts.push_back(HelpPrompt("y", _("DATE")));
	prompts.push_back(HelpPrompt("select", _("OPTIONS")));
	prompts.push_back(HelpPrompt(BUTTON_BACK, _("BACK")));
	return prompts;
}
