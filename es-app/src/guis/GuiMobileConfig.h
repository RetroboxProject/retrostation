#pragma once
#ifndef ES_APP_GUIS_GUI_MOBILE_CONFIG_H
#define ES_APP_GUIS_GUI_MOBILE_CONFIG_H

#include "GuiComponent.h"
#include "components/PageHeader.h"
#include "services/MobileConfigServer.h"

#include <memory>
#include <string>
#include <vector>

// The screen of "configure from your phone": the QR code of the address of the page, which only exists while this screen does
// (the server of the page is made when it opens and deleted when it closes).
class GuiMobileConfig : public GuiComponent
{
public:
	// Whether the machine offers it (see MobileConfigServer::isAvailable)
	static bool isAvailable();

	// Starts the page and shows its code; says why if it could not (no network, the port taken)
	static void show(Window* window);

	bool input(InputConfig* config, Input input) override;
	bool accept() override;
	void render(const Transform4x4f& parentTrans) override;
	std::vector<HelpPrompt> getHelpPrompts() override;

private:
	GuiMobileConfig(Window* window, std::unique_ptr<MobileConfigServer> server);

	void buildCode();
	void close();

	PageHeader mHeader;
	std::unique_ptr<MobileConfigServer> mServer;
	std::vector<bool> mModules; // the modules of the code, row by row
	int mCodeSize;
	std::string mStatus;
};

#endif // ES_APP_GUIS_GUI_MOBILE_CONFIG_H
