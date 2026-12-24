#pragma once

#include "ApiSystem.h"
#include "guis/GuiSettings.h"

class GuiBios : public GuiSettings
{
public:
	static void show(Window* window);

protected:
	GuiBios(Window* window, const std::vector<BiosSystem>& bioses);

	void OnTabChanged(int /*newIndex*/) override { loadList(); }

private:
	void refresh();
	void loadList();

	std::vector<BiosSystem> mBios;
};
