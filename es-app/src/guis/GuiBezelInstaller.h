#pragma once
#ifndef ES_APP_GUIS_GUI_BEZEL_INSTALLER_H
#define ES_APP_GUIS_GUI_BEZEL_INSTALLER_H

#include "ApiSystem.h"
#include "guis/GuiDownloader.h"

class GuiBezelInstaller : public GuiDownloader
{
public:
	GuiBezelInstaller(Window* window);

	void OnContentInstalled(int contentType, std::string contentName, bool success) override;

private:
	void load(Reload what) override;
	void loadList();
	void remove(const Content& bezel) override;

	std::vector<BatoceraBezel> mBezels;
};

#endif // ES_APP_GUIS_GUI_BEZEL_INSTALLER_H
