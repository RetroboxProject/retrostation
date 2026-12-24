#pragma once
#ifndef ES_APP_GUIS_GUI_THEME_INSTALLER_H
#define ES_APP_GUIS_GUI_THEME_INSTALLER_H

#include "ApiSystem.h"
#include "guis/GuiDownloader.h"

class GuiThemeInstaller : public GuiDownloader
{
public:
	GuiThemeInstaller(Window* window);

	void OnContentInstalled(int contentType, std::string contentName, bool success) override;

private:
	void load(Reload what) override;
	void loadList();
	void remove(const Content& theme) override;

	std::vector<BatoceraTheme> mThemes;
};

#endif // ES_APP_GUIS_GUI_THEME_INSTALLER_H
