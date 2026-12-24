#pragma once

#include "guis/GuiSettings.h"
#include "ApiSystem.h"

template<typename T>
class OptionListComponent;

class GuiFileBrowser : public GuiSettings, public FileBrowserTypes
{
public:
	GuiFileBrowser(Window* window, const std::string startPath, const std::string selectedFile, FileTypes types = FileTypes::IMAGES, const std::function<void(const std::string&)>& okCallback = nullptr, const std::string& title = "");

	bool input(InputConfig* config, Input input) override;
	virtual std::vector<HelpPrompt> getHelpPrompts() override;

private:
	void onOk(const std::string& path);
	void navigateTo(const std::string path);


	std::string mCurrentPath;
	std::string mSelectedFile;
	FileTypes   mTypes;

	std::function<void(const std::string&)> mOkCallback;
};
