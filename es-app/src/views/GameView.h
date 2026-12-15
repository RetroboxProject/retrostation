#pragma once
#ifndef ES_APP_VIEWS_GAME_VIEW_H
#define ES_APP_VIEWS_GAME_VIEW_H

#include "GuiComponent.h"
#include "components/ImageComponent.h"
#include "views/StatusCluster.h"
#include "components/TextComponent.h"

#include <memory>
#include <string>
#include <vector>

class FileData;
class ISimpleGameListView;

// The Game view, shown while a game is open (it is where ES goes when the game is minimized). Over the
// background its game list has, it shows what the game is, in order of weight: the logo and the
// description (it scrolls by itself when it does not fit, and by hand), the data of the game at a side,
// shortcuts to the manual, the video and the favorites, a button to resume it (and one to close it) and,
// along the bottom, a gallery with all its media: the video and the manual, if it has them, and every
// image, which open in the viewers of the game menu. Its options (Select) have the metadata editor.
class GameView : public GuiComponent
{
public:
	// the view of the game that is open (it is a tab)
	explicit GameView(Window* window);

	// the same view for any game, as a popup over whatever is on screen, with a button to play it
	GameView(Window* window, FileData* game);

	// what a game is: its info (opens the popup, which closes itself)
	static void showInfo(Window* window, FileData* game);

	bool input(InputConfig* config, Input input) override;
	void update(int deltaTime) override;
	void render(const Transform4x4f& parentTrans) override;
	void onShow() override;
	void onSizeChanged() override;

	std::vector<HelpPrompt> getHelpPrompts() override;

	bool onMouseClick(int button, bool pressed, int x, int y) override;
	void onMouseMove(int x, int y) override;
	bool onMouseWheel(int delta) override;

private:
	enum class Focus { Icons, Actions, Gallery };
	enum class Kind { Image, Video, Manual };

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
	void closePopup(bool play);
	void relayout();
	void ensureThumbVisible();
	void clampScroll();

	// geometry (screen coordinates)
	Renderer::Rect galleryRect() const;
	Renderer::Rect resumeRect() const;
	Renderer::Rect iconRect(int index) const;
	Renderer::Rect descriptionRect() const;
	float panelTop() const;
	bool iconEnabled(int index) const;
	int thumbOfKind(Kind kind) const;
	float thumbWidth() const;
	int thumbAt(int x, int y) const;

	void resume();
	void askClose();
	void editMetadata();
	void openMenu();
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
	// the background: the main image blurred, or a color when it has none
	std::unique_ptr<ImageComponent> mBlur;
	unsigned int mColorLight;
	unsigned int mColorDark;
	std::unique_ptr<StatusCluster> mStatus;

	std::unique_ptr<ImageComponent> mLogo;
	std::unique_ptr<TextComponent> mTitle;     // stands for the logo when there is none
	std::unique_ptr<TextComponent> mDescription;
	std::vector<Fact> mFacts;
	std::unique_ptr<TextComponent> mResumeText;
	std::unique_ptr<TextComponent> mEmpty;

	std::vector<Thumb> mThumbs;

	Focus mFocus;
	int mAction; // 0 resume (the only one)
	int mIcon;   // 0 manual, 1 video, 2 favorite
	int mThumb;
	float mScroll;
	float mClockElapsed;

	// the description: how far it is scrolled, and the automatic scroll (a pause at each end, and one
	// after the person has touched it)
	float mDescScroll;
	int mDescPhase; // 0 waits at the top, 1 scrolls, 2 waits at the bottom
	int mDescTimer;
	int mDescIdle;
	int mMouseX;
	int mMouseY;
	int mDragTarget; // 0 nothing, 1 the gallery, 2 the description
	int mPressY;
	float mPressDescScroll;

	// info of a game that is not the open one: a popup that ends with its own button or with back
	bool mInfo;
	bool mClosing;
	bool mPlay;

	bool mPressed;
	bool mDragging;
	int mPressX;
	float mPressScroll;
};

#endif // ES_APP_VIEWS_GAME_VIEW_H
