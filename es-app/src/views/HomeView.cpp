#include "views/HomeView.h"

#include "views/ViewController.h"
#include "views/MainTabs.h"
#include "FileData.h"
#include "SystemData.h"
#include "Settings.h"
#include "InputConfig.h"
#include "LocaleES.h"
#include "ThemeData.h"
#include "Window.h"
#include "renderers/Renderer.h"
#include "resources/Font.h"

#include <algorithm>
#include <cmath>

const std::vector<std::string>& HomeView::appSystems()
{
	static const std::vector<std::string> systems = { "apps", "linuxapps" };
	return systems;
}

HomeView::HomeView(Window* window)
	: GuiComponent(window), mSelected(0), mList(Settings::getInstance()->getBool("HomeAppsList")), mScroll(0), mPressed(false), mDragging(false), mPressX(0), mPressY(0), mPressScroll(0)
{
	// before setSize(): the layout it triggers needs it
	mEmpty = std::unique_ptr<TextComponent>(new TextComponent(window));
	mEmpty->setText(_("NO APPS"));
	mEmpty->setHorizontalAlignment(ALIGN_CENTER);

	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());

	reload();
}

// The area the apps are drawn in: under the tab bar, over the help bar
Renderer::Rect HomeView::viewport() const
{
	int top = (int)(MainTabBar::getBarHeight() * 1.3f);
	int bottom = (int)(mSize.y() * 0.08f);
	int margin = (int)(mSize.x() * 0.03f);
	return Renderer::Rect(margin, top, std::max(1, (int)mSize.x() - 2 * margin), std::max(1, (int)mSize.y() - top - bottom));
}

int HomeView::columns() const
{
	if (mList)
		return 1;

	float wanted = std::max(140.0f, mSize.y() * 0.24f);
	return std::max(1, (int)(viewport().w / wanted));
}

Vector2f HomeView::cellSize() const
{
	if (mList)
		return Vector2f((float)viewport().w, std::max(48.0f, mSize.y() * 0.09f));

	float w = (float)viewport().w / (float)columns();
	return Vector2f(w, w * 0.95f);
}

float HomeView::contentHeight() const
{
	int cols = columns();
	int rows = ((int)mItems.size() + cols - 1) / cols;
	return rows * cellSize().y();
}

void HomeView::clampScroll()
{
	float maxScroll = std::max(0.0f, contentHeight() - viewport().h);
	mScroll = std::min(std::max(mScroll, 0.0f), maxScroll);
}

void HomeView::reload()
{
	std::string selectedPath = (mSelected >= 0 && mSelected < (int)mItems.size()) ? mItems[mSelected].game->getPath() : "";

	mItems.clear();

	for (const std::string& name : appSystems())
	{
		SystemData* system = SystemData::getSystem(name);
		if (system == nullptr)
			continue;

		for (FileData* game : system->getRootFolder()->getFilesRecursive(GAME, true))
		{
			Item item;
			item.game = game;
			item.name = game->getName();
			mItems.push_back(std::move(item));
		}
	}

	std::sort(mItems.begin(), mItems.end(), [](const Item& a, const Item& b)
	{
		std::string x = a.name, y = b.name;
		std::transform(x.begin(), x.end(), x.begin(), ::tolower);
		std::transform(y.begin(), y.end(), y.begin(), ::tolower);
		return x < y;
	});

	mSelected = 0;
	for (int i = 0; i < (int)mItems.size(); i++)
		if (mItems[i].game->getPath() == selectedPath)
			mSelected = i;

	relayout();
}

// Builds the icon and the label of every item for the current cell size
void HomeView::relayout()
{
	auto theme = ThemeData::getMenuTheme();
	Vector2f cell = cellSize();

	for (auto& item : mItems)
	{
		item.icon = std::unique_ptr<ImageComponent>(new ImageComponent(mWindow));
		item.label = std::unique_ptr<TextComponent>(new TextComponent(mWindow));

		std::string image = item.game->getThumbnailPath();
		if (image.empty())
			image = item.game->getImagePath();
		if (image.empty())
			image = item.game->getMarqueePath();

		float pad = cell.y() * 0.08f;

		if (mList)
		{
			float side = cell.y() - 2 * pad;
			if (!image.empty())
				item.icon->setImage(image);
			item.icon->setMaxSize(side, side);
			item.icon->setOrigin(0.5f, 0.5f);
			item.icon->setPosition(pad + side / 2, cell.y() / 2);

			item.label->setHorizontalAlignment(ALIGN_LEFT);
			item.label->setVerticalAlignment(ALIGN_CENTER);
			item.label->setPosition(pad * 3 + side, 0);
			item.label->setSize(cell.x() - side - pad * 4, cell.y());
		}
		else
		{
			float labelH = cell.y() * 0.2f;
			float side = std::min(cell.x(), cell.y() - labelH) - 2 * pad;
			if (!image.empty())
				item.icon->setImage(image);
			item.icon->setMaxSize(side, side);
			item.icon->setOrigin(0.5f, 0.5f);
			item.icon->setPosition(cell.x() / 2, pad + side / 2);

			item.label->setHorizontalAlignment(ALIGN_CENTER);
			item.label->setVerticalAlignment(ALIGN_CENTER);
			item.label->setPosition(pad, cell.y() - labelH);
			item.label->setSize(cell.x() - 2 * pad, labelH);
		}

		item.label->setFont(theme->TextSmall.font);
		item.label->setText(item.name);

		item.initial.reset();
		if (image.empty())
		{
			float side = mList ? cell.y() * 0.84f : std::min(cell.x(), cell.y() * 0.8f) - 2 * pad;
			item.initial = std::unique_ptr<TextComponent>(new TextComponent(mWindow));
			item.initial->setFont(Font::get((int)(side * 0.5f), theme->Title.font->getPath()));
			item.initial->setText(item.name.empty() ? "?" : item.name.substr(0, 1));
			item.initial->setColor(theme->Text.color);
			item.initial->setHorizontalAlignment(ALIGN_CENTER);
			item.initial->setVerticalAlignment(ALIGN_CENTER);
			item.initial->setPosition(mList ? pad : (cell.x() - side) / 2, mList ? pad : pad);
			item.initial->setSize(side, side);
		}
	}

	mEmpty->setFont(theme->Text.font);
	mEmpty->setColor(theme->Text.color);
	mEmpty->setPosition(0, mSize.y() * 0.45f);
	mEmpty->setSize(mSize.x(), mSize.y() * 0.1f);

	clampScroll();
	ensureVisible();
}

void HomeView::onShow()
{
	GuiComponent::onShow();
	reload();
}

void HomeView::onSizeChanged()
{
	GuiComponent::onSizeChanged();
	relayout();
}

void HomeView::ensureVisible()
{
	if (mItems.empty())
		return;

	int cols = columns();
	float cellH = cellSize().y();
	float top = (mSelected / cols) * cellH;

	if (top < mScroll)
		mScroll = top;
	else if (top + cellH > mScroll + viewport().h)
		mScroll = top + cellH - viewport().h;

	clampScroll();
}

void HomeView::move(int dx, int dy)
{
	if (mItems.empty())
		return;

	int cols = columns();
	int count = (int)mItems.size();
	int target = mSelected;

	if (dx != 0)
		target = std::min(std::max(mSelected + dx, 0), count - 1);
	else if (dy != 0)
	{
		target = mSelected + dy * cols;
		if (target < 0 || target >= count)
		{
			// the last row can be shorter: going down from above it lands on the last item
			if (dy > 0 && mSelected / cols < (count - 1) / cols)
				target = count - 1;
			else
				target = mSelected;
		}
	}

	if (target != mSelected)
	{
		mSelected = target;
		ensureVisible();
	}
}

void HomeView::launchSelected(int index)
{
	if (index < 0 || index >= (int)mItems.size())
		return;

	ViewController::get()->launch(mItems[index].game);
}

bool HomeView::input(InputConfig* config, Input input)
{
	if (input.value == 0)
		return false;

	if (config->isMappedLike("up", input)) { move(0, -1); return true; }
	if (config->isMappedLike("down", input)) { move(0, 1); return true; }
	if (config->isMappedLike("left", input)) { move(-1, 0); return true; }
	if (config->isMappedLike("right", input)) { move(1, 0); return true; }

	if (config->isMappedTo(BUTTON_OK, input))
	{
		launchSelected(mSelected);
		return true;
	}

	if (config->isMappedTo("y", input))
	{
		mList = !mList;
		Settings::getInstance()->setBool("HomeAppsList", mList);
		Settings::getInstance()->saveFile();
		mScroll = 0;
		relayout();
		return true;
	}

	return false;
}

std::vector<HelpPrompt> HomeView::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;
	prompts.push_back(HelpPrompt("up/down/left/right", _("CHOOSE")));
	prompts.push_back(HelpPrompt(BUTTON_OK, _("LAUNCH")));
	prompts.push_back(HelpPrompt("y", mList ? _("GRID") : _("LIST")));
	return prompts;
}

void HomeView::update(int deltaTime)
{
	GuiComponent::update(deltaTime);
}

void HomeView::render(const Transform4x4f& parentTrans)
{
	Transform4x4f trans = parentTrans * getTransform();
	Renderer::setMatrix(trans);
	Renderer::drawRect(0.0f, 0.0f, mSize.x(), mSize.y(), 0x101010FF);

	auto theme = ThemeData::getMenuTheme();

	if (mItems.empty())
	{
		mEmpty->render(trans);
		return;
	}

	Renderer::Rect view = viewport();
	Vector2f cell = cellSize();
	int cols = columns();

	Renderer::pushClipRect(Renderer::Rect(view.x, view.y, view.w, view.h));

	for (int i = 0; i < (int)mItems.size(); i++)
	{
		float x = view.x + (float)((i % cols)) * cell.x();
		float y = view.y + (float)(i / cols) * cell.y() - mScroll;

		if (y + cell.y() < view.y || y > view.y + view.h)
			continue;

		Transform4x4f cellTrans = trans;
		cellTrans.translate(Vector3f(x, y, 0));
		Renderer::setMatrix(cellTrans);

		bool selected = i == mSelected;
		float inset = cell.y() * 0.04f;

		Renderer::drawRect(inset, inset, cell.x() - 2 * inset, cell.y() - 2 * inset, selected ? menuSelectionColor() : 0xFFFFFF10);

		mItems[i].label->setColor(selected ? menuSelectionTextColor() : theme->Text.color);
		if (mItems[i].initial)
		{
			// a plain square with the initial, where an icon would be
			Renderer::drawRect(mItems[i].initial->getPosition().x(), mItems[i].initial->getPosition().y(), mItems[i].initial->getSize().x(), mItems[i].initial->getSize().y(), 0xFFFFFF18);
			mItems[i].initial->setColor(selected ? menuSelectionTextColor() : theme->Text.color);
			mItems[i].initial->render(cellTrans);
		}
		else
			mItems[i].icon->render(cellTrans);
		mItems[i].label->render(cellTrans);
	}

	Renderer::popClipRect();
}

int HomeView::itemAt(int x, int y) const
{
	Renderer::Rect view = viewport();
	if (x < view.x || x >= view.x + view.w || y < view.y || y >= view.y + view.h)
		return -1;

	Vector2f cell = cellSize();
	int cols = columns();
	int col = (int)((x - view.x) / cell.x());
	int row = (int)((y - view.y + mScroll) / cell.y());
	int index = row * cols + col;

	return (col < cols && index >= 0 && index < (int)mItems.size()) ? index : -1;
}

bool HomeView::onMouseClick(int button, bool pressed, int x, int y)
{
	if (button != 1)
		return false;

	if (pressed)
	{
		if (itemAt(x, y) < 0 && !(y >= viewport().y))
			return false;

		mPressed = true;
		mDragging = false;
		mPressX = x;
		mPressY = y;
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
		int index = itemAt(x, y);
		if (index >= 0)
		{
			mSelected = index;
			launchSelected(index);
		}
	}

	mDragging = false;
	return true;
}

void HomeView::onMouseMove(int x, int y)
{
	if (!mPressed)
		return;

	// a press that travels is a scroll, not a tap
	if (!mDragging && std::abs(y - mPressY) > std::max(8.0f, mSize.y() * 0.015f))
		mDragging = true;

	if (mDragging)
	{
		mScroll = mPressScroll - (float)(y - mPressY);
		clampScroll();
	}
}

bool HomeView::onMouseWheel(int delta)
{
	mScroll -= delta * cellSize().y() * 0.5f;
	clampScroll();
	return true;
}
