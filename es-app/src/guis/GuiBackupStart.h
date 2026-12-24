#pragma once

#include "guis/GuiSettings.h"

template<typename T>
class OptionListComponent;

class GuiBackupStart : public GuiSettings
{
public:
	GuiBackupStart(Window* window);

private:
	void start();

	std::shared_ptr< OptionListComponent<std::string> >moptionsStorage;
};
