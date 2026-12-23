#include "Sound.h"
#include "views/GameView.h"
#include "views/ImagoPalette.h"
#include "scrapers/TileArtScrape.h"

#include "guis/GuiImageViewer.h"
#include "guis/GuiMetaDataEd.h"
#include "guis/GuiSettings.h"
#include "CollectionSystemManager.h"
#include "ImageIO.h"
#include "Settings.h"
#include "resources/ResourceManager.h"
#include "resources/TextureResource.h"
#include <cstdlib>
#include "views/MainTabs.h"
#include "guis/GuiAchievementsPage.h"
#include "views/SystemView.h"
#include "views/ViewController.h"
#include "views/gamelist/ISimpleGameListView.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"
#include "FileData.h"
#include "GameSession.h"
#include "InputConfig.h"
#include "LocaleES.h"
#include "SystemData.h"
#include "ThemeData.h"
#include "UiMetrics.h"
#include "Window.h"
#include "renderers/Renderer.h"
#include "resources/Font.h"

#include <algorithm>
#include <cmath>

namespace
{
	// glyphs of the icon font of the app
	const char* GLYPH_PLAY = "\xef\x81\x8b";
	const char* GLYPH_FILM = "\xef\x80\x88";



	// automatic scroll of the description (pixels per second at 720 lines), and its pauses
	const float DESC_SPEED = 22.0f;
	const int DESC_PAUSE = 2500;
	const int DESC_IDLE = 5000;



	// The year of a release date ("19911023T000000"): the month and the day are not always there
	std::string releaseYear(const std::string& date)
	{
		if (date.size() < 4)
			return "";

		for (int i = 0; i < 4; i++)
			if (date[i] < '0' || date[i] > '9')
				return "";

		std::string year = date.substr(0, 4);
		return year == "0000" ? "" : year;
	}

	unsigned int withAlpha(unsigned int rgba, unsigned int alpha)
	{
		return (rgba & 0xFFFFFF00) | (alpha & 0xFF);
	}

	// The fill of a button: the color of the text, faint; stronger when the button is selected
	unsigned int buttonFill(bool selected, bool enabled = true)
	{
		const unsigned int text = ThemeData::getMenuTheme()->Text.color;
		return withAlpha(text, !enabled ? 0x14 : (selected ? 0x78 : 0x30));
	}
}

GameView::GameView(Window* window)
	: GuiComponent(window), mGame(nullptr), mFocus(Focus::Actions), mAction(0), mIcon(1), mColorLight(0), mColorDark(0), mThumb(0), mScroll(0), mClockElapsed(0),
	mDescScroll(0), mDescPhase(0), mDescTimer(DESC_PAUSE), mDescIdle(0), mMouseX(0), mMouseY(0), mDragTarget(0), mPressY(0), mPressDescScroll(0),
	mInfo(false), mPressed(false), mDragging(false), mPressX(0), mPressScroll(0)
{
	// before setSize(): the layout it triggers needs them
	mLogo = std::unique_ptr<ImageComponent>(new ImageComponent(window));
	mTitle = std::unique_ptr<TextComponent>(new TextComponent(window));
	mDescription = std::unique_ptr<TextComponent>(new TextComponent(window));
	mResumeText = std::unique_ptr<TextComponent>(new TextComponent(window));
	mEmpty = std::unique_ptr<TextComponent>(new TextComponent(window));

	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());
	reload();
}

void GameView::setInfoGame(FileData* game)
{
	if (game == nullptr && !mInfo)
		return;

	mInfo = game != nullptr;
	mGame = game;
	mGameName = game != nullptr ? game->getName() : "";
	mFocus = Focus::Actions;
	mDescScroll = 0;
	mDescPhase = 0;
	mDescTimer = DESC_PAUSE;
	mDescIdle = 0;
	reload();
}

// the game of this view is the one that is running (the info of a game is not always)
bool GameView::isOpenGame() const
{
	return mGame != nullptr && GameSession::isRunningGame(mGame);
}

// ---------------------------------------------------------------------------------------------
// geometry

Renderer::Rect GameView::galleryRect() const
{
	int h = (int)(mSize.y() * 0.2f);
	int margin = (int)UiMetrics::pageMargin();
	return Renderer::Rect(margin, (int)(UiMetrics::pageBottom() - mSize.y() * 0.01f) - h, (int)mSize.x() - 2 * margin, h);
}

Renderer::Rect GameView::resumeRect() const
{
	int h = (int)(mSize.y() * 0.08f);
	int w = (int)std::min(mSize.y() * 0.36f, mSize.x() * 0.3f);
	int margin = (int)UiMetrics::pageMargin();
	int bottom = galleryRect().y - (int)(mSize.y() * 0.03f);
	if (mThumbs.empty())
		bottom = (int)(UiMetrics::pageBottom() - mSize.y() * 0.01f);

	return Renderer::Rect(margin + (int)(mSize.x() * 0.015f), bottom - h - (int)(mSize.y() * 0.015f), w, h);
}

// a little lower than the status indicators, which are at the top of the screen
float GameView::panelTop() const
{
	return UiMetrics::titleTop() + mSize.y() * 0.025f;
}

// the shortcuts (manual, favorite): at the top right of the panel of the logo
Renderer::Rect GameView::iconRect(int index) const
{
	int side = (int)(mSize.y() * 0.065f);
	int gap = (int)(side * 0.25f);
	int right = (int)(UiMetrics::pageMargin() + mSize.x() * 0.55f - mSize.x() * 0.015f);
	const int last = iconCount() - 1;
	return Renderer::Rect(right - (last - index) * (side + gap) - side, (int)(panelTop() + mSize.x() * 0.015f), side, side);
}

// what the description has: the box under the logo, up to the buttons
Renderer::Rect GameView::descriptionRect() const
{
	float W = mSize.x(), H = mSize.y();
	float pad = W * 0.015f;
	float top = panelTop();
	float logoH = (resumeRect().y - H * 0.02f - top) * 0.34f;
	float y = top + pad + logoH + H * 0.02f;
	float bottom = resumeRect().y - H * 0.02f - pad;
	return Renderer::Rect((int)(UiMetrics::pageMargin() + pad), (int)y, (int)(W * 0.55f - 2 * pad), (int)std::max(10.0f, bottom - y));
}

int GameView::iconCount() const
{
	return mGame != nullptr && GuiAchievementsPage::isAvailable(mGame) ? 3 : 2;
}

bool GameView::iconEnabled(int index) const
{
	if (mGame == nullptr || index >= iconCount())
		return false;

	if (index == 0)
		return !mManual.empty();

	if (index == 2)
		return true;

	// only games go to the favorites, not the apps
	SystemData* system = mGame->getSourceFileData()->getSystem();
	return system != nullptr && system->isGameSystem();
}

void GameView::openAchievements()
{
	if (iconEnabled(2))
		GuiAchievementsPage::show(mWindow, mGame);
}

void GameView::openManual()
{
	if (!mManual.empty())
		GuiImageViewer::showPdf(mWindow, mManual);
}

float GameView::thumbWidth() const
{
	return galleryRect().h * 0.92f * 1.35f;
}

int GameView::thumbAt(int x, int y) const
{
	Renderer::Rect gallery = galleryRect();
	if (x < gallery.x || x >= gallery.x + gallery.w || y < gallery.y || y >= gallery.y + gallery.h)
		return -1;

	float step = thumbWidth() + mSize.x() * 0.012f;
	int index = (int)((x - gallery.x + mScroll) / step);
	return (index >= 0 && index < (int)mThumbs.size()) ? index : -1;
}

void GameView::clampScroll()
{
	float step = thumbWidth() + mSize.x() * 0.012f;
	float content = mThumbs.size() * step;
	mScroll = std::min(std::max(mScroll, 0.0f), std::max(0.0f, content - galleryRect().w));
}

void GameView::ensureThumbVisible()
{
	if (mThumb < 0 || mThumb >= (int)mThumbs.size())
		return;

	float step = thumbWidth() + mSize.x() * 0.012f;
	float left = mThumb * step;
	float right = left + thumbWidth();

	if (left < mScroll)
		mScroll = left;
	else if (right > mScroll + galleryRect().w)
		mScroll = right - galleryRect().w;

	clampScroll();
}

// ---------------------------------------------------------------------------------------------
// loading

// What the view shows is the game that is open; it is read again when that changes
void GameView::reload()
{
	if (!mInfo)
	{
		if (GameSession::runningGame() != mGame || GameSession::runningGameName() != mGameName)
		{
			mDescScroll = 0;
			mDescPhase = 0;
			mDescTimer = DESC_PAUSE;
		}

		mGame = GameSession::runningGame();
		mGameName = GameSession::runningGameName();
	}

	mThumbs.clear();
	mManual.clear();
	mFacts.clear();
	buildBackground();

	if (mGame != nullptr)
	{
		FileData* source = mGame->getSourceFileData();

		std::string video = mGame->getVideoPath();
		if (!video.empty() && Utils::FileSystem::exists(video))
		{
			Thumb thumb;
			thumb.kind = Kind::Video;
			thumb.path = video;
			mThumbs.push_back(std::move(thumb));
		}

		// (the manual is a button, the video is the first of the gallery)
		std::string manual = mGame->getMetadata(MetaDataId::Manual);
		if (!manual.empty() && Utils::FileSystem::exists(manual))
			mManual = manual;

		std::vector<std::string> pictures = source->getFileMedias();

		// and what the scrapers keep in the media folder of the frontend: a screenshot, and the cartridge or the disc
		for (const char* kind : { "screenshot", "media" })
		{
			const std::string path = TileArtScrape::picturePath(source, kind);
			if (!path.empty() && std::find(pictures.begin(), pictures.end(), path) == pictures.end())
				pictures.push_back(path);
		}

		for (const std::string& path : pictures)
		{
			Thumb thumb;
			thumb.kind = Kind::Image;
			thumb.path = path;
			mThumbs.push_back(std::move(thumb));
		}
	}

	mThumb = std::min(mThumb, std::max(0, (int)mThumbs.size() - 1));
	if (mThumbs.empty() && mFocus == Focus::Gallery)
		mFocus = Focus::Actions;
	if (mFocus == Focus::Icons && !iconEnabled(mIcon))
		mFocus = Focus::Actions;

	relayout();
}

// Builds the texts and images for the current size
void GameView::relayout()
{
	auto theme = ThemeData::getMenuTheme();
	float W = mSize.x(), H = mSize.y();
	float margin = UiMetrics::pageMargin();
	float pad = W * 0.015f;
	float top = panelTop();
	float leftW = W * 0.55f;
	float rightX = margin + leftW + W * 0.03f;
	float rightW = W - margin - rightX;
	// what the shortcuts take at the right of the logo
	float iconsW = (margin + leftW - pad) - iconRect(0).x + pad;

	Renderer::Rect resume = resumeRect();
	float panelBottom = resume.y - H * 0.02f;

	// the logo, and the title in its place when there is none
	std::string logo;
	if (mGame != nullptr)
	{
		logo = mGame->getMetadata(MetaDataId::Wheel);
		if (logo.empty() || !Utils::FileSystem::exists(logo))
			logo = mGame->getMarqueePath();
	}

	float logoH = (panelBottom - top) * 0.34f;
	mLogo->setImage(logo);
	mLogo->setOrigin(0.0f, 0.0f);
	mLogo->setPosition(margin + pad, top + pad);
	mLogo->setMaxSize(leftW - 2 * pad - iconsW, logoH);

	mTitle->setFont(UiMetrics::uiFont(UiMetrics::TITLE));
	mTitle->setText(mGameName);
	mTitle->setHorizontalAlignment(ALIGN_LEFT);
	mTitle->setVerticalAlignment(ALIGN_CENTER);
	mTitle->setPosition(margin + pad, top + pad);
	mTitle->setSize(leftW - 2 * pad - iconsW, logoH);

	// the description follows what the logo takes: its text is as long as it needs, and the view
	// scrolls it inside its box
	Renderer::Rect desc = descriptionRect();
	float bar = W * 0.006f;
	// for a screen seen from the couch: the description is a little larger than the text of the menus, and the data
	// (labels and values) are as large as it is
	auto readingFont = Font::get((int)std::max(UiMetrics::uiFont(UiMetrics::TEXT)->getSize() * 1.2f, UiMetrics::medium()));
	mDescription->setFont(readingFont);
	mDescription->setText(mGame != nullptr ? mGame->getMetadata(MetaDataId::Desc) : "");
	mDescription->setHorizontalAlignment(ALIGN_LEFT);
	mDescription->setVerticalAlignment(ALIGN_TOP);
	mDescription->setPosition((float)desc.x, (float)desc.y);
	mDescription->setSize(desc.w - bar * 3.0f, 0);
	mDescription->setAutoScroll(TextComponent::AutoScrollType::NONE);
	mDescScroll = std::min(mDescScroll, descriptionMax());

	// the data, at the side; the release is only a year
	std::vector<std::pair<std::string, std::string>> facts;
	if (mGame != nullptr)
	{
		SystemData* system = mGame->getSourceFileData()->getSystem();
		if (system != nullptr)
			facts.push_back(std::make_pair(_("System"), system->getFullName()));

		facts.push_back(std::make_pair(_("Released"), releaseYear(mGame->getMetadata(MetaDataId::ReleaseDate))));
		facts.push_back(std::make_pair(_("Developer"), mGame->getMetadata(MetaDataId::Developer)));
		facts.push_back(std::make_pair(_("Publisher"), mGame->getMetadata(MetaDataId::Publisher)));
		facts.push_back(std::make_pair(_("Genre"), mGame->getMetadata(MetaDataId::Genre)));
		facts.push_back(std::make_pair(_("Players"), mGame->getMetadata(MetaDataId::Players)));
	}

	mFacts.clear();
	float y = top + pad;

	// as large as the description, unless they do not fit over the gallery: then as large as they can be
	int shown = 0;
	for (auto& fact : facts)
		if (!fact.second.empty())
			shown++;

	const float available = (float)(resumeRect().y + resumeRect().h) + pad - y;
	auto factFont = readingFont;
	// (the data shrink to fit, but not below the small text of the overlay)
	const float minScale = std::min(1.0f, std::max(0.6f, UiMetrics::small() / (float)readingFont->getSize()));
	for (float scale = 1.0f; scale >= minScale - 0.001f; scale -= 0.05f)
	{
		factFont = Font::get((int)(readingFont->getSize() * scale), FONT_PATH_CONDENSED);
		if (shown * (factFont->getHeight() * 2.1f + H * 0.012f) <= available)
			break;
	}

	float labelH = factFont->getHeight();
	float valueH = factFont->getHeight() * 1.1f;
	for (auto& fact : facts)
	{
		if (fact.second.empty())
			continue;

		Fact entry;
		entry.label = std::unique_ptr<TextComponent>(new TextComponent(mWindow));
		entry.label->setFont(factFont);
		entry.label->setText(Utils::String::toUpper(fact.first));
		entry.label->setPosition(rightX + pad, y);
		entry.label->setSize(rightW - 2 * pad, labelH);

		entry.value = std::unique_ptr<TextComponent>(new TextComponent(mWindow));
		entry.value->setFont(factFont);
		entry.value->setText(fact.second);
		entry.value->setPosition(rightX + pad, y + labelH);
		entry.value->setSize(rightW - 2 * pad, valueH);

		y += labelH + valueH + H * 0.012f;
		mFacts.push_back(std::move(entry));
	}

	// the buttons
	mResumeText->setFont(UiMetrics::uiFont(UiMetrics::TEXT));
	mResumeText->setText(std::string(GLYPH_PLAY) + "   " + (!mInfo || isOpenGame() ? _("RESUME") : _("PLAY")));
	mResumeText->setHorizontalAlignment(ALIGN_CENTER);
	mResumeText->setVerticalAlignment(ALIGN_CENTER);
	mResumeText->setPosition((float)resume.x, (float)resume.y);
	mResumeText->setSize((float)resume.w, (float)resume.h);

	// the gallery: the images are fitted into boxes of the same size
	Renderer::Rect gallery = galleryRect();
	float boxW = thumbWidth(), boxH = gallery.h * 0.92f;
	for (Thumb& thumb : mThumbs)
	{
		thumb.image.reset();

		std::string image = thumb.path;
		if (thumb.kind != Kind::Image)
			image = mGame != nullptr ? mGame->getImagePath() : "";

		if (!image.empty())
		{
			thumb.image = std::unique_ptr<ImageComponent>(new ImageComponent(mWindow));
			thumb.image->setImage(image);
			thumb.image->setOrigin(0.5f, 0.5f);
			thumb.image->setMaxSize(boxW * 0.92f, boxH * 0.92f);
		}
	}

	mEmpty->setFont(UiMetrics::atLeast(UiMetrics::uiFont(UiMetrics::TEXT_SMALL), UiMetrics::small()));

	clampScroll();
	ensureThumbVisible();
}

// The background is always the same kind: the main image blurred (a tiny copy of it, stretched with
// smoothing) or, when the game has no image, a gradient of a color of the folders of the imago theme.
void GameView::buildBackground()
{
	mBlur.reset();

	int count = 0;
	const ImagoColor* colors = imagoColors(count);
	int pick = rand() % count;
	mColorLight = colors[pick].light;
	mColorDark = colors[pick].dark;

	if (mGame == nullptr)
		return;

	std::string path = mGame->getImagePath();
	if (path.empty() || !Utils::FileSystem::exists(path))
		return;

	ResourceData data = ResourceManager::getInstance()->getFileData(path);
	if (data.ptr == nullptr || data.length == 0)
		return;

	size_t width = 0, height = 0;
	MaxSizeInfo maxSize(256, 256);
	unsigned char* pixels = ImageIO::loadFromMemoryRGBA32(data.ptr.get(), data.length, width, height, &maxSize);
	if (pixels == nullptr || width == 0 || height == 0)
	{
		delete[] pixels;
		return;
	}

	// down to about 24 pixels wide, by averaging the boxes
	size_t block = std::max<size_t>(1, width / 24);
	size_t w = std::max<size_t>(1, width / block), h = std::max<size_t>(1, height / block);
	std::vector<unsigned char> small(w * h * 4);

	for (size_t y = 0; y < h; y++)
		for (size_t x = 0; x < w; x++)
		{
			unsigned long sum[4] = { 0, 0, 0, 0 };
			unsigned long count = 0;
			for (size_t dy = 0; dy < block && y * block + dy < height; dy++)
				for (size_t dx = 0; dx < block && x * block + dx < width; dx++)
				{
					const unsigned char* p = pixels + ((y * block + dy) * width + x * block + dx) * 4;
					for (int c = 0; c < 4; c++)
						sum[c] += p[c];
					count++;
				}

			for (int c = 0; c < 4; c++)
				small[(y * w + x) * 4 + c] = (unsigned char)(sum[c] / std::max(1ul, count));
		}

	delete[] pixels;

	auto texture = TextureResource::get("", false, true);
	texture->initFromPixels(small.data(), w, h);

	mBlur = std::unique_ptr<ImageComponent>(new ImageComponent(mWindow));
	mBlur->setImage(texture);

	// covers the screen
	// (a good deal bigger than that: only the middle of the picture, and softer)
	float cover = std::max(mSize.x() / (float)w, mSize.y() / (float)h) * 1.6f;
	mBlur->setOrigin(0.5f, 0.5f);
	mBlur->setResize((float)w * cover, (float)h * cover);
	mBlur->setPosition(mSize.x() / 2, mSize.y() / 2);
}

void GameView::onShow()
{
	GuiComponent::onShow();
	mFocus = Focus::Actions;
	mAction = 0;
	mDescScroll = 0;
	mDescPhase = 0;
	mDescTimer = DESC_PAUSE;
	mDescIdle = 0;
	reload();
}

void GameView::onSizeChanged()
{
	GuiComponent::onSizeChanged();
	relayout();
}

// ---------------------------------------------------------------------------------------------
// actions

// The open game comes back; any other is launched (from here: the view is what is left on the screen)
void GameView::resume()
{
	if (mInfo && !isOpenGame())
		ViewController::get()->launch(mGame);
	else
		GameSession::resume();
}

void GameView::askClose()
{
	// the info of a game that is not open has nothing to close
	if (!mInfo || isOpenGame())
		GameSession::confirmClose(mWindow);
}

// The same dialog as the one of the game list; the game that runs cannot be deleted from it
void GameView::editMetadata()
{
	if (mGame == nullptr)
		return;

	FileData* file = mGame;
	ScraperSearchParams params;
	params.game = file;
	params.system = file->getSystem();

	mWindow->pushGui(new GuiMetaDataEd(mWindow, &file->getMetadata(), file->getMetadata().getMDD(), params,
		Utils::FileSystem::getFileName(file->getPath()), [this, file]
		{
			ViewController::get()->onFileChanged(file, FILE_METADATA_CHANGED);
			reload();
		}, nullptr, file));
}

// The options of the view (Select): what the metadata editor is, as it is in the game lists
void GameView::openMenu()
{
	auto s = new GuiSettings(mWindow, mInfo ? _("INFO") : _("NOW PLAYING"), "", nullptr, true);
	s->setCloseButton("select");

	if (mGame != nullptr)
		s->addEntry(_("EDIT METADATA"), false, [this, s]
		{
			GameView* self = this;
			s->close();
			self->editMetadata();
		});

	if (!mInfo || isOpenGame())
		s->addEntry(GameSession::runningIsApp() ? _("CLOSE APP") : _("CLOSE GAME"), false, [this, s]
		{
			GameView* self = this;
			s->close();
			self->askClose();
		});

	mWindow->pushGui(s);
}

void GameView::toggleFavorite()
{
	if (!iconEnabled(1))
		return;

	CollectionSystemManager::get()->toggleGameInCollection(mGame->getSourceFileData(), "Favorites");
}

// How much of the text is below the box
float GameView::descriptionMax() const
{
	return std::max(0.0f, mDescription->getSize().y() - descriptionRect().h);
}

// byHand: the person did it, so the automatic scroll waits for a while
void GameView::scrollDescription(float delta, bool byHand)
{
	mDescScroll = std::min(std::max(mDescScroll + delta, 0.0f), descriptionMax());

	if (byHand)
		mDescIdle = DESC_IDLE;
}

void GameView::openThumb(int index)
{
	if (index < 0 || index >= (int)mThumbs.size())
		return;

	const Thumb& thumb = mThumbs[index];

	switch (thumb.kind)
	{
	case Kind::Video:
		GuiVideoViewer::playVideo(mWindow, thumb.path);
		break;

	default:
	{
		std::vector<std::string> images;
		for (const Thumb& other : mThumbs)
			if (other.kind == Kind::Image)
				images.push_back(other.path);

		GuiImageViewer::showImages(mWindow, images, thumb.path);
		break;
	}
	}
}

bool GameView::input(InputConfig* config, Input input)
{
	if (input.value == 0)
		return false;

	if (config->isMappedTo("select", input))
	{
		openMenu();
		return true;
	}

	if (mInfo && config->isMappedTo(BUTTON_BACK, input))
	{
		ViewController::get()->closeGameInfo();
		return true;
	}

	if (config->isMappedTo("x", input))
	{
		askClose();
		return true;
	}

	// the shoulders turn the pages of the description
	if (config->isMappedTo("pageup", input) || config->isMappedTo("pagedown", input))
	{
		float page = descriptionRect().h * 0.8f;
		scrollDescription(config->isMappedTo("pageup", input) ? -page : page, true);
		Sound::navigation(Sound::Nav::Scroll);
		return true;
	}

	if (config->isMappedLike("left", input) || config->isMappedLike("right", input))
	{
		int d = config->isMappedLike("left", input) ? -1 : 1;

		if (mFocus == Focus::Actions)
			(void)d; // (the only action is to resume)
		else if (mFocus == Focus::Icons)
		{
			// the ones that are not there are skipped
			for (int i = mIcon + d; i >= 0 && i < iconCount(); i += d)
				if (iconEnabled(i))
				{
					mIcon = i;
					break;
				}
		}
		else if (!mThumbs.empty())
		{
			mThumb = std::min(std::max(mThumb + d, 0), (int)mThumbs.size() - 1);
			ensureThumbVisible();
		}
		Sound::navigation(Sound::Nav::Scroll);
		return true;
	}

	if (config->isMappedLike("down", input))
	{
		if (mFocus == Focus::Icons)
			mFocus = Focus::Actions;
		else if (mFocus == Focus::Actions && !mThumbs.empty())
			mFocus = Focus::Gallery;
		Sound::navigation(Sound::Nav::Scroll);
		return true;
	}

	if (config->isMappedLike("up", input))
	{
		if (mFocus == Focus::Gallery)
			mFocus = Focus::Actions;
		else if (mFocus == Focus::Actions)
		{
			for (int i = iconCount() - 1; i >= 0; i--)
				if (iconEnabled(i))
				{
					mIcon = iconEnabled(mIcon) ? mIcon : i;
					mFocus = Focus::Icons;
					break;
				}
		}
		Sound::navigation(Sound::Nav::Scroll);
		return true;
	}

	if (config->isMappedTo(BUTTON_OK, input))
	{
		if (mFocus == Focus::Gallery)
			openThumb(mThumb);
		else if (mFocus == Focus::Icons)
		{
			if (mIcon == 1)
				toggleFavorite();
			else if (mIcon == 2)
				openAchievements();
			else
				openManual();
		}
		else
		{
			Sound::navigation(Sound::Nav::Launch);
			resume();
		}
		return true;
	}

	return false;
}

std::vector<HelpPrompt> GameView::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;
	prompts.push_back(HelpPrompt("up/down/left/right", _("CHOOSE")));

	if (mFocus == Focus::Gallery)
		prompts.push_back(HelpPrompt(BUTTON_OK, _("OPEN")));
	else if (mFocus == Focus::Icons)
		prompts.push_back(HelpPrompt(BUTTON_OK, mIcon == 1 ? _("FAVORITE") : mIcon == 2 ? _("ACHIEVEMENTS") : _("MANUAL")));
	else
		prompts.push_back(HelpPrompt(BUTTON_OK, mInfo && !isOpenGame() ? _("PLAY") : (GameSession::runningIsApp() ? _("RETURN TO THE APP") : _("RESUME"))));

	if (mDescription->getSize().y() > descriptionRect().h)
		prompts.push_back(HelpPrompt("lr", _("SCROLL TEXT")));

	if (!mInfo || isOpenGame())
		prompts.push_back(HelpPrompt("x", GameSession::runningIsApp() ? _("CLOSE APP") : _("CLOSE GAME")));

	if (mInfo)
		prompts.push_back(HelpPrompt(BUTTON_BACK, _("BACK")));

	prompts.push_back(HelpPrompt("select", _("OPTIONS"), [this] { openMenu(); }));
	return prompts;
}

void GameView::update(int deltaTime)
{
	GuiComponent::update(deltaTime);


	// the description scrolls by itself when it does not fit: waits, goes down slowly, waits, and again
	float max = descriptionMax();
	if (max <= 0)
		mDescScroll = 0;
	else if (mDescIdle > 0)
		mDescIdle -= deltaTime;
	else if (mDescPhase == 1)
	{
		mDescScroll += DESC_SPEED * (mSize.y() / 720.0f) * deltaTime / 1000.0f;
		if (mDescScroll >= max)
		{
			mDescScroll = max;
			mDescPhase = 2;
			mDescTimer = DESC_PAUSE;
		}
	}
	else
	{
		mDescTimer -= deltaTime;
		if (mDescTimer <= 0)
		{
			if (mDescPhase == 0)
				mDescPhase = 1;
			else
			{
				mDescPhase = 0;
				mDescScroll = 0;
				mDescTimer = DESC_PAUSE;
			}
		}
	}

	// another game, or the same one found again after the lists were rebuilt
	mClockElapsed += deltaTime;
	if (mClockElapsed >= 1000)
	{
		mClockElapsed = 0;

		// the game of the info is now the one that is open: this is the view of that game
		if (mInfo && isOpenGame())
			mInfo = false;

		if (!mInfo && (GameSession::runningGame() != mGame || GameSession::runningGameName() != mGameName))
			reload();
	}
}

// ---------------------------------------------------------------------------------------------
// drawing

void GameView::renderPanels(const Transform4x4f& trans)
{
	auto theme = ThemeData::getMenuTheme();
	float W = mSize.x(), H = mSize.y();
	float margin = UiMetrics::pageMargin();
	float top = panelTop();
	float leftW = W * 0.55f;
	float rightX = margin + leftW + W * 0.03f;
	float rightW = W - margin - rightX;
	float bottom = resumeRect().y + resumeRect().h + H * 0.02f;

	// the color the menus have behind their text, so the text is as readable as in them
	unsigned int panel = menuPanelColor();
	float radius = H * 0.02f;

	const float reach = H * 0.03f;

	Renderer::setMatrix(trans);
	drawShadow(margin, top, leftW, bottom - top, radius, reach);
	drawPanel(margin, top, leftW, bottom - top, panel, radius);
	drawVolume(mWindow, trans, margin, top, leftW, bottom - top, radius);

	if (!mFacts.empty())
	{
		float last = mFacts.back().value->getPosition().y() + mFacts.back().value->getSize().y();
		drawShadow(rightX, top, rightW, last - top + W * 0.015f, radius, reach);
		drawPanel(rightX, top, rightW, last - top + W * 0.015f, panel, radius);
		drawVolume(mWindow, trans, rightX, top, rightW, last - top + W * 0.015f, radius);
	}
}

// A rounded button; the one that has the focus has the outline every cursor has
static void drawButton(Window* window, const Transform4x4f& trans, const Renderer::Rect& r, unsigned int fill, bool focus, unsigned int frame, float line, bool round = false)
{
	// (the round ones are as the discs of the dock)
	float radius = round ? std::min(r.w, r.h) / 2.0f : uiRadius();
	drawShadow((float)r.x, (float)r.y, (float)r.w, (float)r.h, radius, r.h * 0.3f, 0.13f);
	drawPanel((float)r.x, (float)r.y, (float)r.w, (float)r.h, fill, radius);
	drawVolume(window, trans, (float)r.x, (float)r.y, (float)r.w, (float)r.h, radius);
	if (focus)
		drawOutline((float)r.x, (float)r.y, (float)r.w, (float)r.h, frame, uiLine(), radius);
}

void GameView::renderActions(const Transform4x4f& trans)
{
	auto theme = ThemeData::getMenuTheme();
	Renderer::Rect resume = resumeRect();
	bool focus = mFocus == Focus::Actions;
	float line = std::max(2.0f, mSize.y() * 0.004f);

	// the selected one has a frame of the color of the text, and its fill is a stronger shade of the one
	// it has when it is not
	Renderer::setMatrix(trans);
	// green to play, orange to go on with the game that is open (it is the same button)
	const bool resuming = !mInfo || isOpenGame();
	const unsigned int color = resuming ? 0xE0820AFF : 0x2E9E4AFF;
	drawButton(mWindow, trans, resume, focus ? color : withAlpha(color, 0xC0), focus, theme->Text.color, line);

	mResumeText->setColor(0xFFFFFFFF);
	mResumeText->render(trans);
}

// the shortcuts: manual and favorite
void GameView::renderIcons(const Transform4x4f& trans)
{
	auto theme = ThemeData::getMenuTheme();
	float line = std::max(2.0f, mSize.y() * 0.004f);
	bool favorite = mGame != nullptr && mGame->getSourceFileData()->getFavorite();

	for (int i = 0; i < iconCount(); i++)
	{
		Renderer::Rect r = iconRect(i);
		bool enabled = iconEnabled(i);
		bool focus = enabled && mFocus == Focus::Icons && mIcon == i;
		const bool marked = i == 1 && favorite;

		// a favorite is all of dark yellow, with a white glyph
		Renderer::setMatrix(trans);
		drawButton(mWindow, trans, r, marked ? (focus ? 0xF0A820FF : 0xE09A18FF) : buttonFill(focus, enabled), focus, theme->Text.color, line, true);

		// the icons are pictures (white, tinted), centered on the circle by their own shape: the glyphs of a font
		// have their own space above and below and never sit at the center of it
		if (mIconImages[i] == nullptr)
		{
			static const char* const files[] = { ":/dock/manual.svg", ":/star_inset.svg", ":/dock/trophy.svg" };

			mIconImages[i].reset(new ImageComponent(mWindow));
			mIconImages[i]->setIsLinear(true);
			mIconImages[i]->setImage(files[i]);
			mIconImages[i]->setOrigin(0.5f, 0.5f);
		}

		// (the star is drawn larger: its shape is lighter than the others')
		const float fill = i == 1 ? 0.62f : 0.52f;
		mIconImages[i]->setResize(r.w * fill, r.h * fill);
		// (the book spans a little lower than the middle of its picture: it is moved up to the center of the circle)
		mIconImages[i]->setPosition(r.x + r.w / 2.0f, r.y + r.h / 2.0f - (i == 0 ? r.h * fill / 24.0f : 0.0f));
		mIconImages[i]->setColorShift(marked ? 0xFFFFFFFF : withAlpha(theme->Text.color, enabled ? 0xFF : 0x50));
		mIconImages[i]->render(trans);
	}
}

// The description inside its box, moved up by what it is scrolled; with a bar when it does not fit
void GameView::renderDescription(const Transform4x4f& trans)
{
	auto theme = ThemeData::getMenuTheme();
	Renderer::Rect box = descriptionRect();

	// (the clip is in the screen: what the view is moved by while it slides goes in it)
	Vector3f move = trans.translation();
	Renderer::pushClipRect(Renderer::Rect(box.x + (int)move.x(), box.y + (int)move.y(), box.w, box.h));

	mDescription->setPosition((float)box.x, box.y - mDescScroll);
	mDescription->setColor(theme->Text.color);
	mDescription->render(trans);

	Renderer::popClipRect();

	float max = descriptionMax();
	if (max > 0)
	{
		float bar = mSize.x() * 0.006f;
		float x = box.x + box.w - bar;
		float total = mDescription->getSize().y();
		float thumb = std::max(box.h * 0.12f, box.h * box.h / total);

		Renderer::setMatrix(trans);
		Renderer::drawRect(x, (float)box.y, bar, (float)box.h, withAlpha(theme->Text.color, 0x28));
		Renderer::drawRect(x, box.y + (box.h - thumb) * (mDescScroll / max), bar, thumb, withAlpha(theme->Text.color, 0xB0));
	}
}

void GameView::renderGallery(const Transform4x4f& trans)
{
	if (mThumbs.empty())
		return;

	auto theme = ThemeData::getMenuTheme();
	Renderer::Rect gallery = galleryRect();
	float boxW = thumbWidth(), boxH = gallery.h * 0.92f;
	float step = boxW + mSize.x() * 0.012f;
	float line = std::max(2.0f, mSize.y() * 0.005f);

	// (the clip is in the screen: what the view is moved by while it slides goes in it; the room at
	// the sides is for the frame of the selected one)
	Vector3f move = trans.translation();
	int room = (int)(line * 2);
	Renderer::pushClipRect(Renderer::Rect(gallery.x - room + (int)move.x(), gallery.y + (int)move.y(), gallery.w + 2 * room, gallery.h));

	for (int i = 0; i < (int)mThumbs.size(); i++)
	{
		float x = gallery.x + i * step - mScroll;
		float y = gallery.y + (gallery.h - boxH) / 2;

		if (x + boxW < gallery.x || x > gallery.x + gallery.w)
			continue;

		Thumb& thumb = mThumbs[i];
		bool selected = mFocus == Focus::Gallery && i == mThumb;

		Renderer::setMatrix(trans);
		drawShadow(x, y, boxW, boxH, 0.0f, line * 4.0f, 0.13f);
		if (selected)
			Renderer::drawRect(x - line, y - line, boxW + 2 * line, boxH + 2 * line, menuSelectionColor());
		Renderer::drawRect(x, y, boxW, boxH, withAlpha(theme->Background.color, 0xC8));

		if (thumb.image)
		{
			thumb.image->setPosition(x + boxW / 2, y + boxH / 2);
			thumb.image->render(trans);
		}

		// a video says what it is over its picture
		if (thumb.kind != Kind::Image)
		{
			Renderer::setMatrix(trans);
			float badge = boxH * 0.42f;
			Renderer::drawRect(x + (boxW - badge) / 2, y + (boxH - badge) / 2, badge, badge, 0x000000A0);

			TextComponent glyph(mWindow);
			glyph.setFont(Font::get((int)(badge * 0.55f), ":/fontawesome-webfont.ttf"));
			glyph.setText(GLYPH_PLAY);
			glyph.setColor(0xFFFFFFFF);
			glyph.setHorizontalAlignment(ALIGN_CENTER);
			glyph.setVerticalAlignment(ALIGN_CENTER);
			glyph.setPosition(x + (boxW - badge) / 2, y + (boxH - badge) / 2);
			glyph.setSize(badge, badge);
			glyph.render(trans);

			TextComponent label(mWindow);
			auto labelFont = UiMetrics::atLeast(UiMetrics::uiFont(UiMetrics::TEXT_SMALL), UiMetrics::small());
			label.setFont(labelFont);
			label.setText(_("VIDEO"));
			label.setColor(0xFFFFFFFF);
			label.setHorizontalAlignment(ALIGN_CENTER);
			label.setPosition(x, y + boxH - labelFont->getHeight() * 1.2f);
			label.setSize(boxW, labelFont->getHeight());
			Renderer::setMatrix(trans);
			Renderer::drawRect(x, y + boxH - labelFont->getHeight() * 1.3f, boxW, labelFont->getHeight() * 1.3f, 0x000000A0);
			label.render(trans);
		}
	}

	Renderer::popClipRect();

	// the bar of the gallery, under it, when the media does not fit
	float content = mThumbs.size() * step - mSize.x() * 0.012f;
	if (content > gallery.w)
	{
		float barH = std::max(3.0f, mSize.y() * 0.008f);
		float barY = gallery.y + gallery.h + mSize.y() * 0.012f;
		float thumb = std::max(gallery.w * 0.1f, gallery.w * gallery.w / content);
		float max = content - gallery.w;

		Renderer::setMatrix(trans);
		drawPanel((float)gallery.x, barY, (float)gallery.w, barH, withAlpha(theme->Text.color, 0x28), barH / 2);
		drawPanel(gallery.x + (gallery.w - thumb) * (mScroll / max), barY, thumb, barH, withAlpha(theme->Text.color, 0xB0), barH / 2);
	}
}

void GameView::render(const Transform4x4f& parentTrans)
{
	Transform4x4f trans = parentTrans * getTransform();
	auto theme = ThemeData::getMenuTheme();

	Renderer::setMatrix(trans);
	Renderer::drawRect(0.0f, 0.0f, mSize.x(), mSize.y(), 0x101010FF);

	// always the same: the main image blurred, or a color
	if (mBlur != nullptr)
	{
		mBlur->render(trans);
		Renderer::setMatrix(trans);
		Renderer::drawRect(0.0f, 0.0f, mSize.x(), mSize.y(), 0x00000070);
	}
	else
	{
		Renderer::setMatrix(trans);
		Renderer::drawRect(0.0f, 0.0f, mSize.x(), mSize.y(), mColorLight, mColorDark, true);
	}

	Renderer::setMatrix(trans);
	drawEdgeFades(mSize.x(), mSize.y());

	renderPanels(trans);

	// by weight: the logo (or the title), the description, then the data
	if (mLogo->hasImage())
		mLogo->render(trans);
	else
	{
		mTitle->setColor(theme->Title.color);
		mTitle->render(trans);
	}

	renderDescription(trans);

	for (Fact& fact : mFacts)
	{
		fact.label->setColor(withAlpha(theme->TextSmall.color, 0xA0));
		fact.value->setColor(theme->Text.color);
		fact.label->render(trans);
		fact.value->render(trans);
	}

	renderIcons(trans);
	renderActions(trans);
	renderGallery(trans);
}

// ---------------------------------------------------------------------------------------------
// touch and mouse

bool GameView::onMouseClick(int button, bool pressed, int x, int y)
{
	if (button != 1)
		return false;

	auto inside = [](const Renderer::Rect& r, int px, int py) { return px >= r.x && px < r.x + r.w && py >= r.y && py < r.y + r.h; };

	if (pressed)
	{
		mPressed = true;
		mDragging = false;
		mPressX = x;
		mPressY = y;
		mPressScroll = mScroll;
		mPressDescScroll = mDescScroll;

		// what moves with the drag: the gallery sideways, the description up and down
		mDragTarget = 0;
		Renderer::Rect gallery = galleryRect();
		if (inside(Renderer::Rect(gallery.x, gallery.y, gallery.w, gallery.h + (int)(mSize.y() * 0.04f)), x, y))
			mDragTarget = 1;
		else if (inside(descriptionRect(), x, y))
			mDragTarget = 2;

		mWindow->setMouseCapture(this);
		return true;
	}

	if (!mPressed)
		return false;

	mWindow->releaseMouseCapture();
	mPressed = false;

	if (!mDragging)
	{
		for (int i = 0; i < iconCount(); i++)
			if (iconEnabled(i) && inside(iconRect(i), x, y))
			{
				mFocus = Focus::Icons;
				mIcon = i;
				if (i == 1)
					toggleFavorite();
				else if (i == 2)
					openAchievements();
				else
					openManual();

				mDragging = false;
				return true;
			}

		if (inside(resumeRect(), x, y))
		{
			mFocus = Focus::Actions;
			mAction = 0;
			resume();
		}
		else
		{
			int thumb = thumbAt(x, y);
			if (thumb >= 0)
			{
				mFocus = Focus::Gallery;
				mThumb = thumb;
				openThumb(thumb);
			}
		}
	}

	mDragging = false;
	mDragTarget = 0;
	return true;
}

void GameView::onMouseMove(int x, int y)
{
	mMouseX = x;
	mMouseY = y;

	if (!mPressed)
		return;

	float threshold = Renderer::getTouchSlop();
	if (!mDragging && ((mDragTarget == 1 && std::fabs((float)(x - mPressX)) > threshold) || (mDragTarget == 2 && std::fabs((float)(y - mPressY)) > threshold)))
		mDragging = true;

	if (mDragging && mDragTarget == 1)
	{
		mScroll = mPressScroll - (float)(x - mPressX);
		clampScroll();
	}
	else if (mDragging && mDragTarget == 2)
	{
		mDescScroll = mPressDescScroll - (float)(y - mPressY);
		mDescScroll = std::min(std::max(mDescScroll, 0.0f), descriptionMax());
		mDescIdle = DESC_IDLE;
	}
}

bool GameView::onMouseWheel(int delta)
{
	// over the description it moves that, and anywhere else the gallery
	Renderer::Rect box = descriptionRect();
	if (mMouseX >= box.x && mMouseX < box.x + box.w && mMouseY >= box.y && mMouseY < box.y + box.h)
	{
		scrollDescription(-delta * mSize.y() * 0.06f, true);
		return true;
	}

	mScroll -= delta * thumbWidth() * 0.5f;
	clampScroll();
	return true;
}
