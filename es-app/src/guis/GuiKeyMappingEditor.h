#pragma once

#include <string>
#include "guis/GuiSettings.h"
#include "components/MenuComponent.h"
#include "components/ComponentGrid.h"
#include "components/ImageComponent.h"
#include "components/TextComponent.h"
#include "components/ComponentTab.h"
#include "KeyboardMapping.h"

template<typename T>
class OptionListComponent;

class ButtonGlyph;

struct MappingInfo
{
	std::string name;
	std::string dispName;
	std::string icon;
	std::string combination;
};


class GuiKeyMappingEditorEntry : public ComponentGrid
{
public:
	GuiKeyMappingEditorEntry(Window* window, MappingInfo& trigger, KeyMappingFile::KeyMapping& target);
	virtual void setColor(unsigned int color);

private:
	std::shared_ptr<ButtonGlyph>  mImage;
	std::shared_ptr<ButtonGlyph>  mImageCombi;
	std::shared_ptr<TextComponent>  mText;
	std::shared_ptr<TextComponent>  mTargetText;
	std::shared_ptr<TextComponent>  mDescription;

	MappingInfo mMappingInfo;
	KeyMappingFile::KeyMapping mTarget;
};

class GuiKeyMappingEditor : public GuiSettings
{
public:
	GuiKeyMappingEditor(Window* window, IKeyboardMapContainer* mapping, bool editable);

	bool input(InputConfig* config, Input input) override;
	void save();
	void deleteMapping();

	virtual std::vector<HelpPrompt> getHelpPrompts() override;

protected:
	void goBack() override;
	void OnTabChanged(int newIndex) override;

private:
	void initMappingNames();
	void updateHelpPrompts();
	void loadList(bool restoreIndex = true);

	KeyMappingFile					mMapping;

	int								mPlayer;
	std::vector<int>				mPlayers; // of each tab
	bool							mDirty;

	std::vector<MappingInfo>		mMappingNames;

	bool							mEditable;
};
