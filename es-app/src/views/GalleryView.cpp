#include "Sound.h"
#include "views/GalleryView.h"

#include "guis/GuiGameOptions.h"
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
	mEmpty = std::unique_ptr<TextComponent>(new TextComponent(window));
	mEmpty->setText(_("THERE ARE NO SCREENSHOTS"));
	mWallpaper = std::unique_ptr<WallpaperView>(new WallpaperView(window));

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

	mEmpty->setFont(theme->Text.font);
	mEmpty->setHorizontalAlignment(ALIGN_CENTER);
	mEmpty->setPosition(0, H * 0.45f);
	mEmpty->setSize(W, H * 0.1f);

	mThumbs.clear();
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
	int next = mSelected + dx + dy * mColumns;

	if (dx != 0)
	{
		// along the row, and from one row to the next
		next = std::min(std::max(next, 0), count - 1);
	}
	else if (next < 0 || next >= count)
	{
		// down from the last row: the last one; up from the first: stay
		if (next < 0 || mSelected / mColumns == (count - 1) / mColumns)
			return;

		next = count - 1;
	}

	if (next == mSelected)
		return;

	mSelected = next;
	Sound::navigation(Sound::Nav::Scroll);

	const int row = mSelected / mColumns;
	if (row < mTarget)
		mTarget = (float)row;
	else if (row > mTarget + mRows - 1)
		mTarget = (float)(row - mRows + 1);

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
	mEntries.clear();
	mThumbs.clear();
	load();

	mSelected = 0;
	for (int i = 0; i < (int)mEntries.size(); i++)
		if (mEntries[i].path == current)
			mSelected = i;

	mTarget = std::min(mTarget, (float)std::max(0, mSelected / std::max(1, mColumns)));
	mScroll = std::min(mScroll, mTarget);
	refreshName();
}

// Holding A: what can be done with the capture
void GalleryView::openMenu()
{
	if (mEntries.empty())
		return;

	auto menu = new GuiSideMenu(mWindow, mEntries[mSelected].name);
	menu->addEntry(_("OPEN"), [this]
	{
		std::vector<std::string> images;
		for (const Entry& entry : mEntries)
			images.push_back(entry.path);

		GuiImageViewer::showImages(mWindow, images, mEntries[mSelected].path);
	});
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

	mEntries.erase(mEntries.begin() + mSelected);
	mThumbs.clear();

	if (mEntries.empty())
	{
		close();
		return;
	}

	mSelected = std::min(mSelected, (int)mEntries.size() - 1);
	mTarget = std::min(mTarget, (float)std::max(0, mSelected / mColumns));
	mScroll = std::min(mScroll, mTarget);
	refreshName();
}

bool GalleryView::input(InputConfig* config, Input input)
{
	if (mOKButton.isShortPressed(config, input) && !mEntries.empty())
	{
		std::vector<std::string> images;
		for (const Entry& entry : mEntries)
			images.push_back(entry.path);

		GuiImageViewer::showImages(mWindow, images, mEntries[mSelected].path);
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

	return GuiComponent::input(config, input);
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
	if (fabsf(mTarget - mScroll) < 0.002f)
		mScroll = mTarget;

	// only what is on screen keeps its picture
	const int first = std::max(0, (int)floorf(mScroll) * mColumns);
	const int last = (int)(ceilf(mScroll) + mRows + 1) * mColumns;
	for (auto it = mThumbs.begin(); it != mThumbs.end();)
		it = (it->first < first - mColumns || it->first > last + mColumns) ? mThumbs.erase(it) : std::next(it);
}

void GalleryView::render(const Transform4x4f& parentTrans)
{
	const Transform4x4f trans = parentTrans * getTransform();
	Renderer::setMatrix(trans);
	Renderer::drawRect(0.0f, 0.0f, mSize.x(), mSize.y(), 0x101010FF);

	mWallpaper->render(trans);
	Renderer::setMatrix(trans);
	drawEdgeFades(mSize.x(), mSize.y());

	auto theme = ThemeData::getMenuTheme();
	const float radius = uiRadius();
	const float shown = mRows + 1.0f;
	const int firstRow = std::max(0, (int)floorf(mScroll));
	const int lastRow = (int)ceilf(mScroll + shown);

	// the cells are cut at the band the rows glide in
	const float bandTop = mTop - mGap * 0.5f;
	const float bandH = mRows * (mCell + mGap);
	Renderer::pushClipRect(Renderer::Rect((int)(trans.translation().x()), (int)(trans.translation().y() + bandTop), (int)mSize.x(), (int)bandH));

	for (int row = firstRow; row <= lastRow; row++)
	{
		for (int col = 0; col < mColumns; col++)
		{
			const int index = row * mColumns + col;
			if (index >= (int)mEntries.size())
				break;

			const float x = mLeft + col * (mCell + mGap);
			const float y = mTop + (row - mScroll) * (mCell + mGap);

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
	prompts.push_back(HelpPrompt(BUTTON_BACK, _("BACK")));
	return prompts;
}
