#include "guis/GuiBios.h"

#include "ApiSystem.h"
#include "views/ViewController.h"
#include "SystemData.h"
#include "LocaleES.h"
#include "components/MultiLineMenuEntry.h"
#include "GuiLoading.h"
#include "guis/GuiMsgBox.h"
#include "SystemConf.h"

#include <cstring>

void GuiBios::show(Window* window)
{
	window->pushGui(new GuiLoading<std::vector<BiosSystem>>(window, _("PLEASE WAIT"),
		[](auto gui) { return ApiSystem::getInstance()->getBiosInformations(); },
		[window](std::vector<BiosSystem> ra) 
	{ 
		if (ra.size() == 0)
			window->pushGui(new GuiMsgBox(window, _("NO MISSING BIOS FILES"), _("OK")));
		else
			window->pushGui(new GuiBios(window, ra)); 
	}));
}

GuiBios::GuiBios(Window* window, const std::vector<BiosSystem>& bioses)
	: GuiSettings(window, _("MISSING BIOS CHECK"), "-----", nullptr, false, true), mBios(bioses)
{
	mMenu.setUpdateType(ComponentListFlags::UpdateType::UPDATE_ALWAYS);
	addTab(_("Installed systems"));
	addTab(_("All"));
	mMenu.addButton(_("REFRESH"), _("refresh"), [this] { refresh(); });
	addBackButton();

	loadList();
}

void GuiBios::refresh()
{
	mWindow->pushGui(new GuiLoading<std::vector<BiosSystem>>(mWindow, _("PLEASE WAIT"),
		[](auto gui) { return ApiSystem::getInstance()->getBiosInformations(); },
		[this](std::vector<BiosSystem> ra) { mBios = ra; loadList(); }));
}

void GuiBios::loadList()
{
#define INVALID_ICON _U("\uF071")
#define MISSING_ICON _U("\uF127")
	
	auto theme = ThemeData::getMenuTheme();

	mMenu.clear();

	if (mBios.size() == 0)
	{
		auto theme = ThemeData::getMenuTheme();
		std::shared_ptr<Font> font = theme->Text.font;
		unsigned int color = theme->Text.color;

		ComponentListRow row;
		auto text = std::make_shared<TextComponent>(mWindow, _("NO MISSING BIOS"), font, color);
		if (EsLocale::isRTL())
			text->setHorizontalAlignment(Alignment::ALIGN_RIGHT);

		row.addElement(text, true);

		mMenu.addRow(row, false, false);
	}

	for (auto systemBiosData : mBios)
	{
		ComponentListRow row;

		std::string name = Utils::String::proper(systemBiosData.name); // systemBiosData.name;

		bool isKnownSystem = false;

		for (auto sys : SystemData::sSystemVector)
		{
			if (sys->getName() == systemBiosData.name)
			{
				isKnownSystem = true;
				name = sys->getFullName();
			}
		}

		if (!isKnownSystem && getTabIndex() == 0)
			continue;
		
		mMenu.addGroup(name, true, false);

		for (auto biosFile : systemBiosData.bios)
		{
			auto theme = ThemeData::getMenuTheme();

			ComponentListRow row;

			auto icon = std::make_shared<TextComponent>(mWindow);
			icon->setText(biosFile.status == "INVALID" ? INVALID_ICON : MISSING_ICON);
			icon->setColor(theme->Text.color);
			icon->setFont(theme->Text.font);
			icon->setSize(theme->Text.font->getLetterHeight() * 1.5f, 0);
			row.addElement(icon, false);

			auto spacer = std::make_shared<GuiComponent>(mWindow);
			spacer->setSize(14, 0);
			row.addElement(spacer, false);

			std::string status = _(biosFile.status.c_str()) + std::string(biosFile.md5.empty() || biosFile.md5 == "-" ? "" : " - MD5: " + biosFile.md5);

			auto line = std::make_shared<MultiLineMenuEntry>(mWindow, biosFile.path, status);
			row.addElement(line, true);

			mMenu.addRow(row, false, false);
		}
	}

	mMenu.updateSize();
}
