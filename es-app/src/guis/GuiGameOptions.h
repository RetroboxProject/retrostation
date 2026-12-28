#pragma once
#ifndef ES_APP_GUIS_GUI_GAME_OPTIONS_H
#define ES_APP_GUIS_GUI_GAME_OPTIONS_H

#include "guis/GuiSideMenu.h"
#include "components/OptionListComponent.h"
#include "FileData.h"
#include "GuiComponent.h"

class IGameListView;
class SystemData;

class GuiGameOptions : public GuiSideMenu
{
public:
	GuiGameOptions(Window* window, FileData* game);
	virtual ~GuiGameOptions();

	bool input(InputConfig* config, Input input) override;
	virtual std::vector<HelpPrompt> getHelpPrompts() override;

	static std::vector<std::string> gridSizes;

	// Takes a game out of its list and deletes its files (the gallery of screenshots uses it too)
	static void deleteGame(FileData* file);

private:

	inline void addSaveFunc(const std::function<void()>& func) { mSaveFuncs.push_back(func); };		
	void openMetaDataEd();

	// The game is open: it says so, and returns true
	static bool warnIfRunning(Window* window, FileData* file);

	std::string getCustomCollectionName();
	void deleteCollection();

	FileData* mGame;
	SystemData* mSystem;
	IGameListView* getGamelist();

	std::string mRunnerOptions; // what the entry of its emulator, or of the runner of an app, is called (empty: it has none)


	std::vector<std::function<void()>> mSaveFuncs;
	bool mReloadAll;	
};

#endif // ES_APP_GUIS_GUI_GAME_OPTIONS_H
