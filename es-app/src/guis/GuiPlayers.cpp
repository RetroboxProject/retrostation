#include "guis/GuiPlayers.h"

#include "ApiSystem.h"
#include "GameSession.h"
#include "LocaleES.h"
#include "Sound.h"
#include "ThemeData.h"
#include "UiMetrics.h"
#include "Window.h"
#include "components/MenuComponent.h"
#include "utils/StringUtil.h"
#include "views/MainTabs.h"
#include "views/Palette.h"
#include "views/UIModeController.h"

#include <algorithm>
#include <cmath>

static const char* const ICON = ":/icons/retrobox-gamepad.svg";
static const float LIGHT_TIME = 900.0f; // ms

bool GuiPlayers::isAvailable()
{
	return ApiSystem::hasLauncherSettings() && UIModeController::getInstance()->isUIModeFull();
}

void GuiPlayers::open(Window* window)
{
	// (the game that is open keeps the order that it was launched with)
	if (GameSession::isActive())
		window->displayNotificationMessage(_("NOT AVAILABLE WHILE A GAME IS RUNNING"));
	else
		window->pushGui(new GuiPlayers(window));
}

void GuiPlayers::addEntry(MenuComponent& menu, Window* window, bool ownGroup)
{
	if (!isAvailable())
		return;

	if (ownGroup)
		menu.addGroup(_("CONTROLLER SETTINGS"));
	menu.addEntry(_("PLAYER ASSIGNMENTS"), true, [window] { open(window); }, ownGroup ? ICON : ""); // (the settings have no icons)
}

GuiPlayers::GuiPlayers(Window* window)
	: GuiComponent(window), mHeader(window, _("PLAYER ASSIGNMENTS"), [this] { delete this; }),
	mNone(window, ICON, _("No gamepads detected")), mHint(window), mPlayer(window), mIcon(window)
{
	const auto theme = ThemeData::getMenuTheme();
	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());

	mHint.setFont(theme->Text.font);
	mHint.setColor(theme->Text.color);
	mHint.setHorizontalAlignment(ALIGN_CENTER);
	mHint.setSize(mSize.x() - 2.0f * UiMetrics::pageMargin(), 0);
	mHint.setText(_("Press any button on a controller to find out which one it is."));
	mHint.setPosition(UiMetrics::pageMargin(), UiMetrics::pageBottom() - 1.5f * mHint.getSize().y());

	mPlayer.setColor(theme->Text.color);
	mPlayer.setHorizontalAlignment(ALIGN_CENTER);

	mIcon.setOrigin(0.5f, 0.5f);
	mIcon.setImage(ICON);

	addChild(&mHeader);
	addChild(&mNone);
	addChild(&mHint);

	InputManager::joystickChanged += this;
	load();
}

GuiPlayers::~GuiPlayers()
{
	InputManager::joystickChanged -= this;
}

// The cards of the controllers that there are, as large as they fit
void GuiPlayers::load()
{
	if (mPointer.pressed)
		mWindow->releaseMouseCapture();
	mPointer.release();
	mTakenFrom = -1;
	mCards.clear();

	const std::vector<InputConfig*> configs = InputManager::getInstance()->getInputConfigs();
	const int count = (int)configs.size();
	mCursor = std::max(0, std::min(mCursor, count - 1));
	mNone.setVisible(count == 0);
	mHint.setVisible(count > 0);

	if (count == 0)
	{
		updateHelpPrompts();
		return;
	}

	mColumns = std::min(count, mSize.x() > mSize.y() ? 4 : 2);
	const int rows = (count + mColumns - 1) / mColumns;
	const float gap = UiMetrics::pageMargin();
	const float width = (mSize.x() - (mColumns + 1) * gap) / mColumns;
	const float height = (mHint.getPosition().y() - UiMetrics::pageTop() - (rows + 1) * gap) / rows;
	mSide = std::floor(std::min(UiMetrics::unit() * 0.4f, std::min(width, height)));

	const auto font = UiMetrics::inPixels(FONT_PATH_CONDENSED, mSide * 0.072f);
	mPlayer.setFont(UiMetrics::inPixels(FONT_PATH_BOLD, mSide * 0.09f));
	mPlayer.setSize(mSide, 0);
	mIcon.setMaxSize(mSide * 0.5f, mSide * 0.5f);

	for (InputConfig* config : configs)
	{
		std::unique_ptr<TextComponent> name(new TextComponent(mWindow, config->getDeviceName(), font, ThemeData::getMenuTheme()->Text.color, ALIGN_CENTER));
		name->setMultiLine(TextComponent::MultiLineType::MULTILINE);
		name->setVerticalAlignment(ALIGN_CENTER);
		name->setPosition(mSide * 0.08f, mSide * 0.67f);
		name->setSize(mSide * 0.84f, mSide * 0.29f);

		mCards.push_back({ config, imagoColorFor(config->getDeviceGUIDString()).ink(lightScheme()), std::move(name), Vector2f::Zero(), 0.0f });
	}

	for (int i = 0; i < count; i++)
		mCards[i].position = place(i);
	updateHelpPrompts();
}

void GuiPlayers::onJoystickChanged()
{
	load();
}

// Where the card of a player goes: the rows are in the middle of the page
Vector2f GuiPlayers::place(int player) const
{
	const int rows = ((int)mCards.size() + mColumns - 1) / mColumns;
	const float step = mSide + UiMetrics::pageMargin();
	const float left = (mSize.x() - mColumns * step + UiMetrics::pageMargin()) / 2.0f;
	const float top = (UiMetrics::pageTop() + mHint.getPosition().y() - rows * step + UiMetrics::pageMargin()) / 2.0f;
	return Vector2f(std::round(left + player % mColumns * step), std::round(top + player / mColumns * step));
}

int GuiPlayers::playerAt(float x, float y) const
{
	for (int i = 0; i < (int)mCards.size(); i++)
	{
		const Vector2f at = place(i);
		if (x >= at.x() && x < at.x() + mSide && y >= at.y() && y < at.y() + mSide)
			return i;
	}

	return -1;
}

void GuiPlayers::take()
{
	if (mCards.size() < 2)
		return;

	mTakenFrom = mCursor;
	updateHelpPrompts();
}

// The card that is taken and the one of that player change their places; the one that it had changed with before goes back to its own
void GuiPlayers::moveTo(int player)
{
	std::swap(mCards[mCursor], mCards[mTakenFrom]);
	std::swap(mCards[mTakenFrom], mCards[player]);
	mCursor = player;
	Sound::navigation(Sound::Nav::Scroll);
}

void GuiPlayers::drop()
{
	const bool moved = mCursor != mTakenFrom;
	mTakenFrom = -1;
	updateHelpPrompts();

	if (!moved)
		return;

	std::vector<InputConfig*> players;
	for (const Card& card : mCards)
		players.push_back(card.config);
	InputManager::getInstance()->assignPlayers(players);
}

bool GuiPlayers::input(InputConfig* config, Input input)
{
	if (input.value == 0)
		return true;

	for (Card& card : mCards)
		if (card.config == config)
			card.light = 1.0f;

	const int step = config->isMappedLike("left", input) ? -1 : config->isMappedLike("right", input) ? 1 :
		config->isMappedLike("up", input) ? -mColumns : config->isMappedLike("down", input) ? mColumns : 0;
	const int player = mCursor + step;

	if (step != 0)
	{
		if (player < 0 || player >= (int)mCards.size())
			return true;

		if (taken())
			moveTo(player);
		else
		{
			mCursor = player;
			Sound::navigation(Sound::Nav::Scroll);
		}
	}
	else if (config->isMappedTo(BUTTON_OK, input))
	{
		if (taken())
			drop();
		else
			take();
		Sound::navigation(Sound::Nav::Select);
	}
	else if (config->isMappedTo(BUTTON_BACK, input))
	{
		Sound::navigation(Sound::Nav::Back);
		if (taken())
			drop();
		else
			delete this;
	}

	return true;
}

bool GuiPlayers::onMouseClick(int button, bool pressed, int x, int y)
{
	if (button != 1)
		return false;

	if (pressed)
	{
		const int player = playerAt((float)x, (float)y);
		if (player < 0)
			return false;

		if (taken())
			drop();
		mCursor = player;
		mPointer.press(x, y);
		mHeldBy = Vector2f((float)x, (float)y) - place(player);
		mWindow->setMouseCapture(this);
		return true;
	}

	if (!mPointer.pressed)
		return false;

	mWindow->releaseMouseCapture();
	mPointer.release();
	if (taken())
		drop();
	return true;
}

void GuiPlayers::onMouseMove(int x, int y)
{
	if (!mPointer.pressed)
		return;

	if (!taken() && std::hypot((float)(x - mPointer.pressX), (float)(y - mPointer.pressY)) > Renderer::getTouchSlop())
		take();

	if (!taken())
		return;

	mCards[mCursor].position = Vector2f((float)x, (float)y) - mHeldBy;
	const int player = playerAt(mCards[mCursor].position.x() + mSide / 2.0f, mCards[mCursor].position.y() + mSide / 2.0f);
	if (player >= 0 && player != mCursor)
		moveTo(player);
}

void GuiPlayers::update(int deltaTime)
{
	GuiComponent::update(deltaTime);

	const float follow = 1.0f - std::exp(-(float)deltaTime / 55.0f); // (as the tiles of Home)
	for (int i = 0; i < (int)mCards.size(); i++)
	{
		Card& card = mCards[i];
		card.light = std::max(0.0f, card.light - (float)deltaTime / LIGHT_TIME);

		// (the one that is dragged is where the pointer is)
		if (!(mPointer.pressed && taken() && i == mCursor))
			card.position = card.position + (place(i) - card.position) * follow;
	}
}

void GuiPlayers::renderIcon(const Transform4x4f& trans, float offset, unsigned int top, unsigned int bottom)
{
	mIcon.setPosition(mSide / 2.0f, mSide * 0.45f + offset);
	mIcon.setColorShift(top);
	mIcon.setColorShiftEnd(bottom);
	mIcon.render(trans);
}

void GuiPlayers::renderCard(const Transform4x4f& trans, int player)
{
	const Card& card = mCards[player];
	const bool selected = player == mCursor;
	const float scale = selected && taken() ? 1.05f : 1.0f; // (it grows around its center)

	Transform4x4f cardTrans = trans;
	cardTrans.translate(Vector3f(card.position.x() - mSide * (scale - 1.0f) / 2.0f, card.position.y() - mSide * (scale - 1.0f) / 2.0f, 0));
	cardTrans.scale(Vector3f(scale, scale, 1.0f));

	drawRaised(mWindow, cardTrans, 0, 0, mSide, mSide, pagePanelColor(selected ? 1.7f : 1.0f), uiRadius());
	Renderer::setMatrix(cardTrans);
	drawPanel(0, 0, mSide, mSide, withAlpha(card.color, (unsigned int)(card.light * 0xA0)), uiRadius());

	// a dot for each player that there can be, lit up to this one
	const float dot = std::round(mSide * 0.036f);
	for (int i = 0; i < MAX_PLAYERS; i++)
		drawPanel(mSide / 2.0f + (2 * i - MAX_PLAYERS + 0.5f) * dot, mSide * 0.07f, dot, dot, i <= player ? ThemeData::getMenuTheme()->Text.selectorColor : faintText(0x30), dot / 2.0f);

	mPlayer.setText(Utils::String::format(_("PLAYER %i").c_str(), player + 1));
	mPlayer.setPosition(0, mSide * 0.13f);
	mPlayer.render(cardTrans);

	// lit from above, as the tiles: its shadow, the light on its upper edge, and itself
	const float edge = mSide * 0.006f;
	renderIcon(cardTrans, 2.0f * edge, 0x00000040, 0x00000040);
	renderIcon(cardTrans, -edge, Renderer::mixColors(card.color, 0xFFFFFFFF, 0.6f), card.color);
	renderIcon(cardTrans, 0.0f, Renderer::mixColors(card.color, 0xFFFFFFFF, 0.12f), Renderer::mixColors(card.color, 0x000000FF, 0.28f));

	card.name->render(cardTrans);

	if (selected)
	{
		Renderer::setMatrix(cardTrans);
		drawOutline(0, 0, mSide, mSide, ThemeData::getMenuTheme()->Text.color);
	}
}

void GuiPlayers::render(const Transform4x4f& parentTrans)
{
	GuiComponent::render(parentTrans);

	const Transform4x4f trans = parentTrans * getTransform();
	for (int i = 0; i < (int)mCards.size(); i++)
		if (i != mCursor)
			renderCard(trans, i);

	if (mCards.empty())
		return;

	// the place that it would have, and the one with the cursor over all the others
	if (taken())
	{
		Renderer::setMatrix(trans);
		drawPanel(place(mCursor).x(), place(mCursor).y(), mSide, mSide, faintText(0x18), uiRadius());
	}
	renderCard(trans, mCursor);
}

std::vector<HelpPrompt> GuiPlayers::getHelpPrompts()
{
	if (taken())
		return { HelpPrompt("up/down/left/right", _("MOVE")), HelpPrompt(BUTTON_OK, _("DONE")) };

	if (mCards.size() < 2)
		return { HelpPrompt(BUTTON_BACK, _("BACK")) };

	return { HelpPrompt("up/down/left/right", _("CHOOSE")), HelpPrompt(BUTTON_OK, _("MOVE")), HelpPrompt(BUTTON_BACK, _("BACK")) };
}
