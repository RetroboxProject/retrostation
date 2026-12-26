#pragma once
#ifndef ES_APP_GUIS_GUI_PLAYERS_H
#define ES_APP_GUIS_GUI_PLAYERS_H

#include "GuiComponent.h"
#include "InputManager.h"
#include "components/ImageComponent.h"
#include "components/PageHeader.h"
#include "components/PageMessage.h"
#include "components/TextComponent.h"
#include "views/PointerScroll.h"

#include <memory>
#include <string>
#include <vector>

class MenuComponent;

// Which controller is of each player: a card for each one, in the order of the players. A card is taken with A, or dragged, to change
// its place with another one. The picture of a controller lights up when anything is pressed on it, to know which one it is. The
// one with the cursor can be mapped again, and one that is not here yet too.
class GuiPlayers : public GuiComponent, public IJoystickChangedEvent
{
public:
	// It is the launcher that tells the emulators who has each controller: there is nothing to choose without it
	static bool isAvailable();
	static void open(Window* window);
	static void addEntry(MenuComponent& menu, Window* window, bool ownGroup); // (if it is available)

	~GuiPlayers();

	bool input(InputConfig* config, Input input) override;
	bool onMouseClick(int button, bool pressed, int x, int y) override;
	void onMouseMove(int x, int y) override;
	void onJoystickChanged() override;
	void update(int deltaTime) override;
	void render(const Transform4x4f& parentTrans) override;
	std::vector<HelpPrompt> getHelpPrompts() override;
	bool isPage() const override { return true; }
	bool showsControllers() const override { return true; }

private:
	struct Card
	{
		InputConfig* config;
		unsigned int color;
		std::unique_ptr<TextComponent> name;
		Vector2f position; // where it is now, on its way to its place
		float light;       // from 1, when something is pressed on the controller, to 0
	};

	GuiPlayers(Window* window);

	void load();
	Vector2f place(int player) const;
	int playerAt(float x, float y) const;

	bool taken() const { return mTakenFrom >= 0; }
	void take();
	void moveTo(int player);
	void drop();

	void renderIcon(const Transform4x4f& trans, float offset, unsigned int top, unsigned int bottom);
	void renderCard(const Transform4x4f& trans, int player);

	PageHeader mHeader;
	PageMessage mNone; // when there are no controllers
	TextComponent mHint;
	TextComponent mNumber;
	ImageComponent mIcon;
	const bool mColored; // each controller has a color of its own: when it is opened with R2 held

	std::vector<Card> mCards; // by player
	int mColumns = 1;
	float mSide = 0; // of a card

	int mCursor = 0;     // (also the card that is taken: it is always the one with the cursor)
	int mTakenFrom = -1;
	PointerScroll mPointer;
	Vector2f mHeldBy;    // the point of the card where the pointer has it
};

#endif // ES_APP_GUIS_GUI_PLAYERS_H
