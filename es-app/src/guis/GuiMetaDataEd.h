#pragma once
#ifndef ES_APP_GUIS_GUI_META_DATA_ED_H
#define ES_APP_GUIS_GUI_META_DATA_ED_H

#include "scrapers/Scraper.h"
#include "guis/GuiSettings.h"
#include "MetaData.h"

class ComponentList;
class TextComponent;

class GuiMetaDataEd : public GuiSettings
{
public:
	GuiMetaDataEd(Window* window, MetaDataList* md, const std::vector<MetaDataDecl>& mdd, ScraperSearchParams params, 
		const std::string& header, std::function<void()> savedCallback, std::function<void()> deleteFunc, FileData* file);
	
	bool input(InputConfig* config, Input input) override;

protected:
	void goBack() override { close(false); }

private:
	bool isStatistic(const std::string name);

	bool save();
	void fetch();
	void fetchDone(const ScraperSearchResult& result);
	void close(bool closeAllWindows);

	ScraperSearchParams mScraperParams;

	std::vector< std::shared_ptr<GuiComponent> > mEditors;

	std::vector<MetaDataDecl> mMetaDataDecl;
	MetaDataList* mMetaData;
	std::function<void()> mSavedCallback;
	std::function<void()> mDeleteFunc;

	std::string mScrappedPk2;
};

#endif // ES_APP_GUIS_GUI_META_DATA_ED_H
