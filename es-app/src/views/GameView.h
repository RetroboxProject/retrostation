#pragma once
#ifndef ES_APP_VIEWS_GAME_VIEW_H
#define ES_APP_VIEWS_GAME_VIEW_H

#include "GuiComponent.h"
#include "views/MainTabs.h"
#include "components/ImageComponent.h"
#include "components/TextComponent.h"

#include <memory>
#include <string>
#include <vector>

class FileData;
class ISimpleGameListView;
class PageHeader;

// The Game view, shown while a game is open (it is where ES goes when the game is minimized). Over the
// background its game list has, it shows what the game is, in order of weight: the logo and the
// description (it scrolls by itself when it does not fit, and by hand), the data of the game at a side,
// shortcuts to the manual, the video and the favorites, a button to resume it (and one to close it) and,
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
	bool lightBackground() const { return (mBlur == nullptr || mHeader != nullptr) && lightScheme(); } // (the picture is always darkened)
	void render(const Transform4x4f& parentTrans) override;
	void onShow() override;
	void onSizeChanged() override;

	std::vector<HelpPrompt> getHelpPrompts() override;
	void openOptions() override;

	bool onMouseClick(int button, bool pressed, int x, int y) override;
	bool flings() const override { return mDragging; }
	void onMouseMove(int x, int y) override;
	bool onMouseWheel(int delta) override;

private:
	enum class Focus { Icons, Actions, Gallery };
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
	void relayout();
	void ensureThumbVisible();
	void clampScroll();

	// geometry (screen coordinates)
	Renderer::Rect galleryRect() const;
	Renderer::Rect resumeRect() const;
	Renderer::Rect iconRect(int index) const;
	Renderer::Rect descriptionRect() const;
	float panelTop() const;
	bool isCompact() const;
	float headHeight() const;
	bool iconEnabled(int index) const;
	int iconCount() const;   // the achievements are only there when RetroAchievements is on and signed in
	void openAchievements();
	float thumbWidth() const;
	int thumbAt(int x, int y) const;

	void resume();
	void askClose();
	void editMetadata();
	void toggleFavorite();
	void scrollDescription(float delta, bool byHand);
	float descriptionMax() const;
	void buildBackground();
	void openThumb(int index);

	void renderPanels(const Transform4x4f& trans);
	void renderActions(const Transform4x4f& trans);
	void renderGallery(const Transform4x4f& trans);
	void renderIcons(const Transform4x4f& trans);
	void renderDescription(const Transform4x4f& trans);

	FileData* mGame;
	std::string mGameName;
	std::unique_ptr<ImageComponent> mBlur; // the background: the main image blurred (none: the color of the menus)

	std::unique_ptr<PageHeader> mHeader; // only with the setting GameInfoHeader
	std::unique_ptr<ImageComponent> mLogo;
	std::unique_ptr<TextComponent> mTitle;     // stands for the logo when there is none
	std::unique_ptr<TextComponent> mDescription;
	std::vector<Fact> mFacts;
	Vector4f mMainPanel = Vector4f::Zero();
	Vector4f mFactsPanel = Vector4f::Zero(); // (empty without data)
	std::unique_ptr<TextComponent> mResumeText;
	std::unique_ptr<TextComponent> mEmpty;
	std::unique_ptr<ImageComponent> mIconImages[3]; // the pictures of the icons: manual, favorite (the star of the imago theme), achievements

	std::vector<Thumb> mThumbs;

	Focus mFocus;
	int mAction; // 0 resume (the only one)
	int mIcon;   // 0 manual, 1 favorite, 2 achievements
	std::string mManual; // the manual of the game, if it has one: a button of its own, not part of the gallery
	void openManual();
	int mThumb;
	float mScroll;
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
	int mDragTarget; // 0 nothing, 1 the gallery, 2 the description
	int mPressY;

	// the info of a game that is not the open one
	bool mInfo;

	bool mPressed;
	bool mDragging;
	int mPressX;
};

#endif // ES_APP_VIEWS_GAME_VIEW_H
