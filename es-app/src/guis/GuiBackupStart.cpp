#include "guis/GuiBackupStart.h"
#include "guis/GuiSettings.h"

#include "ApiSystem.h"
#include "components/OptionListComponent.h"
#include "guis/GuiBackup.h"
#include "views/ViewController.h"
#include "utils/StringUtil.h"
#include "LocaleES.h"

GuiBackupStart::GuiBackupStart(Window* window) : GuiSettings(window, _("BACKUP USER DATA"), "-----")
{
	// available backup storage
	std::vector<std::string> availableStorage = ApiSystem::getInstance()->getAvailableBackupDevices();
	moptionsStorage = std::make_shared<OptionListComponent<std::string> >(window, _("TARGET DEVICE"), false);

	for (auto it = availableStorage.begin(); it != availableStorage.end(); it++) {
		if (Utils::String::startsWith((*it), "DEV")) {
			std::vector<std::string> tokens = Utils::String::split((*it), ' ');

			if (tokens.size() >= 3) {
				// concatenat the ending words
				std::string vname = "";
				for (unsigned int i = 2; i < tokens.size(); i++) {
					if (i > 2) vname += " ";
					vname += tokens.at(i);
				}
				moptionsStorage->add(vname, tokens.at(1), false);
			}
		}
		else
			moptionsStorage->add((*it), (*it), false);		
	}	

	if (availableStorage.size() == 0)
		moptionsStorage->add(_("NO DEVICE FOUND"), "", true);
	else
		moptionsStorage->selectFirstItem();
	
	mMenu.addWithLabel(_("TARGET DEVICE"), moptionsStorage);

	mMenu.addButton(_("START"), "start", std::bind(&GuiBackupStart::start, this));
	addBackButton();
}

void GuiBackupStart::start()
{
	if (moptionsStorage->getSelected() != "") 
	{
		mWindow->pushGui(new GuiBackup(mWindow, moptionsStorage->getSelected()));
		delete this;
	}
}
