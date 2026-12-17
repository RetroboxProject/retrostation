#include "guis/GuiGridPicker.h"

#include <algorithm>

#include "ThemeData.h"
#include "renderers/Renderer.h"
#include "utils/StringUtil.h"
#include "views/MainTabs.h"

GuiGridPicker::GuiGridPicker(Window* window, const std::string& title, const std::string& subtitle)
	: GuiComponent(window), mDetails(window), mBox(window, ":/frame.png"), mTitle(window), mSubtitle(window)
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
}

void GuiGridPicker::layoutGrid(float gap, float aspect)
{
	// Vertical space: title, subtitle and details around the grid
	const float margin = mSize.y() * 0.03f;
	const float headerHeight = mTitle.getFont()->getLetterHeight() * 1.6f + mSubtitle.getFont()->getLetterHeight() * 1.6f;
	const float footerHeight = mDetails.getFont()->getLetterHeight() * 2.2f;

	const float gridX = margin * 2;
	const float gridY = margin + headerHeight;
	const float gridW = mSize.x() - gridX * 2;
	const float gridH = mSize.y() - gridY - footerHeight - margin;

	float cellW = (gridW - gap * (mColumns - 1)) / mColumns;
	float cellH = (gridH - gap * (mRows - 1)) / mRows;

	// With a shape: the largest cell with it that fits, and the grid centred in its area
	if (aspect > 0.0f)
	{
		cellW = std::min(cellW, cellH * aspect);
		cellH = cellW / aspect;
	}

	const float usedW = cellW * mColumns + gap * (mColumns - 1);
	const float usedH = cellH * mRows + gap * (mRows - 1);
	const float originX = gridX + (gridW - usedW) / 2;
	const float originY = gridY + (gridH - usedH) / 2;

	mRects.clear();
	for (int row = 0; row < mRows; row++)
		for (int col = 0; col < mColumns; col++)
			mRects.push_back(Vector4f(originX + col * (cellW + gap), originY + row * (cellH + gap), cellW, cellH));

	mBox.fitTo(mSize, Vector3f::Zero(), Vector2f(-32, -32));

	mTitle.setPosition(0, margin);
	mTitle.setSize(mSize.x(), mTitle.getFont()->getLetterHeight() * 1.6f);

	mSubtitle.setPosition(0, margin + mTitle.getSize().y());
	mSubtitle.setSize(mSize.x(), mSubtitle.getFont()->getLetterHeight() * 1.6f);

	mDetails.setPosition(0, mSize.y() - footerHeight - margin * 0.5f);
	mDetails.setSize(mSize.x(), footerHeight);
}

int GuiGridPicker::pageCount() const
{
	return std::max(1, (itemCount() + perPage() - 1) / perPage());
}

int GuiGridPicker::cellsInPage() const
{
	return std::max(0, std::min(perPage(), itemCount() - mPage * perPage()));
}

void GuiGridPicker::showPage()
{
	const int count = cellsInPage();
	buildCells(count);
	mCursor = std::min(mCursor, std::max(0, count - 1));
	cursorChanged();
}

void GuiGridPicker::goTo(int item)
{
	if (item < 0 || item >= itemCount())
		return;

	mPage = item / perPage();
	mCursor = item % perPage();
}

void GuiGridPicker::moveCursor(int dx, int dy)
{
	const int count = cellsInPage();
	if (count == 0)
		return;

	int col = mCursor % mColumns + dx;
	int row = mCursor / mColumns + dy;

	// Off the side: the neighbouring row; off the top or the bottom: the neighbouring page
	if (col < 0) { col = mColumns - 1; row--; }
	else if (col >= mColumns) { col = 0; row++; }

	if (row < 0)
	{
		if (mPage > 0)
		{
			mPage--;
			mCursor = (mRows - 1) * mColumns + col;
			showPage();
		}
		return;
	}

	const int target = row * mColumns + col;
	if (target >= count)
	{
		if (row >= mRows && mPage + 1 < pageCount())
		{
			mPage++;
			mCursor = col;
			showPage();
		}
		else if (row < mRows) // short last row: stop on its last cell
		{
			mCursor = count - 1;
			cursorChanged();
		}

		return;
	}

	mCursor = target;
	cursorChanged();
}

void GuiGridPicker::changePage(int delta)
{
	const int page = mPage + delta;
	if (page < 0 || page >= pageCount())
		return;

	mPage = page;
	mCursor = 0;
	showPage();
}

int GuiGridPicker::cellAt(int x, int y) const
{
	const float lx = x - getPosition().x(), ly = y - getPosition().y();
	for (int i = 0; i < cellsInPage(); i++)
	{
		const Vector4f& rect = mRects[i];
		if (lx >= rect.x() && lx < rect.x() + rect.z() && ly >= rect.y() && ly < rect.y() + rect.w())
			return i;
	}

	return -1;
}

bool GuiGridPicker::input(InputConfig* config, Input input)
{
	if (mFinished)
		return true;

	if (input.value != 0)
	{
		if (config->isMappedTo(BUTTON_OK, input) && itemCount() > 0)
		{
			activate();
			return true;
		}

		if (config->isMappedTo(BUTTON_BACK, input))
		{
			cancel();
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
bool GuiGridPicker::onMouseClick(int button, bool pressed, int x, int y)
{
	if (button != 1 || mFinished)
		return false;

	if (!pressed)
		return true;

	const int cell = cellAt(x, y);
	if (cell < 0)
		return true;

	if (cell == mCursor)
		activate();
	else
	{
		mCursor = cell;
		cursorChanged();
	}

	return true;
}

bool GuiGridPicker::onMouseWheel(int delta)
{
	changePage(delta < 0 ? 1 : -1);
	return true;
}

// The result is reported from update(), once the popup is out of the input handling: the callback opens the next screen
void GuiGridPicker::update(int deltaTime)
{
	GuiComponent::update(deltaTime);

	if (mFinished)
		report();
}

void GuiGridPicker::render(const Transform4x4f& parentTrans)
{
	Transform4x4f trans = parentTrans * getTransform();
	renderChildren(trans);

	auto theme = ThemeData::getMenuTheme();

	// Each picture on a cell of its own, all the same; the cursor is the outline of the cell
	for (int i = 0; i < cellsInPage(); i++)
	{
		const Vector4f& rect = mRects[i];
		const bool selected = i == mCursor;

		Renderer::setMatrix(trans);
		drawPanel(rect.x(), rect.y(), rect.z(), rect.w(), selected ? 0xFFFFFF30 : 0xFFFFFF14, uiRadius());

		renderCell(trans, i, rect);

		if (selected)
		{
			Renderer::setMatrix(trans);
			drawOutline(rect.x(), rect.y(), rect.z(), rect.w(), theme->Text.color);
		}
	}
}
