#pragma once
#ifndef ES_APP_GUIS_GUI_GAME_LIST_FILTER_H
#define ES_APP_GUIS_GUI_GAME_LIST_FILTER_H

#include "guis/GuiSettings.h"
#include "FileFilterIndex.h"
#include <functional>

template<typename T>
class OptionListComponent;
class SystemData;

class GuiGamelistFilter : public GuiSettings
{
public:
	GuiGamelistFilter(Window* window, SystemData* system);
	GuiGamelistFilter(Window* window, FileFilterIndex* filterIndex);

	~GuiGamelistFilter();

private:
	void initializeMenu();
	void applyFilters();
	void resetAllFilters();
	void addFiltersToMenu();
	void addTextFilterToMenu();
	void addSystemFilterToMenu();

	std::map<FilterIndexType, std::shared_ptr< OptionListComponent<std::string> >> mFilterOptions;

	SystemData* mSystem;
	FileFilterIndex* mFilterIndex;

	std::shared_ptr<OptionListComponent<SystemData*>> mSystemFilter;
	std::shared_ptr<GuiComponent> mTextFilter;
};

#endif // ES_APP_GUIS_GUI_GAME_LIST_FILTER_H
