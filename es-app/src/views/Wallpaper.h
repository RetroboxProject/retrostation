#pragma once
#ifndef ES_APP_VIEWS_WALLPAPER_H
#define ES_APP_VIEWS_WALLPAPER_H

#include "GuiComponent.h"
#include "components/ImageComponent.h"

#include <memory>
#include <string>
#include <vector>

// The background of Home and its apps. By default it is a composition: a plain white or black, whichever goes with the
// menu, or one of the colors of the imago theme, with its grid of squares. The user can choose a wallpaper, or have them cycled in order or at random, with a fade between them and,
// if wanted, a Ken Burns effect (a slow zoom and pan) on each. The wallpapers are the images found in
// the folders of wallpapers; the setting keeps the absolute path, so a file from anywhere can be chosen.
//
// Settings (es_settings.cfg): WallpaperMode (default|fixed|random|alphabetical, and system on Android), WallpaperFixed (a path),
// WallpaperFade (ms), WallpaperInterval (s), WallpaperKenBurns (bool, only when cycling).
class WallpaperView : public GuiComponent
{
public:
	WallpaperView(Window* window);

	// Reads the settings again (call it after changing them)
	void reload();

	// The value of WallpaperColor that follows the menu: white under a light one, black under a dark one
	static constexpr const char* AUTO_COLOR = "auto";
	static unsigned int automaticColor();

	// Light backgrounds are the default one in white or light gray; whatever goes over any other is white, and what fades it, black
	static bool lightColor(const std::string& id);
	bool light() const { return !mHasCurrent && lightColor(mColorId); }

	// The color of the default background, at once (the setting is not touched)
	void setColorId(const std::string& id) { mColorId = id; }

	void update(int deltaTime) override;
	void render(const Transform4x4f& parentTrans) override;

	// The folders wallpapers are read from, in order of priority, and the images in them (by name)
	static std::vector<std::string> directories();
	static std::vector<std::string> files();

	// The steps the settings can take
	static const std::vector<int>& fadeSteps();     // ms
	static const std::vector<int>& intervalSteps(); // seconds
	static std::string intervalLabel(int seconds);
	static std::string fadeLabel(int ms);

	enum class Mode { Default, Fixed, Random, Alphabetical, System }; // System: the wallpaper of Android
	static Mode mode();

	// The composition of the default background, also usable under other things
	// (the color: the id of one of the colors of imago, or any other for the automatic one)
	static void renderDefault(const Transform4x4f& trans, float width, float height, const std::string& colorId = "");

private:
	struct Layer
	{
		std::string path;
		std::unique_ptr<ImageComponent> image;
		float age = 0;      // ms since it was shown
		float zoom0 = 1, zoom1 = 1;
		float panX0 = 0, panY0 = 0, panX1 = 0, panY1 = 0; // -1..1 of the room the zoom leaves
		bool vector = false;
	};

	void showFirst();
	void startNext();
	std::string pickNext();
	bool load(Layer& layer, const std::string& path);
	void renderLayer(const Transform4x4f& trans, Layer& layer, unsigned char opacity);

	Mode mMode;
	std::string mFixed;
	std::string mColorId;
	int mFadeMs;
	int mIntervalMs;
	bool mKenBurns;

	std::vector<std::string> mFiles;
	int mIndex;

	Layer mCurrent;
	Layer mNext;
	bool mHasCurrent;
	int mSystemVersion = 0;
	bool mFading;
	float mFadeElapsed;
	float mShown;     // ms the current one has been there
};

#endif // ES_APP_VIEWS_WALLPAPER_H
