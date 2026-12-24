#pragma once
#ifndef ES_APP_GUIS_GUI_BATOCERA_STORE_H
#define ES_APP_GUIS_GUI_BATOCERA_STORE_H

#include "ApiSystem.h"
#include "guis/GuiDownloader.h"

class GuiBatoceraStore : public GuiDownloader
{
public:
	GuiBatoceraStore(Window* window);

	bool input(InputConfig* config, Input input) override;
	std::vector<HelpPrompt> getHelpPrompts() override;

private:
	enum class Update { NOTHING, PACKAGE_LIST, INSTALLED };

	static std::vector<PacmanPackage> queryPackages(std::vector<std::string>* errors = nullptr);
	void load(Reload what) override;
	void loadPackages(Update update);
	void loadList(bool keepCursor = true);
	void remove(const Content& package) override;
	bool isForThisMachine(const PacmanPackage& package) const;
	void showSearch();

	std::vector<PacmanPackage> mPackages;
	std::vector<std::string> mRepositories; // the tabs
	std::string mTextFilter;
	const std::string mArchitecture;
};

#endif // ES_APP_GUIS_GUI_BATOCERA_STORE_H
