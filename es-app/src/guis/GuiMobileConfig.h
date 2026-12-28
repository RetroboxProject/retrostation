#pragma once
#ifndef ES_APP_GUIS_GUI_MOBILE_CONFIG_H
#define ES_APP_GUIS_GUI_MOBILE_CONFIG_H

#include "services/MobileConfigServer.h"
#include "views/PageView.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

class TextComponent;

// The screen of "configure from your phone": the QR code of the address of the page, which only exists while this screen does
// (the server of the page is made when it opens and deleted when it closes).
class GuiMobileConfig : public PageView
{
public:
	// Whether the machine offers it (see MobileConfigServer::isAvailable)
	static bool isAvailable();

	// Starts the page and shows its code; says why if it could not (no network, the port taken)
	static void show(Window* window);

	bool input(InputConfig* config, Input input) override;
	bool accept() override;
	std::vector<HelpPrompt> getHelpPrompts() override;

protected:
	void onSizeChanged() override;
	void renderPage(const Transform4x4f& trans) override;

private:
	GuiMobileConfig(Window* window, std::unique_ptr<MobileConfigServer> server);

	void buildCode();
	void layoutTexts();

	std::unique_ptr<MobileConfigServer> mServer;
	std::vector<bool> mModules; // the modules of the code, row by row
	int mCodeSize;
	std::mutex mStatusMutex;
	std::string mStatus;
	std::atomic<bool> mStatusDirty{ false };
	std::unique_ptr<TextComponent> mHintText;
	std::unique_ptr<TextComponent> mStatusText;
	std::unique_ptr<TextComponent> mAddressText;
};

#endif // ES_APP_GUIS_GUI_MOBILE_CONFIG_H
