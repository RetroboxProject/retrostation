#include "views/GalleryView.h"

#include "guis/GuiGameOptions.h"
#include "guis/GuiImageViewer.h"
#include "guis/GuiMsgBox.h"
#include "guis/GuiSideMenu.h"
#include "guis/GuiMenu.h"
#include "views/MainTabs.h"
#include "views/UIModeController.h"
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

#include <algorithm>
#include <cmath>

// The directions that are held repeat, as in the game lists
static const int REPEAT_DELAY = 380;
static const int REPEAT_RATE = 85;

void GalleryView::open(Window* window)
{
	GalleryView* view = new GalleryView(window);
	if (view->mEntries.empty())
	{
		delete view;
		window->displayNotificationMessage(_("THERE ARE NO SCREENSHOTS"));
		return;
	}

	window->pushGui(view);
}

GalleryView::GalleryView(Window* window)
	: GuiComponent(window), mSelected(0), mColumns(1), mRows(1), mCell(100), mGap(10), mLeft(0), mTop(0), mScroll(0), mTarget(0),
	mHeldDx(0), mHeldDy(0), mHeldMs(0), mOKButton("OK"), mDeleting(false)
{
	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());

	setTag("screen");
	ViewController::get()->registerScreen(SCREEN_GALLERY, [this] { startClose(); }); // (Window keeps it on screen under the menus that open over it)
	mName = std::unique_ptr<TextComponent>(new TextComponent(window));
	mCount = std::unique_ptr<TextComponent>(new TextComponent(window));
	mEmpty = std::unique_ptr<TextComponent>(new TextComponent(window));
	mEmpty->setText(_("THERE ARE NO SCREENSHOTS"));
	mWallpaper = std::unique_ptr<WallpaperView>(new WallpaperView(window));

	load();
	relayout();
	refreshName();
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

	// a picture covers its cell, and what is outside it is cropped when drawn
	std::unique_ptr<ImageComponent> image(new ImageComponent(mWindow));
	image->setOrigin(0.5f, 0.5f);
	image->setImage(mEntries[index].path, false, MaxSizeInfo(mCell * 1.2f, mCell * 1.2f));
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

	const int row = mSelected / mColumns;
	if (row < mTarget)
		mTarget = (float)row;
	else if (row > mTarget + mRows - 1)
		mTarget = (float)(row - mRows + 1);

	refreshName();
}

GalleryView::~GalleryView()
{
	ViewController::get()->unregisterScreen(SCREEN_GALLERY);
}

void GalleryView::startClose()
{
	mHeldDx = mHeldDy = 0;
	mSlide.close();
}

// Holding A: what can be done with the capture
void GalleryView::openMenu()
{
	if (mEntries.empty())
		return;

	auto menu = new GuiSideMenu(mWindow, mEntries[mSelected].name);
	menu->setTag("popup"); // (what is under it stays on screen)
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
		startClose();
		return;
	}

	mSelected = std::min(mSelected, (int)mEntries.size() - 1);
	mTarget = std::min(mTarget, (float)std::max(0, mSelected / mColumns));
	mScroll = std::min(mScroll, mTarget);
	refreshName();
}

bool GalleryView::input(InputConfig* config, Input input)
{
	if (mSlide.closing())
		return true;

	// the menu of Start opens here too, without what is of the library
	if (config->isMappedTo("start", input) && input.value != 0 && !UIModeController::getInstance()->isUIModeKid())
	{
		mWindow->pushGui(new GuiMenu(mWindow));
		return true;
	}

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
		startClose();
		return true;
	}

	return GuiComponent::input(config, input);
}

void GalleryView::update(int deltaTime)
{
	GuiComponent::update(deltaTime);
	ViewController::get()->updateStatusBar(deltaTime);

	// the repeat ends when something else has the input (its release would not come here)
	if (mWindow->peekGui() != this)
		mHeldDx = mHeldDy = 0;

	mSlide.update(deltaTime);
	if (mSlide.finished() && !mDeleting)
	{
		mDeleting = true;
		mWindow->postToUiThread([this] { delete this; });
		return;
	}

	if (mOKButton.isLongPressed(deltaTime) && !mSlide.closing())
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
	const Transform4x4f fixed = parentTrans * getTransform();
	Transform4x4f trans = fixed;
	trans.translate(Vector3f(0.0f, mSlide.offset(mSize.y()), 0.0f));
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
			Renderer::pushClipRect(Renderer::Rect((int)cellTrans.translation().x(), (int)cellTrans.translation().y(), (int)mCell, (int)mCell));
			image->render(cellTrans);
			Renderer::popClipRect();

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

	ViewController::get()->renderStatusBar(fixed);
}

std::vector<HelpPrompt> GalleryView::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;
	prompts.push_back(HelpPrompt("up/down/left/right", _("CHOOSE")));
	prompts.push_back(HelpPrompt(BUTTON_OK, _("OPEN")));
	prompts.push_back(HelpPrompt(BUTTON_BACK, _("BACK")));
	return prompts;
}
