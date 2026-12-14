#include "views/GameView.h"

#include "guis/GuiImageViewer.h"
#include "guis/GuiMetaDataEd.h"
#include "ImageIO.h"
#include "Settings.h"
#include "resources/ResourceManager.h"
#include "resources/TextureResource.h"
#include <cstdlib>
#include "views/MainTabs.h"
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
#include "Window.h"
#include "renderers/Renderer.h"
#include "resources/Font.h"

#include <algorithm>
#include <cmath>

namespace
{
	// glyphs of the icon font of the app
	const char* GLYPH_PLAY = "\xef\x81\x8b";
	const char* GLYPH_CLOSE = "\xef\x80\x8d";
	const char* GLYPH_EDIT = "\xef\x81\x80";

	// The colors of the folders of the imago theme (the light and the dark stop of each gradient)
	const unsigned int FOLDER_COLORS[][2] = {
		{ 0xFF2626FF, 0xBF1F1FFF }, // vivid red
		{ 0xFF8019FF, 0xC06113FF }, // vivid orange
		{ 0xFCC10DFF, 0xBC900DFF }, // amber yellow
		{ 0x12E45DFF, 0x10AB47FF }, // spring green
		{ 0x0F99FFFF, 0x0D73BFFF }, // azure blue
		{ 0x0F71FFFF, 0x0D56BFFF }, // royal blue
		{ 0x295295FF, 0x224071FF }, // navy blue
		{ 0x7532FEFF, 0x5828BEFF }, // electric violet
		{ 0xD612FFFF, 0xA20FC1FF }, // neon magenta
		{ 0x647684FF, 0x4C5965FF }, // slate gray
		{ 0x435F7CFF, 0x354A5DFF }, // dusk blue
		{ 0xBEC9D4FF, 0x8F969FFF }, // silver
		{ 0xE60DE6FF, 0xAC0DACFF }  // pure magenta
	};
	const char* GLYPH_BOOK = "\xef\x80\xad";

	const unsigned int CLOSE_RED = 0xC62828FF;
	const unsigned int CLOSE_RED_FOCUSED = 0xEF5350FF;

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
}

GameView::GameView(Window* window)
	: GuiComponent(window), mGame(nullptr), mFocus(Focus::Actions), mAction(0), mColorLight(0), mColorDark(0), mThumb(0), mScroll(0), mClockElapsed(0),
	mPressed(false), mDragging(false), mPressX(0), mPressScroll(0)
{
	// before setSize(): the layout it triggers needs them
	mLogo = std::unique_ptr<ImageComponent>(new ImageComponent(window));
	mTitle = std::unique_ptr<TextComponent>(new TextComponent(window));
	mDescription = std::unique_ptr<TextComponent>(new TextComponent(window));
	mResumeText = std::unique_ptr<TextComponent>(new TextComponent(window));
	mCloseText = std::unique_ptr<TextComponent>(new TextComponent(window));
	mEmpty = std::unique_ptr<TextComponent>(new TextComponent(window));
	mEditText = std::unique_ptr<TextComponent>(new TextComponent(window));
	mStatus = std::unique_ptr<StatusCluster>(new StatusCluster(window));

	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());
	reload();
}

// ---------------------------------------------------------------------------------------------
// geometry

Renderer::Rect GameView::galleryRect() const
{
	int h = (int)(mSize.y() * 0.2f);
	int margin = (int)(mSize.x() * 0.04f);
	return Renderer::Rect(margin, (int)(mSize.y() * 0.92f) - h, (int)mSize.x() - 2 * margin, h);
}

Renderer::Rect GameView::resumeRect() const
{
	int h = (int)(mSize.y() * 0.08f);
	int w = (int)std::min(mSize.y() * 0.36f, mSize.x() * 0.3f);
	int margin = (int)(mSize.x() * 0.04f);
	int bottom = galleryRect().y - (int)(mSize.y() * 0.03f);
	if (mThumbs.empty())
		bottom = (int)(mSize.y() * 0.92f);

	return Renderer::Rect(margin + (int)(mSize.x() * 0.015f), bottom - h - (int)(mSize.y() * 0.015f), w, h);
}

// small, beside the resume button, and as high as the half of it
Renderer::Rect GameView::closeRect() const
{
	Renderer::Rect resume = resumeRect();
	int side = (int)(resume.h * 0.62f);
	return Renderer::Rect(resume.x + resume.w + (int)(resume.h * 0.25f), resume.y + (resume.h - side) / 2, side, side);
}

// the same as the close one, at its right
Renderer::Rect GameView::editRect() const
{
	Renderer::Rect close = closeRect();
	return Renderer::Rect(close.x + close.w + (int)(close.w * 0.4f), close.y, close.w, close.h);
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
	mGame = GameSession::runningGame();
	mGameName = GameSession::runningGameName();

	mThumbs.clear();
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

		std::string manual = mGame->getMetadata(MetaDataId::Manual);
		if (!manual.empty() && Utils::FileSystem::exists(manual))
		{
			Thumb thumb;
			thumb.kind = Kind::Manual;
			thumb.path = manual;
			mThumbs.push_back(std::move(thumb));
		}

		for (const std::string& path : source->getFileMedias())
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

	relayout();
}

// Builds the texts and images for the current size
void GameView::relayout()
{
	auto theme = ThemeData::getMenuTheme();
	float W = mSize.x(), H = mSize.y();
	float margin = W * 0.04f;
	float pad = W * 0.015f;
	float top = mainTopInset();
	float leftW = W * 0.55f;
	float rightX = margin + leftW + W * 0.03f;
	float rightW = W - margin - rightX;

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
	mLogo->setMaxSize(leftW - 2 * pad, logoH);

	mTitle->setFont(theme->Title.font);
	mTitle->setText(mGameName);
	mTitle->setHorizontalAlignment(ALIGN_LEFT);
	mTitle->setVerticalAlignment(ALIGN_CENTER);
	mTitle->setPosition(margin + pad, top + pad);
	mTitle->setSize(leftW - 2 * pad, logoH);

	// the description follows what the logo takes
	float descTop = top + pad + logoH + H * 0.02f;
	mDescription->setFont(theme->Text.font);
	mDescription->setText(mGame != nullptr ? mGame->getMetadata(MetaDataId::Desc) : "");
	mDescription->setHorizontalAlignment(ALIGN_LEFT);
	mDescription->setVerticalAlignment(ALIGN_TOP);
	mDescription->setPosition(margin + pad, descTop);
	mDescription->setSize(leftW - 2 * pad, std::max(10.0f, panelBottom - pad - descTop));
	mDescription->setAutoScroll(TextComponent::AutoScrollType::VERTICAL);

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
	float labelH = theme->TextSmall.font->getHeight();
	float valueH = theme->TextSmall.font->getHeight() * 1.2f;
	for (auto& fact : facts)
	{
		if (fact.second.empty())
			continue;

		Fact entry;
		entry.label = std::unique_ptr<TextComponent>(new TextComponent(mWindow));
		entry.label->setFont(theme->TextSmall.font);
		entry.label->setText(Utils::String::toUpper(fact.first));
		entry.label->setPosition(rightX + pad, y);
		entry.label->setSize(rightW - 2 * pad, labelH);

		entry.value = std::unique_ptr<TextComponent>(new TextComponent(mWindow));
		entry.value->setFont(theme->TextSmall.font);
		entry.value->setText(fact.second);
		entry.value->setPosition(rightX + pad, y + labelH);
		entry.value->setSize(rightW - 2 * pad, valueH);

		y += labelH + valueH + H * 0.012f;
		mFacts.push_back(std::move(entry));
	}

	// the buttons
	Renderer::Rect close = closeRect();
	mResumeText->setFont(theme->Text.font);
	mResumeText->setText(std::string(GLYPH_PLAY) + "   " + _("RESUME"));
	mResumeText->setHorizontalAlignment(ALIGN_CENTER);
	mResumeText->setVerticalAlignment(ALIGN_CENTER);
	mResumeText->setPosition((float)resume.x, (float)resume.y);
	mResumeText->setSize((float)resume.w, (float)resume.h);

	mCloseText->setFont(Font::get((int)(close.h * 0.5f), ":/fontawesome-webfont.ttf"));
	mCloseText->setText(GLYPH_CLOSE);
	mCloseText->setHorizontalAlignment(ALIGN_CENTER);
	mCloseText->setVerticalAlignment(ALIGN_CENTER);
	mCloseText->setPosition((float)close.x, (float)close.y);
	mCloseText->setSize((float)close.w, (float)close.h);

	Renderer::Rect edit = editRect();
	mEditText->setFont(Font::get((int)(edit.h * 0.5f), ":/fontawesome-webfont.ttf"));
	mEditText->setText(GLYPH_EDIT);
	mEditText->setHorizontalAlignment(ALIGN_CENTER);
	mEditText->setVerticalAlignment(ALIGN_CENTER);
	mEditText->setPosition((float)edit.x, (float)edit.y);
	mEditText->setSize((float)edit.w, (float)edit.h);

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

	mEmpty->setFont(theme->TextSmall.font);

	clampScroll();
	ensureThumbVisible();
}

// The background is always the same kind: the main image blurred (a tiny copy of it, stretched with
// smoothing) or, when the game has no image, a gradient of a color of the folders of the imago theme.
void GameView::buildBackground()
{
	mBlur.reset();

	int pick = rand() % (int)(sizeof(FOLDER_COLORS) / sizeof(FOLDER_COLORS[0]));
	mColorLight = FOLDER_COLORS[pick][0];
	mColorDark = FOLDER_COLORS[pick][1];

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
	float cover = std::max(mSize.x() / (float)w, mSize.y() / (float)h);
	mBlur->setOrigin(0.5f, 0.5f);
	mBlur->setResize((float)w * cover, (float)h * cover);
	mBlur->setPosition(mSize.x() / 2, mSize.y() / 2);
}

void GameView::onShow()
{
	GuiComponent::onShow();
	mFocus = Focus::Actions;
	mAction = 0;
	reload();
}

void GameView::onSizeChanged()
{
	GuiComponent::onSizeChanged();
	relayout();
}

// ---------------------------------------------------------------------------------------------
// actions

void GameView::resume()
{
	GameSession::resume();
}

void GameView::askClose()
{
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

	case Kind::Manual:
		GuiImageViewer::showPdf(mWindow, thumb.path);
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

	if (config->isMappedLike("left", input) || config->isMappedLike("right", input))
	{
		int d = config->isMappedLike("left", input) ? -1 : 1;

		if (mFocus == Focus::Actions)
			mAction = std::min(std::max(mAction + d, 0), 2);
		else if (!mThumbs.empty())
		{
			mThumb = std::min(std::max(mThumb + d, 0), (int)mThumbs.size() - 1);
			ensureThumbVisible();
		}
		return true;
	}

	if (config->isMappedLike("down", input))
	{
		if (mFocus == Focus::Actions && !mThumbs.empty())
			mFocus = Focus::Gallery;
		return true;
	}

	if (config->isMappedLike("up", input))
	{
		if (mFocus == Focus::Gallery)
			mFocus = Focus::Actions;
		return true;
	}

	if (config->isMappedTo(BUTTON_OK, input))
	{
		if (mFocus == Focus::Gallery)
			openThumb(mThumb);
		else if (mAction == 0)
			resume();
		else if (mAction == 1)
			askClose();
		else
			editMetadata();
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
	else
		prompts.push_back(HelpPrompt(BUTTON_OK, mAction == 0 ? _("RESUME") : (mAction == 1 ? _("CLOSE GAME") : _("EDIT METADATA"))));

	return prompts;
}

void GameView::update(int deltaTime)
{
	GuiComponent::update(deltaTime);
	mDescription->update(deltaTime);
	mStatus->update(deltaTime);

	// another game, or the same one found again after the lists were rebuilt
	mClockElapsed += deltaTime;
	if (mClockElapsed >= 1000)
	{
		mClockElapsed = 0;
		if (GameSession::runningGame() != mGame || GameSession::runningGameName() != mGameName)
			reload();
	}
}

// ---------------------------------------------------------------------------------------------
// drawing

void GameView::renderPanels(const Transform4x4f& trans)
{
	auto theme = ThemeData::getMenuTheme();
	float W = mSize.x(), H = mSize.y();
	float margin = W * 0.04f;
	float top = mainTopInset();
	float leftW = W * 0.55f;
	float rightX = margin + leftW + W * 0.03f;
	float rightW = W - margin - rightX;
	float bottom = resumeRect().y + resumeRect().h + H * 0.02f;

	// the color the menus have behind their text, so the text is as readable as in them
	unsigned int panel = withAlpha(theme->Background.color, 0xB8);

	Renderer::setMatrix(trans);
	Renderer::drawRect(margin, top, leftW, bottom - top, panel);

	if (!mFacts.empty())
	{
		float last = mFacts.back().value->getPosition().y() + mFacts.back().value->getSize().y();
		Renderer::drawRect(rightX, top, rightW, last - top + W * 0.015f, panel);
	}
}

void GameView::renderActions(const Transform4x4f& trans)
{
	Renderer::Rect resume = resumeRect();
	Renderer::Rect close = closeRect();
	bool resumeFocus = mFocus == Focus::Actions && mAction == 0;
	bool closeFocus = mFocus == Focus::Actions && mAction == 1;
	float line = std::max(2.0f, mSize.y() * 0.004f);

	// the one that matters most: filled with the color of the selection
	Renderer::setMatrix(trans);
	Renderer::drawRect((float)resume.x, (float)resume.y, (float)resume.w, (float)resume.h, menuSelectionColor());
	if (resumeFocus)
	{
		unsigned int outline = menuSelectionTextColor();
		float o = line * 1.5f;
		Renderer::drawRect(resume.x - o, resume.y - o, resume.w + 2 * o, o, outline);
		Renderer::drawRect(resume.x - o, (float)resume.y + resume.h, resume.w + 2 * o, o, outline);
		Renderer::drawRect(resume.x - o, (float)resume.y, o, (float)resume.h, outline);
		Renderer::drawRect((float)resume.x + resume.w, (float)resume.y, o, (float)resume.h, outline);
	}

	mResumeText->setColor(menuSelectionTextColor());
	mResumeText->render(trans);

	Renderer::setMatrix(trans);
	Renderer::drawRect((float)close.x, (float)close.y, (float)close.w, (float)close.h, closeFocus ? CLOSE_RED_FOCUSED : CLOSE_RED);
	if (closeFocus)
	{
		float o = line * 1.5f;
		Renderer::drawRect(close.x - o, close.y - o, close.w + 2 * o, o, 0xFFFFFFFF);
		Renderer::drawRect(close.x - o, (float)close.y + close.h, close.w + 2 * o, o, 0xFFFFFFFF);
		Renderer::drawRect(close.x - o, (float)close.y, o, (float)close.h, 0xFFFFFFFF);
		Renderer::drawRect((float)close.x + close.w, (float)close.y, o, (float)close.h, 0xFFFFFFFF);
	}

	mCloseText->setColor(0xFFFFFFFF);
	mCloseText->render(trans);

	// edit the metadata: like the close one but with the color of the selection
	Renderer::Rect edit = editRect();
	bool editFocus = mFocus == Focus::Actions && mAction == 2;
	Renderer::setMatrix(trans);
	Renderer::drawRect((float)edit.x, (float)edit.y, (float)edit.w, (float)edit.h, withAlpha(menuSelectionColor(), editFocus ? 0xFF : 0xA0));
	if (editFocus)
	{
		float o = line * 1.5f;
		unsigned int outline = menuSelectionTextColor();
		Renderer::drawRect(edit.x - o, edit.y - o, edit.w + 2 * o, o, outline);
		Renderer::drawRect(edit.x - o, (float)edit.y + edit.h, edit.w + 2 * o, o, outline);
		Renderer::drawRect(edit.x - o, (float)edit.y, o, (float)edit.h, outline);
		Renderer::drawRect((float)edit.x + edit.w, (float)edit.y, o, (float)edit.h, outline);
	}

	mEditText->setColor(menuSelectionTextColor());
	mEditText->render(trans);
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

	Renderer::pushClipRect(Renderer::Rect(gallery.x, gallery.y, gallery.w, gallery.h));

	for (int i = 0; i < (int)mThumbs.size(); i++)
	{
		float x = gallery.x + i * step - mScroll;
		float y = gallery.y + (gallery.h - boxH) / 2;

		if (x + boxW < gallery.x || x > gallery.x + gallery.w)
			continue;

		Thumb& thumb = mThumbs[i];
		bool selected = mFocus == Focus::Gallery && i == mThumb;

		Renderer::setMatrix(trans);
		if (selected)
			Renderer::drawRect(x - line, y - line, boxW + 2 * line, boxH + 2 * line, menuSelectionColor());
		Renderer::drawRect(x, y, boxW, boxH, withAlpha(theme->Background.color, 0xC8));

		if (thumb.image)
		{
			thumb.image->setPosition(x + boxW / 2, y + boxH / 2);
			thumb.image->render(trans);
		}

		// a video and a manual say what they are over their picture
		if (thumb.kind != Kind::Image)
		{
			Renderer::setMatrix(trans);
			float badge = boxH * 0.42f;
			Renderer::drawRect(x + (boxW - badge) / 2, y + (boxH - badge) / 2, badge, badge, 0x000000A0);

			TextComponent glyph(mWindow);
			glyph.setFont(Font::get((int)(badge * 0.55f), ":/fontawesome-webfont.ttf"));
			glyph.setText(thumb.kind == Kind::Video ? GLYPH_PLAY : GLYPH_BOOK);
			glyph.setColor(0xFFFFFFFF);
			glyph.setHorizontalAlignment(ALIGN_CENTER);
			glyph.setVerticalAlignment(ALIGN_CENTER);
			glyph.setPosition(x + (boxW - badge) / 2, y + (boxH - badge) / 2);
			glyph.setSize(badge, badge);
			glyph.render(trans);

			TextComponent label(mWindow);
			label.setFont(theme->TextSmall.font);
			label.setText(thumb.kind == Kind::Video ? _("VIDEO") : _("MANUAL"));
			label.setColor(0xFFFFFFFF);
			label.setHorizontalAlignment(ALIGN_CENTER);
			label.setPosition(x, y + boxH - theme->TextSmall.font->getHeight() * 1.2f);
			label.setSize(boxW, theme->TextSmall.font->getHeight());
			Renderer::setMatrix(trans);
			Renderer::drawRect(x, y + boxH - theme->TextSmall.font->getHeight() * 1.3f, boxW, theme->TextSmall.font->getHeight() * 1.3f, 0x000000A0);
			label.render(trans);
		}
	}

	Renderer::popClipRect();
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
		Renderer::drawRect(0.0f, 0.0f, mSize.x(), mSize.y(), mColorLight, mColorDark);
	}

	renderPanels(trans);

	// by weight: the logo (or the title), the description, then the data
	if (mLogo->hasImage())
		mLogo->render(trans);
	else
	{
		mTitle->setColor(theme->Title.color);
		mTitle->render(trans);
	}

	mDescription->setColor(theme->Text.color);
	mDescription->render(trans);

	for (Fact& fact : mFacts)
	{
		fact.label->setColor(withAlpha(theme->TextSmall.color, 0xA0));
		fact.value->setColor(theme->Text.color);
		fact.label->render(trans);
		fact.value->render(trans);
	}

	renderActions(trans);
	renderGallery(trans);
	mStatus->render(trans);
}

// ---------------------------------------------------------------------------------------------
// touch and mouse

bool GameView::onMouseClick(int button, bool pressed, int x, int y)
{
	if (button != 1)
		return false;

	if (pressed)
	{
		mPressed = true;
		mDragging = false;
		mPressX = x;
		mPressScroll = mScroll;
		mWindow->setMouseCapture(this);
		return true;
	}

	if (!mPressed)
		return false;

	mWindow->releaseMouseCapture();
	mPressed = false;

	if (!mDragging)
	{
		Renderer::Rect rResume = resumeRect();
		Renderer::Rect rClose = closeRect();
		Renderer::Rect rEdit = editRect();

		if (x >= rResume.x && x < rResume.x + rResume.w && y >= rResume.y && y < rResume.y + rResume.h)
		{
			mFocus = Focus::Actions;
			mAction = 0;
			resume();
		}
		else if (x >= rClose.x && x < rClose.x + rClose.w && y >= rClose.y && y < rClose.y + rClose.h)
		{
			mFocus = Focus::Actions;
			mAction = 1;
			askClose();
		}
		else if (x >= rEdit.x && x < rEdit.x + rEdit.w && y >= rEdit.y && y < rEdit.y + rEdit.h)
		{
			mFocus = Focus::Actions;
			mAction = 2;
			editMetadata();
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
	return true;
}

void GameView::onMouseMove(int x, int /*y*/)
{
	if (!mPressed)
		return;

	if (!mDragging && std::fabs((float)(x - mPressX)) > std::max(8.0f, mSize.y() * 0.015f))
		mDragging = true;

	if (mDragging)
	{
		mScroll = mPressScroll - (float)(x - mPressX);
		clampScroll();
	}
}

bool GameView::onMouseWheel(int delta)
{
	mScroll -= delta * thumbWidth() * 0.5f;
	clampScroll();
	return true;
}
