#pragma once
#ifndef ES_APP_VIEWS_GAME_VIEW_H
#define ES_APP_VIEWS_GAME_VIEW_H

#include "GuiComponent.h"
#include "views/MainTabs.h"
#include "components/ImageComponent.h"
#include "components/ScrollbarComponent.h"
#include "components/TextComponent.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

class FileData;
class ISimpleGameListView;
class PageHeader;
class RatingComponent;

// The Game view, shown while a game is open (it is where ES goes when the game is minimized). Over the
// background its game list has, it shows what the game is, in order of weight: the logo and the
// description (it scrolls by itself when it does not fit, and by hand), the data of the game at a side,
// a button to resume it with shortcuts to the manual, the favorites and the achievements at its side and,
// along the bottom, a gallery with all its media: the video and the manual, if it has them, and every
// image, which open in the viewers of the game menu. Its options have the metadata editor.
class GameView : public GuiComponent, public OptionsView
{
public:
	// the view of the game that is open (it is a tab)
	explicit GameView(Window* window);
	~GameView();

	// The tab shows the game that is open; with an info game it shows that one instead (what any game is,
	// with a button to play it), until it is left. Null goes back to the open game.
	void setInfoGame(FileData* game);
	bool isInfo() const { return mInfo; }

	bool input(InputConfig* config, Input input) override;
	void update(int deltaTime) override;
	bool lightBackground() const { return mHeader != nullptr && lightScheme(); } // (dark, but for the bands of a header)
	void render(const Transform4x4f& parentTrans) override;
	void onShow() override;
	void onSizeChanged() override;

	std::vector<HelpPrompt> getHelpPrompts() override;
	void openOptions() override;

	bool onMouseClick(int button, bool pressed, int x, int y) override;
	bool flings() const override { return mDragging && mDragTarget != 3; }
	void onMouseMove(int x, int y) override;
	bool onMouseWheel(int delta) override;

private:
	enum class Focus { Buttons, Gallery };
	enum Button { PLAY, MANUAL, FAVORITE, ACHIEVEMENTS }; // in the order that they have in their row
	enum class Kind { Image, Video };

	struct Thumb
	{
		Kind kind;
		std::string path;
		std::unique_ptr<ImageComponent> image;
	};

	struct Fact
	{
		std::unique_ptr<TextComponent> label;
		std::unique_ptr<TextComponent> value;
	};

	void reload();
	bool isOpenGame() const;
	bool canBeClosed() const; // the game is open, and it can be ended from here
	void relayout();
	void ensureThumbVisible();
	void clampScroll();

	// geometry (screen coordinates)
	Renderer::Rect galleryRect() const;
	Renderer::Rect playRect() const;
	Renderer::Rect buttonRect(int button) const;
	Renderer::Rect descriptionRect() const;
	float panelTop() const;
	bool isCompact() const;
	float headHeight() const;
	bool buttonEnabled(int button) const;
	int buttonCount() const;   // the achievements are only there when RetroAchievements is on and signed in
	void press(int button);
	float thumbWidth() const;
	float thumbStep() const;
	float galleryContent() const; // how long the row of all the media is
	int thumbAt(int x, int y) const;

	void resume();
	void askClose();
	void editMetadata();
	void scrollDescription(float delta, bool byHand);
	float descriptionMax() const;
	void buildBackground();
	void placeBackground();
	void openThumb(int index);

	void renderPanels(const Transform4x4f& trans);
	void renderPlay(const Transform4x4f& trans);
	void renderGallery(const Transform4x4f& trans);
	void renderIcons(const Transform4x4f& trans);
	void renderDescription(const Transform4x4f& trans);

	FileData* mGame;
	std::string mGameName;
	std::unique_ptr<ImageComponent> mBlur; // the background: the main image blurred (none: the color of the menus)
	std::string mBlurKey; // its file and its date
	Vector2f mBlurSize = Vector2f::Zero();
	std::shared_ptr<std::atomic<bool>> mBlurAlive = std::make_shared<std::atomic<bool>>(true);
	uint64_t mBlurGen = 0;

	std::unique_ptr<PageHeader> mHeader; // only with the setting GameInfoHeader
	std::unique_ptr<ImageComponent> mLogo;
	std::unique_ptr<TextComponent> mTitle;     // stands for the logo when there is none
	std::unique_ptr<RatingComponent> mStars;   // the rating (none for a game that is not rated)
	std::unique_ptr<TextComponent> mDescription;
	std::vector<Fact> mFacts;
	Vector4f mMainPanel = Vector4f::Zero();
	Vector4f mFactsPanel = Vector4f::Zero(); // (empty without data)
	std::unique_ptr<TextComponent> mResumeText;
	std::unique_ptr<TextComponent> mEmpty;
	std::unique_ptr<ImageComponent> mIconImages[3]; // the pictures of the buttons after the one to play

	std::vector<Thumb> mThumbs;

	Focus mFocus;
	int mButton; // the one of the row that has the cursor, or had it
	std::string mManual; // the manual of the game, if it has one: a button of its own, not part of the gallery
	int mThumb;
	float mScroll;
	ScrollbarComponent mScrollbar; // (of the gallery)
	float mClockElapsed;

	// the description: how far it is scrolled, and the automatic scroll (a pause at each end, and one
	// after the person has touched it)
	float mDescScroll;
	int mDescPhase; // 0 waits at the top, 1 scrolls, 2 waits at the bottom
	int mDescTimer;
	int mDescIdle;
	int mEntering = 0; // the time left of ENTERING
	int mMouseX;
	int mMouseY;
	int mDragTarget; // 0 nothing, 1 the gallery, 2 the description, 3 the bar of the gallery
	int mPressY;

	// the info of a game that is not the open one
	bool mInfo;

	bool mPressed;
	bool mDragging;
	int mPressX;
};

#endif // ES_APP_VIEWS_GAME_VIEW_H
