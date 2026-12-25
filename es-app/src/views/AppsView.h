#pragma once
#ifndef ES_APP_VIEWS_APPS_VIEW_H
#define ES_APP_VIEWS_APPS_VIEW_H

#include "views/HeldDirection.h"
#include "views/PointerScroll.h"
#include "GuiComponent.h"
#include "components/PageHeader.h"
#include "views/MainTabs.h"
#include "components/ImageComponent.h"
#include "components/TextComponent.h"
#include "MultiStateInput.h"

#include <memory>
#include <string>
#include <vector>

class FileData;

class SystemData;

// The apps (apps, web apps, Linux apps) as a grid or a list, filtered by category (a row of chips along the top).
// It is a section of its own, below Home, at the level of the statistics and the gallery: B goes back to Home, and
// so does the end of an app that was opened from here. The background is a plain gradient of grays (dark, or
// light under a light scheme). The look of the grid is set from its options.
class AppsView : public GuiComponent, public OptionsView
{
public:
	explicit AppsView(Window* window);

	bool input(InputConfig* config, Input input) override;
	void update(int deltaTime) override;
	void render(const Transform4x4f& parentTrans) override;
	void onShow() override;
	void onSizeChanged() override;
	std::vector<HelpPrompt> getHelpPrompts() override;
	void openOptions() override;

	bool onMouseClick(int button, bool pressed, int x, int y) override;
	bool flings() const override { return mPointer.dragging; }
	void onMouseMove(int x, int y) override;
	bool onMouseWheel(int delta) override;

	// The systems the apps come from
	static const std::vector<std::string>& appSystems();
	static bool isAppSystem(SystemData* system);

	// Changes when the apps or the systems do: what the views that show the apps compare to know they have to load them again
	static size_t sourceStamp();

	// A picture of an app changed (a scrape that ends after its menu was closed): drawn again when it can be
	static void invalidate();

	// An app, not a game: it is in one of the systems of the apps
	static bool isApp(FileData* file);

	// The picture an app or a game has as its icon
	static std::string iconOf(FileData* game);

	// Every app, by name
	static std::vector<FileData*> apps();

private:
	enum class Category { All, Apps, Web, Linux };

	struct Item
	{
		FileData* game;
		std::string name;
		Category category;
		bool hidden = false;
		std::unique_ptr<ImageComponent> icon;
		std::unique_ptr<TextComponent> label;
		std::unique_ptr<TextComponent> initial; // stands for the icon when there is none
	};

	// One chip of the row on the top: a category
	struct Section
	{
		Category category;
		std::string label;
		std::unique_ptr<TextComponent> text;
		float x, w;
	};

	// loading
	// keepPath: the app the cursor was on, when its file may be gone (its menu deleted it)
	void reload(const std::string& keepPath = "");
	void buildSections();
	void fillItems();
	void sortItems();
	bool matchesSearch(const Item& item) const;
	void openSearch();
	void relayout();
	void relayoutItems();

	// state
	void selectSection(int index);
	void ensureVisible();
	void clampScroll();
	void move(int dx, int dy);
	void activate(int index);
	void close();

	// geometry
	Renderer::Rect viewport() const;
	Vector2f cell() const;
	int columns() const;
	int itemAt(int x, int y) const;
	int sectionAt(int x, int y) const;

	// menu

	void renderChips(const Transform4x4f& trans);
	void renderItems(const Transform4x4f& trans);

	std::vector<Item> mAllItems;
	std::vector<Item*> mItems; // those of the category shown
	std::vector<Section> mSections;
	std::unique_ptr<PageHeader> mHeader;
	std::unique_ptr<TextComponent> mEmpty;
	int mSection;
	int mSelected;
	TextComponent* mMovingLabel = nullptr; // the name of the selected one, that moves if it is too long
	std::string mSearch; // what the apps shown have to contain in their name ("" shows them all; commas: any of the words)
	bool mList;

	bool mLoaded;
	size_t mSourceStamp;

	float mScroll;
	float mShownScroll; // the scroll that is drawn: it goes after mScroll, not to jump

	HeldDirection mHeld; // the direction held (it repeats, as in the game lists)

	// touch and mouse: a press that moves is a scroll, one that does not is a tap
	// holding A (or a finger) over an app opens the menu that edits it
	void openAppMenu();
	MultiStateInput mOKButton;
	bool mAppMenuOpen = false;
	std::string mMenuPath; // the app of the menu that is open: it may be deleted there
	PointerScroll mPointer;
};

#endif // ES_APP_VIEWS_APPS_VIEW_H
