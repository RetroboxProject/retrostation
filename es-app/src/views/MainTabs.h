#pragma once
#ifndef ES_APP_VIEWS_MAIN_TABS_H
#define ES_APP_VIEWS_MAIN_TABS_H

#include "GuiComponent.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>


// The sections the main screen is made of (see ViewController)
enum MainTab
{
	TAB_HOME = 0,    // tiles and widgets
	TAB_LIBRARY = 1, // the systems and the game lists
	TAB_GAME = 2,    // the game that is open (only while there is one)
	TAB_STATS = 3,   // the statistics of what is played: below Home
	TAB_GALLERY = 4, // the gallery of screenshots: below Home
	TAB_APPS = 5,    // the apps: below Home
	TAB_MENU = 6,    // the main menu and its settings pages
	TAB_TASK = 7,    // an installer or a download that runs (see TaskView)
	MAIN_TAB_COUNT
};

// What the person is looking at, finer than the tabs: Home is the tiles; the apps, the statistics and the gallery of
// screenshots are views of their own that hang from it (they come up from below it, as tabs), and the library and the game
// are the other two tabs. The main menu opens in all of them, and what belongs to one of them is in its options (OptionsView).
enum MainScreen
{
	SCREEN_HOME = 0,
	SCREEN_APPS,
	SCREEN_STATS,
	SCREEN_GALLERY,
	SCREEN_LIBRARY,
	SCREEN_GAME
};

// The sections that hang below Home: they come up from under it (a fade is the same for all of them)
inline bool belowHome(MainTab tab) { return tab == TAB_STATS || tab == TAB_GALLERY || tab == TAB_APPS; }

// The ones that are there without the sections too, and give back the one they were opened from
inline bool overTabs(MainTab tab) { return tab == TAB_MENU || tab == TAB_TASK; }

// A view that has a menu of its own: BUTTON_OPTIONS opens it, and the help says so (see ViewController)
class OptionsView
{
public:
	virtual ~OptionsView() { }

	virtual bool hasOptions() const { return true; }
	virtual void openOptions() = 0;
};

// What marks the selected entry, taken from the theme's menu style the way the menus do, and made
// readable: a theme's selector can be transparent or close to its selected text color
unsigned int menuSelectionColor();
unsigned int menuSelectionTextColor();

// The color of the cursor of what is not a menu: the selector of the theme, so it is the same as in the library and the menus
unsigned int cursorColor();

// The share of its brightness a cursor keeps right now: they all breathe at once
float cursorPulse();

// The times of the move between sections (ms). A fade goes to dark and comes back
constexpr float SECTION_SLIDE_TIME = 280.0f;
constexpr int SECTION_FRAME_MAX = 50; // a frame that takes longer (a view that is made, its pictures) delays the move, it does not skip it
constexpr float SECTION_FADE_OUT = 240.0f;
constexpr float SECTION_FADE_WAIT = 40.0f; // (what takes time to be there delays it already, see above)
constexpr float SECTION_FADE_IN = 240.0f;

// How the sections change: "slide", "fade" or "instant", from the list transition of the appearance
// options (it is the one setting of ES for this; "auto" and "fade & slide" slide)
std::string sectionTransitionStyle();

// how dark it is (0 to 1) after those ms of a fade
float sectionFadeOpacity(float elapsed);

// What panels (the dock, the indicators, those of the game) are drawn with: the color of the background
// of the menus, with its own transparency (which a theme can change), and corners rounded by the size
// of the screen
unsigned int menuPanelColor();

// The color of the text of the menus with that opacity (0 to 255): what is laid over a page to make a surface
unsigned int faintText(unsigned int alpha);

// A theme with a light scheme: its menus are lighter than their text
bool lightScheme();

// The same for what is behind the indicators and the help: Home has a background of its own
bool lightScreen();

// The color of the indicators of the system at the top (the controllers, the clock) and of the help at the bottom: light text on
// what is dark and dark on what is light, the same whatever the theme
unsigned int statusTextColor(bool light);
float panelRadius(float height);
void drawPanel(float x, float y, float w, float h, unsigned int color, float radius = -1);

// A card, what holds content: flat, with a shadow and a hairline, as the ones of a theme (what is pressed or has a color of its
// own is drawn with drawRaised)
void drawCard(float x, float y, float w, float h, unsigned int color, float radius = -1);

// A panel that stands out of what is behind it: its shadow, the fill and the volume. Whatever goes on it is drawn after
void drawRaised(Window* window, const Transform4x4f& trans, float x, float y, float w, float h, unsigned int color, float radius);

// What goes behind a few words in the upper left corner of a panel. It begins outside of it: only its last corner is its own, and the
// other ones are cut by the panel, with a stencil
void drawTag(float x, float y, float w, float h, unsigned int color, float radius);

// The fill of the panels that are over a page of the menus: the color of the page, a little lighter, in a light scheme too. The
// ones that are selected or marked have a larger `strength`
unsigned int pagePanelColor(float strength = 1.0f);

// The color towards white by a part of the way (the alpha stays)
unsigned int lighter(unsigned int rgba, float amount);

// How lit a button is (0 to 1), with every frame: much when it is pressed, some under the mouse, and it fades when it is let go
float buttonLight(float light, bool pressed, bool hover, int deltaTime);

// The fill of a button that has no color of its own: the one of the text, faint, and stronger the more lit it is
unsigned int buttonFill(float light);

// A rounded button (or a disc): the shadow, the fill and the volume; the one that is selected or pressed has the outline every cursor has
void drawButton(Window* window, const Transform4x4f& trans, const Renderer::Rect& rect, unsigned int fill, bool selected, bool round = false);

// Light and shade over a shape that was drawn with drawPanel (a highlight along the top, a shadow along the bottom and a
// thin rim), so that it looks a little solid. Drawn with `trans`, over the fill and under whatever goes on the shape.
void drawVolume(Window* window, const Transform4x4f& trans, float x, float y, float w, float h, float radius);

// Where what a page shows begins, under its title
float viewTop();

// What marks the element that has the cursor, the same everywhere: an outline of `uiLine()` with the corners of
// `uiRadius()`. The stroke is as thick in the corners as along the sides (a ring, not a rounded box inside another).
float uiLine();
float uiRadius();

// The top and the bottom of Home and Game fade to white over a light background, and to black over any other: drawn over the background and under everything else
void drawEdgeFades(float width, float height, bool light);
void drawOutline(float x, float y, float w, float h, unsigned int color, float line = -1, float radius = -1);
float outlineReach(); // how far outside of the shape the one with the default line goes

// A soft shadow around a panel that is lit from above, so it falls a little below it: `reach` is how far it spreads at the sides
// (half of that above, and once and a half below) and `strength` (0 to 1) how dark it is at the edge of the panel. Draw it before the panel.
void drawShadow(float x, float y, float w, float h, float radius, float reach = -1, float strength = 0.2f);

#endif // ES_APP_VIEWS_MAIN_TABS_H
