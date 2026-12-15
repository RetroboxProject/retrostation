#include "guis/GuiTileArtPicker.h"

#include <algorithm>

#include "LocaleES.h"
#include "ThemeData.h"
#include "renderers/Renderer.h"
#include "utils/StringUtil.h"
#include "views/MainTabs.h"

namespace
{
	const float GAP = 12.0f;
}

GuiTileArtPicker::GuiTileArtPicker(Window* window, const std::string& title, const std::string& subtitle, const std::vector<Entry>& entries, int current, const DoneFunc& onDone)
	: GuiComponent(window), mEntries(entries), mOnDone(onDone), mBox(window, ":/frame.png"), mTitle(window), mSubtitle(window), mDetails(window)
{
	auto theme = ThemeData::getMenuTheme();

	mBox.setImagePath(theme->Background.path);
	mBox.setEdgeColor(theme->Background.color);
	mBox.setCenterColor(theme->Background.centerColor);
	mBox.setCornerSize(theme->Background.cornerSize);
	mBox.setPostProcessShader(theme->Background.menuShader);
	addChild(&mBox);

	mTitle.setFont(theme->Text.font);
	mTitle.setColor(theme->Text.color);
	mTitle.setHorizontalAlignment(ALIGN_CENTER);
	mTitle.setText(Utils::String::toUpper(title));
	addChild(&mTitle);

	mSubtitle.setFont(theme->TextSmall.font);
	mSubtitle.setColor(theme->TextSmall.color);
	mSubtitle.setHorizontalAlignment(ALIGN_CENTER);
	mSubtitle.setText(Utils::String::toUpper(subtitle));
	addChild(&mSubtitle);

	mDetails.setFont(theme->TextSmall.font);
	mDetails.setColor(theme->TextSmall.color);
	mDetails.setHorizontalAlignment(ALIGN_CENTER);
	addChild(&mDetails);

	if (Renderer::ScreenSettings::fullScreenMenus())
		setSize(Renderer::getScreenWidth(), Renderer::getScreenHeight());
	else
		setSize(Renderer::getScreenWidth() * 0.90f, Renderer::getScreenHeight() * 0.90f);

	setPosition((Renderer::getScreenWidth() - mSize.x()) / 2, (Renderer::getScreenHeight() - mSize.y()) / 2);

	layout();

	// the cursor starts on the picture the tile has
	if (current >= 0 && current < (int)mEntries.size())
	{
		mPage = current / perPage();
		mCursor = current % perPage();
	}

	loadPage();
}

void GuiTileArtPicker::layout()
{
	const float margin = mSize.y() * 0.03f;
	const float headerHeight = mTitle.getFont()->getLetterHeight() * 1.6f + mSubtitle.getFont()->getLetterHeight() * 1.6f;
	const float footerHeight = mDetails.getFont()->getLetterHeight() * 2.2f;

	const float gridX = margin * 2;
	const float gridY = margin + headerHeight;
	const float gridW = mSize.x() - gridX * 2;
	const float gridH = mSize.y() - gridY - footerHeight - margin;

	const float cellW = (gridW - GAP * (mColumns - 1)) / mColumns;
	const float cellH = (gridH - GAP * (mRows - 1)) / mRows;

	mRects.clear();
	for (int row = 0; row < mRows; row++)
		for (int col = 0; col < mColumns; col++)
			mRects.push_back(Vector4f(gridX + col * (cellW + GAP), gridY + row * (cellH + GAP), cellW, cellH));

	mBox.fitTo(mSize, Vector3f::Zero(), Vector2f(-32, -32));

	mTitle.setPosition(0, margin);
	mTitle.setSize(mSize.x(), mTitle.getFont()->getLetterHeight() * 1.6f);

	mSubtitle.setPosition(0, margin + mTitle.getSize().y());
	mSubtitle.setSize(mSize.x(), mSubtitle.getFont()->getLetterHeight() * 1.6f);

	mDetails.setPosition(0, mSize.y() - footerHeight - margin * 0.5f);
	mDetails.setSize(mSize.x(), footerHeight);
}

int GuiTileArtPicker::pageCount() const
{
	return std::max(1, ((int)mEntries.size() + perPage() - 1) / perPage());
}

int GuiTileArtPicker::tilesInPage() const
{
	return std::max(0, std::min(perPage(), (int)mEntries.size() - mPage * perPage()));
}

void GuiTileArtPicker::loadPage()
{
	mImages.clear();
	mLabels.clear();

	auto theme = ThemeData::getMenuTheme();
	const int count = tilesInPage();

	for (int i = 0; i < count; i++)
	{
		const Entry& entry = mEntries[mPage * perPage() + i];
		const Vector4f& rect = mRects[i];

		auto image = std::make_shared<ImageComponent>(mWindow);
		image->setOrigin(0.5f, 0.5f);
		image->setIsLinear(true);
		image->setAllowFading(false);

		const float labelH = theme->TextSmall.font->getHeight() * 1.3f;
		image->setPosition(rect.x() + rect.z() / 2, rect.y() + (rect.w() - labelH) / 2);
		image->setMaxSize(rect.z() - 16, rect.w() - labelH - 12);
		if (!entry.preview.empty())
			image->setImage(entry.preview);
		mImages.push_back(image);

		auto label = std::make_shared<TextComponent>(mWindow);
		label->setFont(theme->TextSmall.font);
		label->setColor(theme->Text.color);
		label->setHorizontalAlignment(ALIGN_CENTER);
		label->setVerticalAlignment(ALIGN_CENTER);
		label->setPosition(rect.x(), rect.y() + rect.w() - labelH - 2);
		label->setSize(rect.z(), labelH);
		label->setText(entry.label);
		mLabels.push_back(label);
	}

	mCursor = std::min(mCursor, std::max(0, count - 1));

	mDetails.setText(_("PAGE") + " " + std::to_string(mPage + 1) + "/" + std::to_string(pageCount()));
}

void GuiTileArtPicker::moveCursor(int dx, int dy)
{
	const int count = tilesInPage();
	if (count == 0)
		return;

	int col = mCursor % mColumns + dx;
	int row = mCursor / mColumns + dy;

	// off the side: the neighbouring row; off the top or the bottom: the neighbouring page
	if (col < 0) { col = mColumns - 1; row--; }
	else if (col >= mColumns) { col = 0; row++; }

	if (row < 0)
	{
		if (mPage > 0)
		{
			mPage--;
			mCursor = (mRows - 1) * mColumns + col;
			loadPage();
		}
		return;
	}

	int target = row * mColumns + col;
	if (target >= count)
	{
		if (row >= mRows && mPage + 1 < pageCount())
		{
			mPage++;
			mCursor = col;
			loadPage();
		}
		else if (row < mRows)
			mCursor = count - 1;

		return;
	}

	mCursor = target;
}

void GuiTileArtPicker::changePage(int delta)
{
	const int page = mPage + delta;
	if (page < 0 || page >= pageCount())
		return;

	mPage = page;
	mCursor = 0;
	loadPage();
}

void GuiTileArtPicker::finish(Result result)
{
	if (mFinished)
		return;

	mFinished = true;
	mResult = result;
}

bool GuiTileArtPicker::input(InputConfig* config, Input input)
{
	if (mFinished)
		return true;

	if (input.value != 0)
	{
		if (config->isMappedTo(BUTTON_OK, input) && !mEntries.empty())
		{
			finish(mEntries[entryIndex()].scrape ? Result::Scrape : Result::Picked);
			return true;
		}

		if (config->isMappedTo(BUTTON_BACK, input))
		{
			finish(Result::Cancelled);
			return true;
		}

		if (config->isMappedLike("left", input)) { moveCursor(-1, 0); return true; }
		if (config->isMappedLike("right", input)) { moveCursor(1, 0); return true; }
		if (config->isMappedLike("up", input)) { moveCursor(0, -1); return true; }
		if (config->isMappedLike("down", input)) { moveCursor(0, 1); return true; }
		if (config->isMappedLike("pageup", input)) { changePage(-1); return true; }
		if (config->isMappedLike("pagedown", input)) { changePage(1); return true; }
	}

	return GuiComponent::input(config, input);
}

// A tap on a picture selects it; a tap on the selected one chooses it
bool GuiTileArtPicker::onMouseClick(int button, bool pressed, int x, int y)
{
	if (button != 1 || mFinished)
		return false;

	if (!pressed)
		return true;

	const float lx = x - getPosition().x(), ly = y - getPosition().y();
	for (int i = 0; i < tilesInPage(); i++)
	{
		const Vector4f& rect = mRects[i];
		if (lx < rect.x() || lx >= rect.x() + rect.z() || ly < rect.y() || ly >= rect.y() + rect.w())
			continue;

		if (i == mCursor)
			finish(mEntries[entryIndex()].scrape ? Result::Scrape : Result::Picked);
		else
			mCursor = i;

		break;
	}

	return true;
}

bool GuiTileArtPicker::onMouseWheel(int delta)
{
	changePage(delta < 0 ? 1 : -1);
	return true;
}

// The result is reported from update(), out of the input handling: the callback opens the next screen
void GuiTileArtPicker::update(int deltaTime)
{
	GuiComponent::update(deltaTime);

	if (!mFinished)
		return;

	auto onDone = mOnDone;
	const Result result = mResult;
	const int index = mEntries.empty() ? -1 : entryIndex();

	delete this;

	if (onDone != nullptr)
		onDone(result, index);
}

void GuiTileArtPicker::render(const Transform4x4f& parentTrans)
{
	Transform4x4f trans = parentTrans * getTransform();
	renderChildren(trans);

	auto theme = ThemeData::getMenuTheme();

	for (size_t i = 0; i < mImages.size(); i++)
	{
		const Vector4f& rect = mRects[i];
		const bool selected = (int)i == mCursor;

		Renderer::setMatrix(trans);
		drawPanel(rect.x(), rect.y(), rect.z(), rect.w(), selected ? 0xFFFFFF30 : 0xFFFFFF14, rect.w() * 0.06f);

		if (mEntries[mPage * perPage() + i].scrape)
		{
			// the last option: a plus sign where a picture would be
			Renderer::setMatrix(trans);
			const float side = std::min(rect.z(), rect.w()) * 0.3f;
			const float cx = rect.x() + rect.z() / 2, cy = rect.y() + rect.w() * 0.4f, t = side * 0.14f;
			Renderer::drawRect(cx - side / 2, cy - t / 2, side, t, theme->Text.color);
			Renderer::drawRect(cx - t / 2, cy - side / 2, t, side, theme->Text.color);
		}
		else
			mImages[i]->render(trans);

		mLabels[i]->render(trans);

		if (selected)
		{
			const float line = std::max(3.0f, mSize.y() * 0.005f);
			Renderer::setMatrix(trans);
			Renderer::drawSolidRectangle(rect.x() - line, rect.y() - line, rect.z() + 2 * line, rect.w() + 2 * line, 0x00000000, theme->Text.color, line, rect.w() * 0.06f + line);
		}
	}
}

std::vector<HelpPrompt> GuiTileArtPicker::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;
	prompts.push_back(HelpPrompt("up/down/left/right", _("CHOOSE")));
	prompts.push_back(HelpPrompt("l", _("PREVIOUS PAGE")));
	prompts.push_back(HelpPrompt("r", _("NEXT PAGE")));
	prompts.push_back(HelpPrompt(BUTTON_OK, _("SELECT")));
	prompts.push_back(HelpPrompt(BUTTON_BACK, _("CANCEL")));
	return prompts;
}
