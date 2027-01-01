#pragma once

#include "GuiComponent.h"
#include "Window.h"
#include "components/ImageGridComponent.h"
#include "utils/ThreadPool.h"

class ThemeData;
class VideoComponent;

class GuiImageViewer : public GuiComponent
{
public:
	static void showPdf(Window* window, const std::string imagePath);
	static void showCbz(Window* window, const std::string imagePath);
	static void showImage(Window* window, const std::string imagePath, bool zoomSingleFile = false);
	static void showImages(Window* window, std::vector<std::string>& images);
	// ... opened on one of them
	static void showImages(Window* window, std::vector<std::string>& images, const std::string& selected);

	GuiImageViewer(Window* window, bool linearSmooth = false);
	~GuiImageViewer();

	bool input(InputConfig* config, Input input) override;
	bool accept() override;
	void update(int deltaTime) override;
	virtual std::vector<HelpPrompt> getHelpPrompts() override;

	void add(const std::string imagePath);
	void setCursor(const std::string imagePath);

protected:
	void loadPdf(const std::string& imagePath);
	void loadCbz(const std::string& imagePath);
	void loadImages(std::vector<std::string>& images);
	void tap(int x, int y);

	ImageGridComponent<std::string> mGrid;
	std::shared_ptr<ThemeData> mTheme;
	std::string mPdf;

	Utils::ThreadPool* mPdfThreads;
	std::string mInitialImage;
	float mPinchApart; // how far apart two fingers were put on it; 0 without them, -1 once they have opened a page
};

class GuiVideoViewer : public GuiComponent
{
public:
	static void playVideo(Window* window, const std::string videoPath);

	GuiVideoViewer(Window* window, const std::string& path);
	~GuiVideoViewer();

	bool input(InputConfig* config, Input input) override;
	bool accept() override;

protected:
	VideoComponent*		mVideo;
};