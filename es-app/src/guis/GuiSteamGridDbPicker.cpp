#include "guis/GuiSteamGridDbPicker.h"

#include <algorithm>

#include "LocaleES.h"
#include "ThemeData.h"
#include "renderers/Renderer.h"
#include "views/MainTabs.h"
#include "utils/StringUtil.h"

namespace
{
	const float TILE_GAP = 10.0f;
	const double IMAGE_CACHE_SECONDS = 120.0;
}

GuiSteamGridDbPicker::GuiSteamGridDbPicker(Window* window, const std::string& title, const std::string& subtitle,
	SteamGridDB::AssetKind kind, const std::vector<SteamGridDB::Asset>& assets, const DoneFunc& onDone)
	: GuiComponent(window), mKind(kind), mAssets(assets), mOnDone(onDone),
	  mColumns(4), mRows(2), mTileAspect(2.0f / 3.0f), mPage(0), mCursor(0),
	  mBox(window, ":/frame.png"),
	  mTitle(window), mSubtitle(window), mDetails(window),
	  mResult(Result::Cancelled), mFinished(false)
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

	computeLayout();
	loadPage();
}

// Shape of the previews: covers are portrait, icons square and logos wide
void GuiSteamGridDbPicker::computeLayout()
{
	switch (mKind)
	{
	case SteamGridDB::AssetKind::Grid:
		mColumns = 4; mRows = 2; mTileAspect = 2.0f / 3.0f;
		break;
	case SteamGridDB::AssetKind::Hero:
		mColumns = 2; mRows = 4; mTileAspect = 3.1f;
		break;
	case SteamGridDB::AssetKind::Icon:
		mColumns = 6; mRows = 3; mTileAspect = 1.0f;
		break;
	case SteamGridDB::AssetKind::Logo:
		mColumns = 3; mRows = 4; mTileAspect = 2.0f;
		break;
	}

	// Vertical space: title, subtitle and details around the grid
	const float margin = mSize.y() * 0.03f;
	const float headerHeight = mTitle.getFont()->getLetterHeight() * 1.6f + mSubtitle.getFont()->getLetterHeight() * 1.6f;
	const float footerHeight = mDetails.getFont()->getLetterHeight() * 2.2f;

	const float gridX = margin * 2;
	const float gridY = margin + headerHeight;
	const float gridW = mSize.x() - gridX * 2;
	const float gridH = mSize.y() - gridY - footerHeight - margin;

	// Largest tile with the right aspect that fits the cell
	const float cellW = (gridW - TILE_GAP * (mColumns - 1)) / mColumns;
	const float cellH = (gridH - TILE_GAP * (mRows - 1)) / mRows;
	float tileW = std::min(cellW, cellH * mTileAspect);
	float tileH = tileW / mTileAspect;

	// The grid is centered in its area
	const float usedW = tileW * mColumns + TILE_GAP * (mColumns - 1);
	const float usedH = tileH * mRows + TILE_GAP * (mRows - 1);
	const float originX = gridX + (gridW - usedW) / 2;
	const float originY = gridY + (gridH - usedH) / 2;

	mTileRects.clear();
	for (int row = 0; row < mRows; row++)
		for (int col = 0; col < mColumns; col++)
			mTileRects.push_back(Vector4f(originX + col * (tileW + TILE_GAP), originY + row * (tileH + TILE_GAP), tileW, tileH));

	mBox.fitTo(mSize, Vector3f::Zero(), Vector2f(-32, -32));

	mTitle.setPosition(0, margin);
	mTitle.setSize(mSize.x(), mTitle.getFont()->getLetterHeight() * 1.6f);

	mSubtitle.setPosition(0, margin + mTitle.getSize().y());
	mSubtitle.setSize(mSize.x(), mSubtitle.getFont()->getLetterHeight() * 1.6f);

	mDetails.setPosition(0, mSize.y() - footerHeight - margin * 0.5f);
	mDetails.setSize(mSize.x(), footerHeight);
}

int GuiSteamGridDbPicker::pageCount() const
{
	const int perPage = mColumns * mRows;
	return std::max(1, ((int) mAssets.size() + perPage - 1) / perPage);
}

int GuiSteamGridDbPicker::tilesInPage() const
{
	const int perPage = mColumns * mRows;
	return std::min(perPage, (int) mAssets.size() - mPage * perPage);
}

void GuiSteamGridDbPicker::loadPage()
{
	mTiles.clear();

	const int count = tilesInPage();
	for (int i = 0; i < count; i++)
	{
		const auto& asset = mAssets[mPage * mColumns * mRows + i];
		const Vector4f& rect = mTileRects[i];

		auto image = std::make_shared<WebImageComponent>(mWindow, IMAGE_CACHE_SECONDS);
		image->setIsLinear(true);
		image->setAllowFading(false);
		image->setOrigin(0.5f, 0.5f);
		image->setPosition(rect.x() + rect.z() / 2, rect.y() + rect.w() / 2);
		image->setMaxSize(rect.z() - 2 * uiLine() - 6, rect.w() - 2 * uiLine() - 6);
		image->setImage(asset.thumbUrl.empty() ? asset.url : asset.thumbUrl);

		mTiles.push_back(image);
	}

	mCursor = std::min(mCursor, std::max(0, count - 1));
	updateDetails();
}

void GuiSteamGridDbPicker::updateDetails()
{
	if (mAssets.empty())
	{
		mDetails.setText("");
		return;
	}

	const auto& asset = mAssets[selectedAssetIndex()];

	std::string text = std::to_string(asset.width) + "x" + std::to_string(asset.height);

	if (!asset.author.empty())
		text += "   -   " + Utils::String::toUpper(asset.author);

	text += "   -   " + std::string(asset.score >= 0 ? "+" : "") + std::to_string(asset.score);
	text += "   -   " + _("PAGE") + " " + std::to_string(mPage + 1) + "/" + std::to_string(pageCount());

	mDetails.setText(text);
}

void GuiSteamGridDbPicker::moveCursor(int dx, int dy)
{
	const int count = tilesInPage();
	if (count == 0)
		return;

	int col = mCursor % mColumns;
	int row = mCursor / mColumns;

	col += dx;
	row += dy;

	// Walking off the grid sideways wraps to the neighbour row; off the top or bottom changes page
	if (col < 0)
	{
		col = mColumns - 1;
		row--;
	}
	else if (col >= mColumns)
	{
		col = 0;
		row++;
	}

	if (row < 0)
	{
		if (mPage > 0)
		{
			mPage--;
			mCursor = (mRows - 1) * mColumns + std::max(0, col);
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
			mCursor = std::max(0, col);
			loadPage();
		}
		else if (row < mRows)
		{
			// Short last row: stop on its last tile
			mCursor = count - 1;
			updateDetails();
		}

		return;
	}

	mCursor = target;
	updateDetails();
}

void GuiSteamGridDbPicker::changePage(int delta)
{
	const int page = mPage + delta;
	if (page < 0 || page >= pageCount())
		return;

	mPage = page;
	mCursor = 0;
	loadPage();
}

void GuiSteamGridDbPicker::finish(Result result)
{
	if (mFinished)
		return;

	mFinished = true;
	mResult = result;
}

bool GuiSteamGridDbPicker::input(InputConfig* config, Input input)
{
	if (mFinished)
		return true;

	if (input.value != 0)
	{
		if (config->isMappedTo(BUTTON_OK, input) && !mAssets.empty())
		{
			finish(Result::Picked);
			return true;
		}

		if (config->isMappedTo(BUTTON_BACK, input))
		{
			finish(Result::Cancelled);
			return true;
		}

		if (config->isMappedTo("x", input))
		{
			finish(Result::Skipped);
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

// The result is reported from update(), once the popup is out of the input handling: the callback opens the next screen
void GuiSteamGridDbPicker::update(int deltaTime)
{
	GuiComponent::update(deltaTime);

	for (auto& tile : mTiles)
		tile->update(deltaTime);

	if (!mFinished)
		return;

	auto onDone = mOnDone;
	const Result result = mResult;

	SteamGridDB::Asset picked;
	if (result == Result::Picked)
		picked = mAssets[selectedAssetIndex()];

	delete this;

	if (onDone != nullptr)
		onDone(result, picked);
}

// A tap on a picture selects it; a tap on the selected one chooses it
bool GuiSteamGridDbPicker::onMouseClick(int button, bool pressed, int x, int y)
{
	if (button != 1 || mFinished)
		return false;

	if (!pressed)
		return true;

	const int tile = tileAt(x, y);
	if (tile < 0)
		return true;

	if (tile == mCursor)
		finish(Result::Picked);
	else
	{
		mCursor = tile;
		updateDetails();
	}

	return true;
}

bool GuiSteamGridDbPicker::onMouseWheel(int delta)
{
	changePage(delta < 0 ? 1 : -1);
	return true;
}

int GuiSteamGridDbPicker::tileAt(int x, int y) const
{
	const float lx = x - getPosition().x(), ly = y - getPosition().y();
	for (size_t i = 0; i < mTiles.size(); i++)
	{
		const Vector4f& rect = mTileRects[i];
		if (lx >= rect.x() && lx < rect.x() + rect.z() && ly >= rect.y() && ly < rect.y() + rect.w())
			return (int)i;
	}

	return -1;
}

void GuiSteamGridDbPicker::render(const Transform4x4f& parentTrans)
{
	Transform4x4f trans = parentTrans * getTransform();
	renderChildren(trans);

	auto theme = ThemeData::getMenuTheme();

	for (size_t i = 0; i < mTiles.size(); i++)
	{
		// each picture on a cell of its own, all the same; the cursor is the outline of the cell
		const Vector4f& rect = mTileRects[i];
		const bool selected = (int) i == mCursor;

		Renderer::setMatrix(trans);
		drawPanel(rect.x(), rect.y(), rect.z(), rect.w(), selected ? 0xFFFFFF30 : 0xFFFFFF14, uiRadius());

		mTiles[i]->render(trans);

		if (selected)
		{
			Renderer::setMatrix(trans);
			drawOutline(rect.x(), rect.y(), rect.z(), rect.w(), theme->Text.color);
		}
	}
}

std::vector<HelpPrompt> GuiSteamGridDbPicker::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;
	prompts.push_back(HelpPrompt("up/down/left/right", _("CHOOSE")));
	prompts.push_back(HelpPrompt("l", _("PREVIOUS PAGE")));
	prompts.push_back(HelpPrompt("r", _("NEXT PAGE")));
	prompts.push_back(HelpPrompt(BUTTON_OK, _("SELECT")));
	prompts.push_back(HelpPrompt("x", _("SKIP")));
	prompts.push_back(HelpPrompt(BUTTON_BACK, _("CANCEL")));
	return prompts;
}
