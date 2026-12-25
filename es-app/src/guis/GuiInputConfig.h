#pragma once
#ifndef ES_APP_GUIS_GUI_INPUT_CONFIG_H
#define ES_APP_GUIS_GUI_INPUT_CONFIG_H

#include "guis/GuiSettings.h"
#include "utils/VectorEx.h"

class TextComponent;

struct InputConfigStructure
{
	std::string name;
	bool		skippable;
	std::string dispName;
	std::string icon;
};

// The buttons of a controller, one after another: whatever it sends for each one is taken. After that, each of them can be changed
// by itself. Nothing is kept until it is accepted
class GuiInputConfig : public GuiSettings
{
public:
	GuiInputConfig(Window* window, InputConfig* target, const std::function<void()>& okCallback);

	bool input(InputConfig* config, Input input) override;
	void update(int deltaTime) override;
	std::vector<HelpPrompt> getHelpPrompts() override;

protected:
	void goBack() override;

private:
	void setPress(int row);
	void setNotDefined(int row);
	void setText(int row, const std::string& text, bool faint);

	void takeInput(Input input);
	bool assign(Input input, int row);
	void rowDone();
	void accept(const std::function<void()>& okCallback);

	std::vector< std::shared_ptr<TextComponent> > mMappings;

	InputConfig* mTargetConfig;
	const int mTargetDevice; // (the configurations are made again when something is connected)
	int mRow = 0;            // the one that takes what the controller sends, or -1
	bool mAll = true;        // the next one follows

	bool mHoldingInput = false;
	Input mHeldInput;
	int mHeldTime = 0;
	VectorEx<Input> mAllInputs;

	void initInputConfigStructure(InputConfig* target);
	std::vector<InputConfigStructure> GUI_INPUT_CONFIG_LIST;
};

#endif // ES_APP_GUIS_GUI_INPUT_CONFIG_H
