#include "Sound.h"
#include "views/GameView.h"
#include <thread>
#include "components/PageHeader.h"
#include "components/RatingComponent.h"
#include "scrapers/TileArtScrape.h"

#include "guis/GuiImageViewer.h"
#include "guis/GuiMetaDataEd.h"
#include "guis/GuiMenu.h"
#include "guis/GuiSettings.h"
#include "CollectionSystemManager.h"
#include "ImageIO.h"
#include "Settings.h"
#include "resources/ResourceManager.h"
#include "resources/TextureResource.h"
#include <cstdlib>
#include "views/MainTabs.h"
#include "views/Palette.h"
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

	// automatic scroll of the description (pixels per second at 720 lines), and its pauses
	const float DESC_SPEED = 22.0f;
	const int ENTERING = 250; // ms in which the directions are ignored when the view is shown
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
		return year == "0000" || date.compare(0, 8, "19700101") == 0 ? "" : year; // (the editor writes that day when there is none)
	}
}

GameView::GameView(Window* window)
	: GuiComponent(window), mScrollbar(window), mGame(nullptr), mFocus(Focus::Buttons), mButton(PLAY), mThumb(0), mScroll(0), mClockElapsed(0),
	mDescScroll(0), mDescPhase(0), mDescTimer(DESC_PAUSE), mDescIdle(0), mMouseX(0), mMouseY(0), mDragTarget(0), mPressY(0),
	mInfo(false), mPressed(false), mDragging(false), mPressX(0)
{
	// before setSize(): the layout it triggers needs them
	mLogo = std::unique_ptr<ImageComponent>(new ImageComponent(window));
	mTitle = std::unique_ptr<TextComponent>(new TextComponent(window));
	mDescription = std::unique_ptr<TextComponent>(new TextComponent(window));
	mResumeText = std::unique_ptr<TextComponent>(new TextComponent(window));
	mScrollbar.setAutoHide(true); // (as the one of Home)

	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());
	reload();
}

GameView::~GameView()
{
	mBlurAlive->store(false);
}

void GameView::setInfoGame(FileData* game)
{
	if (game == nullptr && !mInfo)
		return;

	mInfo = game != nullptr;
	mGame = game;
	mGameName = game != nullptr ? game->getName() : "";
	mFocus = Focus::Buttons;
	mButton = PLAY;
	mDescScroll = 0;
	mDescPhase = 0;
	mDescTimer = DESC_PAUSE;
	mDescIdle = 0;
	if (game != nullptr && isShowing()) // (if not, it is read when it is shown)
		reload();
}

// the game of this view is the one that is running (the info of a game is not always)
bool GameView::canBeClosed() const
{
	return (!mInfo || isOpenGame()) && GameSession::canClose();
}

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
	return Renderer::Rect(margin, (int)(mSize.y() * 0.91f) - h, (int)mSize.x() - 2 * margin, h);
}

Renderer::Rect GameView::playRect() const
{
	int h = (int)(mSize.y() * 0.08f);
	int w = (int)std::min(mSize.y() * 0.36f, mSize.x() * 0.3f);
	int margin = (int)UiMetrics::pageMargin();
	int pad = (int)(mSize.x() * 0.015f);
	if (isCompact())
	{
		const float head = headHeight();
		return Renderer::Rect(margin + pad, (int)(panelTop() + pad + (head > 0.0f ? head + mSize.y() * 0.03f : 0.0f)), w, h);
	}

	int bottom = galleryRect().y - (int)(mSize.y() * 0.03f);
	if (mThumbs.empty())
		bottom = (int)(mSize.y() * 0.91f);

	return Renderer::Rect(margin + pad, bottom - h - (int)(mSize.y() * 0.015f), w, h);
}

// There is nothing to put between the name and the button: the panel is only as tall as they are
bool GameView::isCompact() const
{
	return mThumbs.empty() && mDescription->getValue().empty();
}

// What is at the top of the panel: the logo or, without one, the name (unless the header has it: nothing then)
float GameView::headHeight() const
{
	if (!mLogo->hasImage() && mHeader != nullptr)
		return mStars ? mStars->getSize().y() : 0.0f;

	const float name = mLogo->hasImage() ? 0.0f : mTitle->getSize().y();
	if (isCompact())
		return mLogo->hasImage() ? mSize.y() * 0.16f : name;

	return std::max(name, (playRect().y - mSize.y() * 0.02f - panelTop()) * 0.34f);
}

// a little lower than the status indicators, which are at the top of the screen, or than the header
float GameView::panelTop() const
{
	return (mHeader != nullptr ? UiMetrics::pageTop() : UiMetrics::titleTop()) + mSize.y() * 0.025f;
}

// The row at the bottom of the panel: the button to play at its left, and the shortcuts at the right end
Renderer::Rect GameView::buttonRect(int button) const
{
	const Renderer::Rect play = playRect();
	if (button == PLAY)
		return play;

	int side = (int)(mSize.y() * 0.065f);
	int gap = (int)(side * 0.25f);
	int right = (int)(UiMetrics::pageMargin() + mSize.x() * 0.55f - mSize.x() * 0.015f);
	const int last = buttonCount() - 1;
	return Renderer::Rect(right - (last - button) * (side + gap) - side, play.y + (play.h - side) / 2, side, side);
}

// what the description has: the box under the logo, up to the buttons
Renderer::Rect GameView::descriptionRect() const
{
	float W = mSize.x(), H = mSize.y();
	float pad = W * 0.015f;
	float top = panelTop();
	const float head = headHeight();
	float y = top + pad + (head > 0.0f ? head + H * 0.02f : 0.0f);
	float bottom = playRect().y - H * 0.02f - pad;
	return Renderer::Rect((int)(UiMetrics::pageMargin() + pad), (int)y, (int)(W * 0.55f - 2 * pad), (int)std::max(10.0f, bottom - y));
}

int GameView::buttonCount() const
{
	return mGame != nullptr && GuiAchievementsPage::isAvailable(mGame) ? ACHIEVEMENTS + 1 : ACHIEVEMENTS;
}

bool GameView::buttonEnabled(int button) const
{
	if (button == PLAY)
		return true;

	if (mGame == nullptr || button >= buttonCount())
		return false;

	if (button == MANUAL)
		return !mManual.empty();

	// only games go to the favorites, not the apps
	SystemData* system = mGame->getSourceFileData()->getSystem();
	return button == ACHIEVEMENTS || (system != nullptr && system->isGameSystem());
}

void GameView::press(int button)
{
	switch (button)
	{
	case MANUAL:
		GuiImageViewer::showPdf(mWindow, mManual);
		break;
	case FAVORITE:
		CollectionSystemManager::get()->toggleGameInCollection(mGame->getSourceFileData(), "Favorites");
		break;
	case ACHIEVEMENTS:
		GuiAchievementsPage::show(mWindow, mGame);
		break;
	default:
		Sound::navigation(Sound::Nav::Launch);
		resume();
	}
}

float GameView::thumbWidth() const
{
	return galleryRect().h * 0.92f * 1.35f;
}

float GameView::thumbStep() const
{
	return thumbWidth() + mSize.x() * 0.012f;
}

float GameView::galleryContent() const
{
	return mThumbs.size() * thumbStep() - mSize.x() * 0.012f;
}

int GameView::thumbAt(int x, int y) const
{
	Renderer::Rect gallery = galleryRect();
	const float along = x - gallery.x + mScroll;
	if (along < 0 || y < gallery.y || y >= gallery.y + gallery.h)
		return -1;

	const int index = (int)(along / thumbStep());
	return index < (int)mThumbs.size() ? index : -1;
}

void GameView::clampScroll()
{
	mScroll = std::min(std::max(mScroll, 0.0f), std::max(0.0f, galleryContent() - galleryRect().w));
}

void GameView::ensureThumbVisible()
{
	if (mThumb < 0 || mThumb >= (int)mThumbs.size())
		return;

	float left = mThumb * thumbStep();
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
		FileData* running = GameSession::runningGame();
		const std::string name = running != nullptr ? running->getName() : GameSession::runningGameName();
		if (running != mGame || name != mGameName)
		{
			mDescScroll = 0;
			mDescPhase = 0;
			mDescTimer = DESC_PAUSE;
		}

		mGame = running;
		mGameName = name;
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

		for (const std::string& path : source->getFileMedias())
		{
			Thumb thumb;
			thumb.kind = Kind::Image;
			thumb.path = path;
			mThumbs.push_back(std::move(thumb));
		}
	}

	mThumb = std::min(mThumb, std::max(0, (int)mThumbs.size() - 1));
	if (mThumbs.empty())
		mFocus = Focus::Buttons;
	if (!buttonEnabled(mButton))
		mButton = PLAY;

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

	// (the information of a game can have the header of the menus, with its name)
	mHeader.reset();
	if (mInfo && Settings::getInstance()->getBool("GameInfoHeader"))
	{
		mHeader = std::unique_ptr<PageHeader>(new PageHeader(mWindow, mGameName, [] { ViewController::get()->closeGameInfo(); }));
		mHeader->setOverPicture(true);
		addChild(mHeader.get());
		top = panelTop();
	}

	// the logo, and the title in its place when there is none
	std::string logo;
	if (mGame != nullptr)
	{
		logo = mGame->getMetadata(MetaDataId::Wheel);
		if (logo.empty() || !Utils::FileSystem::exists(logo))
			logo = mGame->getMarqueePath();
	}

	// the rating, at the top right of the panel: what is at the top leaves it its room
	mStars.reset();
	if (mGame != nullptr && mGame->getMetadata().getFloat(MetaDataId::Rating) > 0)
	{
		mStars = std::unique_ptr<RatingComponent>(new RatingComponent(mWindow));
		mStars->setValue(mGame->getMetadata(MetaDataId::Rating));
		mStars->setColorShift(theme->Text.color);
		mStars->setUnfilledColor(theme->Text.color);
		mStars->setSize(0, H * 0.04f); // (as wide as its five stars)
		mStars->setPosition(margin + leftW - pad - mStars->getSize().x(), top + pad);
	}

	const float headW = leftW - 2 * pad - (mStars ? mStars->getSize().x() + pad : 0.0f);
	mLogo->setImage(logo);

	mTitle->setFont(UiMetrics::uiFont(UiMetrics::TITLE * 1.35f));
	mTitle->setText(mGameName);
	mTitle->setHorizontalAlignment(ALIGN_LEFT);
	mTitle->setVerticalAlignment(ALIGN_CENTER);
	mTitle->setPosition(margin + pad, top + pad);
	mTitle->setSize(headW, 0); // (as many lines as it needs)

	// (whether there is one is part of what the rest takes)
	mDescription->setText(mGame != nullptr ? mGame->getMetadata(MetaDataId::Desc) : "");

	const float headH = headHeight();
	mTitle->setSize(headW, headH);
	mLogo->setOrigin(0.0f, 0.0f);
	mLogo->setPosition(margin + pad, top + pad);
	mLogo->setMaxSize(headW, headH);

	const Renderer::Rect play = playRect();

	// the description follows what the logo takes: its text is as long as it needs, and the view
	// scrolls it inside its box
	Renderer::Rect desc = descriptionRect();
	float bar = W * 0.006f;
	// for a screen seen from the couch: the description is a little larger than the text of the menus, and the data
	// (labels and values) are as large as it is
	const int reading = (int)std::max(UiMetrics::uiPixels(UiMetrics::TEXT) * 1.2f, UiMetrics::medium());
	auto readingFont = UiMetrics::textFont(reading);
	mDescription->setFont(readingFont);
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
		facts.push_back(std::make_pair(_("Players"), mGame->getMetadata(MetaDataId::Players)));
		facts.push_back(std::make_pair(_("Developer"), mGame->getMetadata(MetaDataId::Developer)));
		facts.push_back(std::make_pair(_("Publisher"), mGame->getMetadata(MetaDataId::Publisher)));
		facts.push_back(std::make_pair(_("Genre"), mGame->getMetadata(MetaDataId::Genre)));
	}

	mFacts.clear();
	float y = top + pad;

	facts.erase(std::remove_if(facts.begin(), facts.end(), [](const std::pair<std::string, std::string>& fact) { return fact.second.empty(); }), facts.end());

	// the year and the players are short: together in a row, and there is more room for the text
	const auto isShort = [](const std::pair<std::string, std::string>& fact) { return fact.first == _("Released") || fact.first == _("Players"); };
	const auto pairs = [&](size_t i) { return i + 1 < facts.size() && isShort(facts[i]) && isShort(facts[i + 1]); };
	int rows = (int)facts.size();
	for (size_t i = 0; i < facts.size(); i++)
		if (pairs(i))
			rows--;

	const float available = (isCompact() ? H * 0.915f : play.y + play.h + H * 0.02f) - pad - y; // (their panel ends with the other one)
	// (a label is all capitals: it needs less than a line, and is closer to its value for it)
	const float labelLine = 0.85f, valueLine = 1.1f, gap = H * 0.012f;
	const int factSize = (int)(reading * Renderer::ScreenSettings::fontScale()); // (scaled, as the description is)
	const float fits = rows > 0 ? ((available + gap) / rows - gap) / ((labelLine + valueLine) * UiMetrics::textFont(factSize, FONT_PATH_CONDENSED)->getHeight()) : 1.0f;
	auto factFont = UiMetrics::textFont((int)std::max(factSize * std::min(0.95f, fits), std::min((float)factSize, UiMetrics::small())), FONT_PATH_CONDENSED);

	const float labelH = factFont->getHeight() * labelLine;
	const float valueH = factFont->getHeight() * valueLine;
	const float factW = rightW - 2 * pad;
	for (size_t i = 0; i < facts.size(); i++)
	{
		const auto& fact = facts[i];
		const bool second = i > 0 && pairs(i - 1);
		const float factX = rightX + pad + (second ? factW * 0.55f : 0.0f);
		const float width = second ? factW * 0.45f : pairs(i) ? factW * 0.55f - pad : factW;

		Fact entry;
		entry.label = std::unique_ptr<TextComponent>(new TextComponent(mWindow));
		entry.label->setFont(factFont);
		entry.label->setText(Utils::String::toUpper(fact.first));
		entry.label->setPosition(factX, y);
		entry.label->setSize(width, labelH);

		entry.value = std::unique_ptr<TextComponent>(new TextComponent(mWindow));
		entry.value->setFont(factFont);
		entry.value->setText(fact.second);
		entry.value->setPosition(factX, y + labelH);
		entry.value->setSize(width, valueH);
		entry.value->scrollIfLong(); // (a long name of a system goes around, which it only does while shown)
		entry.value->onShow();

		if (!pairs(i))
			y += labelH + valueH + gap;
		mFacts.push_back(std::move(entry));
	}

	mMainPanel = Vector4f(margin, top, leftW, play.y + play.h + H * 0.02f - top);
	mFactsPanel = Vector4f::Zero();
	if (!mFacts.empty())
		mFactsPanel = Vector4f(rightX, top, rightW, y - gap + pad - top); // (without what is left after the last one)

	// the buttons
	mResumeText->setFont(UiMetrics::uiFont(UiMetrics::TITLE));
	mResumeText->setText(std::string(GLYPH_PLAY) + "   " + (!mInfo || isOpenGame() ? _("RESUME") : _("PLAY")));
	mResumeText->setHorizontalAlignment(ALIGN_CENTER);
	mResumeText->setVerticalAlignment(ALIGN_CENTER);
	mResumeText->setPosition((float)play.x, (float)play.y);
	mResumeText->setSize((float)play.w, (float)play.h);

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

	clampScroll();
	ensureThumbVisible();
}

// The background covers the screen (a good deal bigger than that: only the middle of the picture, and softer)
void GameView::placeBackground()
{
	if (mBlur == nullptr)
		return;

	const float cover = std::max(mSize.x() / mBlurSize.x(), mSize.y() / mBlurSize.y()) * 1.6f;
	mBlur->setResize(mBlurSize.x() * cover, mBlurSize.y() * cover);
	mBlur->setPosition(mSize.x() / 2, mSize.y() / 2);
}

// The background: the main image blurred (a tiny copy of it, stretched with
// smoothing). Without one there is none, and it is the background of the menus.
void GameView::buildBackground()
{
	if (mGame == nullptr)
	{
		mBlurGen++;
		mBlur.reset();
		mBlurKey.clear();
		return;
	}

	std::string path = mGame->getImagePath();
	if (path.empty() || !Utils::FileSystem::exists(path))
	{
		mBlurGen++;
		mBlur.reset();
		mBlurKey.clear();
		return;
	}

	// (a new scrape can leave another picture with the same name)
	const std::string key = path + "|" + std::to_string(Utils::FileSystem::getFileModificationDate(path).getTime());
	if (key == mBlurKey) // (it is there, or on its way)
	{
		placeBackground();
		return;
	}

	mBlur.reset();
	mBlurKey = key;

	const uint64_t gen = ++mBlurGen;
	const auto alive = mBlurAlive;
	Window* window = mWindow;

	std::thread([this, alive, window, gen, path]()
	{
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
		auto small = std::make_shared<std::vector<unsigned char>>(w * h * 4);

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
					(*small)[(y * w + x) * 4 + c] = (unsigned char)(sum[c] / std::max(1ul, count));
			}

		delete[] pixels;

		if (!alive->load())
			return;

		window->postToUiThread([this, alive, gen, w, h, small]()
		{
			if (!alive->load() || gen != mBlurGen)
				return;

			auto texture = TextureResource::get("", false, true);
			texture->initFromPixels(small->data(), w, h);

			mBlur = std::unique_ptr<ImageComponent>(new ImageComponent(mWindow));
			mBlur->setImage(texture);
			mBlur->setOrigin(0.5f, 0.5f);
			mBlurSize = Vector2f((float)w, (float)h);
			placeBackground();
		});
	}).detach();
}

void GameView::onShow()
{
	GuiComponent::onShow();
	mFocus = Focus::Buttons;
	mButton = PLAY;
	mEntering = ENTERING;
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
	if (canBeClosed())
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

// The options of the view: what the metadata editor is, as it is in the game lists
void GameView::openOptions()
{
	auto s = new GuiSettings(mWindow, mInfo ? _("INFO") : _("NOW OPEN"), "", nullptr, true);

	if (mGame != nullptr)
		s->addEntry(_("EDIT METADATA"), false, [this, s]
		{
			GameView* self = this;
			s->close();
			self->editMetadata();
		}, ":/icons/edit-fill.svg");

	if (canBeClosed())
		s->addEntry(_("CLOSE"), false, [this, s]
		{
			GameView* self = this;
			s->close();
			self->askClose();
		}, ":/icons/close-circle-fill.svg");

	GuiMenu::addHomeEntry(s->getMenu(), mWindow);
	mWindow->pushGui(s);
}

// How much of the text is below the box
float GameView::descriptionMax() const
{
	return mDescription->getValue().empty() ? 0.0f : std::max(0.0f, mDescription->getSize().y() - descriptionRect().h);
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

	// (what is left of the move in the list the game comes from)
	if (mEntering > 0 && (config->isMappedLike("up", input) || config->isMappedLike("down", input) || config->isMappedLike("left", input) || config->isMappedLike("right", input)))
		return true;

	if (config->isMappedTo(BUTTON_BACK, input))
	{
		if (mInfo)
			ViewController::get()->closeGameInfo();
		else
			ViewController::get()->goToTab(TAB_HOME);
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

		if (mFocus == Focus::Buttons)
		{
			// the ones that are not there are skipped
			for (int i = mButton + d; i >= 0 && i < buttonCount(); i += d)
				if (buttonEnabled(i))
				{
					mButton = i;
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
		if (!mThumbs.empty())
			mFocus = Focus::Gallery;
		Sound::navigation(Sound::Nav::Scroll);
		return true;
	}

	if (config->isMappedLike("up", input))
	{
		mFocus = Focus::Buttons;
		Sound::navigation(Sound::Nav::Scroll);
		return true;
	}

	if (config->isMappedTo(BUTTON_OK, input))
	{
		if (mFocus == Focus::Gallery)
			openThumb(mThumb);
		else
			press(mButton);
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
	else if (mButton != PLAY)
		prompts.push_back(HelpPrompt(BUTTON_OK, mButton == MANUAL ? _("MANUAL") : mButton == FAVORITE ? _("FAVORITE") : _("ACHIEVEMENTS")));
	else
		prompts.push_back(HelpPrompt(BUTTON_OK, mInfo && !isOpenGame() ? _("PLAY") : _("RESUME")));

	if (descriptionMax() > 0)
		prompts.push_back(HelpPrompt("lr", _("SCROLL TEXT")));

	if (canBeClosed())
		prompts.push_back(HelpPrompt("x", _("CLOSE")));

	prompts.push_back(HelpPrompt(BUTTON_BACK, mInfo ? _("BACK") : _("HOME")));

	return prompts;
}

void GameView::update(int deltaTime)
{
	GuiComponent::update(deltaTime);
	mEntering = std::max(0, mEntering - deltaTime);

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

	for (Fact& fact : mFacts)
		fact.value->update(deltaTime);

	// another game, or the same one found again after the lists were rebuilt
	mClockElapsed += deltaTime;
	if (mClockElapsed >= 1000)
	{
		mClockElapsed = 0;

		// the game of the info is now the one that is open: this is the view of that game
		bool changed = mInfo && isOpenGame();
		if (changed)
			mInfo = false;
		else if (!mInfo)
		{
			FileData* running = GameSession::runningGame();
			changed = running != mGame || (running != nullptr ? running->getName() : GameSession::runningGameName()) != mGameName;
		}

		if (changed)
		{
			reload();
			ViewController::get()->updateHelpPrompts(); // (what the buttons do is not the same for a game that is open)
		}
	}
}

// ---------------------------------------------------------------------------------------------
// drawing

void GameView::renderPanels(const Transform4x4f& trans)
{
	// over a picture, the color the menus have behind their text, so the text is as readable as in them
	const unsigned int color = menuPanelColor();
	Renderer::setMatrix(trans);
	for (const Vector4f& panel : { mMainPanel, mFactsPanel })
		if (panel.w() > 0)
			drawCard(panel.x(), panel.y(), panel.z(), panel.w(), color);
}

void GameView::renderPlay(const Transform4x4f& trans)
{
	bool focus = mFocus == Focus::Buttons && mButton == PLAY;

	// the selected one has a frame of the color of the text, and its fill is a stronger shade of the one
	// it has when it is not
	// green to play, orange to go on with the game that is open (it is the same button)
	const bool resuming = !mInfo || isOpenGame();
	const unsigned int color = imagoColor(resuming ? "vivid-orange" : "spring-green")->dark;
	drawButton(trans, playRect(), focus ? color : withAlpha(color, 0xC0), focus);

	mResumeText->setColor(0xFFFFFFFF);
	mResumeText->render(trans);
}

// the shortcuts: the manual, the favorites and the achievements
void GameView::renderIcons(const Transform4x4f& trans)
{
	auto theme = ThemeData::getMenuTheme();
	bool favorite = mGame != nullptr && mGame->getSourceFileData()->getFavorite();

	for (int i = MANUAL; i < buttonCount(); i++)
	{
		Renderer::Rect r = buttonRect(i);
		bool enabled = buttonEnabled(i);
		bool focus = enabled && mFocus == Focus::Buttons && mButton == i;
		const bool marked = i == FAVORITE && favorite;

		// a favorite is all of yellow, with a white glyph
		const unsigned int color = marked ? imagoColor("sun-yellow")->dark : enabled ? buttonFill(focus ? 1.0f : 0.0f) : faintText(0x14);
		drawButton(trans, r, color, focus, true);

		// the icons are pictures (white, tinted), centered on the circle by their own shape: the glyphs of a font
		// have their own space above and below and never sit at the center of it
		std::unique_ptr<ImageComponent>& image = mIconImages[i - MANUAL];
		if (image == nullptr)
		{
			static const char* const files[] = { ":/icons/book-2-fill.svg", ":/icons/star-fill.svg", ":/icons/trophy-fill.svg" };

			image.reset(new ImageComponent(mWindow));
			image->setImage(files[i - MANUAL]);
			image->setOrigin(0.5f, 0.5f);
		}

		// (the star is drawn larger: its shape is lighter than the others')
		const float fill = i == FAVORITE ? 0.62f : 0.52f;
		image->setResize(r.w * fill, r.h * fill);
		// (the book spans a little lower than the middle of its picture: it is moved up to the center of the circle)
		image->setPosition(r.x + r.w / 2.0f, r.y + r.h / 2.0f - (i == MANUAL ? r.h * fill / 24.0f : 0.0f));
		image->setColorShift(marked ? 0xFFFFFFFF : withAlpha(theme->Text.color, enabled ? 0xFF : 0x50));
		image->render(trans);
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
		drawPanel(x, (float)box.y, bar, (float)box.h, withAlpha(theme->Text.color, 0x28), bar / 2);
		drawPanel(x, box.y + (box.h - thumb) * (mDescScroll / max), bar, thumb, withAlpha(theme->Text.color, 0xB0), bar / 2);
	}
}

void GameView::renderGallery(const Transform4x4f& trans)
{
	if (mThumbs.empty())
		return;

	auto theme = ThemeData::getMenuTheme();
	Renderer::Rect gallery = galleryRect();
	float boxW = thumbWidth(), boxH = gallery.h * 0.92f;
	// (the row is seen across the whole screen. The clip is in the screen: what the view is moved by while
	// it slides goes in it; the room above and below is for the cursor)
	Vector3f move = trans.translation();
	const int room = (int)std::ceil(uiLine() * 2.0f);
	Renderer::pushClipRect(Renderer::Rect((int)move.x(), gallery.y - room + (int)move.y(), (int)mSize.x(), gallery.h + 2 * room));

	for (int i = 0; i < (int)mThumbs.size(); i++)
	{
		float x = gallery.x + i * thumbStep() - mScroll;
		float y = gallery.y + (gallery.h - boxH) / 2;

		if (x + boxW < 0.0f || x > mSize.x())
			continue;

		Thumb& thumb = mThumbs[i];
		bool selected = mFocus == Focus::Gallery && i == mThumb;

		Renderer::setMatrix(trans);
		drawCard(x, y, boxW, boxH, withAlpha(theme->Background.color, 0xC8));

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
			drawPanel(x + (boxW - badge) / 2, y + (boxH - badge) / 2, badge, badge, 0x000000A0, badge / 2);

			TextComponent glyph(mWindow);
			glyph.setFont(Font::get((int)(badge * 0.55f), ":/icons/icons.ttf"));
			glyph.setText(GLYPH_PLAY);
			glyph.setColor(0xFFFFFFFF);
			glyph.setHorizontalAlignment(ALIGN_CENTER);
			glyph.setVerticalAlignment(ALIGN_CENTER);
			glyph.setPosition(x + (boxW - badge) / 2, y + (boxH - badge) / 2);
			glyph.setSize(badge, badge);
			glyph.render(trans);

			TextComponent label(mWindow);
			auto labelFont = UiMetrics::atLeast(UiMetrics::smallFont(), UiMetrics::small());
			label.setFont(labelFont);
			label.setText(_("VIDEO"));
			label.setColor(0xFFFFFFFF);
			label.setHorizontalAlignment(ALIGN_CENTER);
			label.setPosition(x, y + boxH - labelFont->getHeight() * 1.2f);
			label.setSize(boxW, labelFont->getHeight());
			Renderer::setMatrix(trans);
			Renderer::enableRoundCornerStencil(x, y, boxW, boxH, uiRadius()); // (the strip keeps the corners of the box)
			Renderer::drawRect(x, y + boxH - labelFont->getHeight() * 1.3f, boxW, labelFont->getHeight() * 1.3f, 0x000000A0);
			Renderer::disableStencil();
			label.render(trans);
		}

		if (selected)
		{
			Renderer::setMatrix(trans);
			drawOutline(x, y, boxW, boxH, cursorColor(), uiLine(), uiRadius());
		}
	}

	Renderer::popClipRect();

	// the bar of the gallery, under it, when the media does not fit
	mScrollbar.setContainerBounds(Vector3f((float)gallery.x, (float)gallery.y, 0), Vector2f((float)gallery.w, gallery.h + mSize.y() * 0.024f), false);
	mScrollbar.setRange(galleryContent(), (float)gallery.w);
	mScrollbar.setScrollPosition(mScroll);
	mScrollbar.render(trans);
}

void GameView::render(const Transform4x4f& parentTrans)
{
	Transform4x4f trans = parentTrans * getTransform();
	auto theme = ThemeData::getMenuTheme();

	// black, the picture of the game if it has one, and what the theme puts behind its menus
	Renderer::setMatrix(trans);
	Renderer::drawRect(0.0f, 0.0f, mSize.x(), mSize.y(), Palette::NIGHT);
	if (mBlur != nullptr)
	{
		mBlur->render(trans);
		Renderer::setMatrix(trans);
		Renderer::drawRect(0.0f, 0.0f, mSize.x(), mSize.y(), 0x00000070);
	}
	mWindow->renderMenuFade(trans);

	if (mHeader != nullptr)
	{
		mHeader->render(trans);
		mHeader->renderEdges(trans);
	}

	renderPanels(trans);

	// by weight: the logo (or the title), the description, then the data
	if (mLogo->hasImage())
		mLogo->render(trans);
	else if (mHeader == nullptr)
	{
		mTitle->setColor(theme->Title.color);
		mTitle->render(trans);
	}

	if (mStars)
		mStars->render(trans);

	renderDescription(trans);

	for (Fact& fact : mFacts)
	{
		fact.label->setColor(withAlpha(theme->TextSmall.color, 0xA0));
		fact.value->setColor(theme->Text.color);
		fact.label->render(trans);
		fact.value->render(trans);
	}

	renderIcons(trans);
	renderPlay(trans);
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

		// what moves with the drag: the gallery sideways, the description up and down
		mDragTarget = 0;
		Renderer::Rect gallery = galleryRect();
		if (mScrollbar.touches(x, y))
		{
			mDragTarget = 3;
			mDragging = true;
			mWindow->setMouseCapture(this);
			onMouseMove(x, y); // (the content goes where the bar is touched)
			return true;
		}
		else if (inside(Renderer::Rect(0, gallery.y, (int)mSize.x(), gallery.h + (int)(mSize.y() * 0.04f)), x, y))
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
		for (int i = PLAY; i < buttonCount(); i++)
			if (buttonEnabled(i) && inside(buttonRect(i), x, y))
			{
				mFocus = Focus::Buttons;
				mButton = i;
				press(i);
				return true;
			}

		int thumb = thumbAt(x, y);
		if (thumb >= 0)
		{
			mFocus = Focus::Gallery;
			mThumb = thumb;
			openThumb(thumb);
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
	{
		mDragging = true;
		mPressX = x; // (the scroll goes on from there: what it took to be a drag would be a jump)
		mPressY = y;
	}

	if (mDragging && mDragTarget == 1)
	{
		mScroll -= (float)(x - mPressX);
		clampScroll();
	}
	else if (mDragging && mDragTarget == 3)
	{
		mScroll = mScrollbar.scrollAt(x - mScrollbar.getPosition().x());
		clampScroll();
	}
	else if (mDragging && mDragTarget == 2)
	{
		mDescScroll -= (float)(y - mPressY);
		mDescScroll = std::min(std::max(mDescScroll, 0.0f), descriptionMax());
		mDescIdle = DESC_IDLE;
	}

	if (mDragging)
	{
		mPressX = x;
		mPressY = y;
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
