#pragma once
#ifndef ES_APP_VIEWS_APPS_VIEW_H
#define ES_APP_VIEWS_APPS_VIEW_H

#include "components/ComponentList.h"
#include "components/ImageComponent.h"
#include "components/TextComponent.h"
#include "views/ScrollPage.h"

#include <memory>
#include <string>
#include <vector>

class FileData;

class SystemData;

// The apps (apps, web apps, Linux apps) as a grid or a list, filtered by category (a row of chips along the top).
// It is a section of its own, below Home, at the level of the statistics and the gallery: B goes back to Home, and
// so does the end of an app that was opened from here. The background is a plain gradient of grays (dark, or
// light under a light scheme). The look of the grid is set from its options.
class AppsView : public ScrollPage
{
public:
	explicit AppsView(Window* window);

	bool input(InputConfig* config, Input input) override;
	void onShow() override;
	void onSizeChanged() override;
	std::vector<HelpPrompt> getHelpPrompts() override;
	void openOptions() override;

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

protected:
	void renderPage(const Transform4x4f& trans) override;
	void updatePage(int deltaTime) override;
	void move(int dx, int dy) override;
	float scrollTop() const override { return (float)viewport().y; }
	float scrollRoom() const override { return (float)viewport().h; }
	float contentHeight() const override; // (of the grid: the list scrolls by itself)
	float wheelStep() const override { return cell().y() * 0.5f; }
	int itemAt(int x, int y) const override;
	void select(int index) override { mSelected = index; }
	void open() override;     // launches it
	void openMenu() override; // what edits it
	void tap(int x, int y) override;
	void back() override;

private:
	enum class Category { All, Apps, Web, Linux };

	struct Item
	{
		FileData* game;
		std::string name;
		Category category;
		bool hidden = false;
		bool marked = false; // an app that is marked as a game (Android)
		std::string path;   // of the file: it may be gone by the time the apps are read again
		// what marks it in its corner, in the grid
		std::vector<std::unique_ptr<ImageComponent>> badges;
		// in the grid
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
	void buildList();

	// state
	void selectSection(int index);
	void ensureVisible();

	// geometry
	Renderer::Rect viewport() const;
	Vector2f cell() const;
	int columns() const;
	int sectionAt(int x, int y) const;

	void renderChips(const Transform4x4f& trans);
	void renderItems(const Transform4x4f& trans);

	std::vector<Item> mAllItems;
	std::vector<Item*> mItems; // those of the category shown
	std::vector<Section> mSections;
	std::unique_ptr<TextComponent> mEmpty;
	int mSection;
	int mSelected;
	TextComponent* mMovingLabel = nullptr; // the name of the selected one, that moves if it is too long
	std::string mSearch; // what the apps shown have to contain in their name ("" shows them all; commas: any of the words)
	std::unique_ptr<ComponentList> mList; // the apps shown, unless they are in a grid

	bool mLoaded;
	size_t mSourceStamp;

	bool mAppMenuOpen = false;
	std::string mMenuPath; // the app of the menu that is open: it may be deleted there
};

#endif // ES_APP_VIEWS_APPS_VIEW_H
