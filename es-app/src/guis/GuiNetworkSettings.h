#pragma once

#if defined(HAVE_NETWORKMANAGER)

#include "guis/GuiSettings.h"

// NETWORK SETTINGS on a desktop Linux: Wi-Fi (radio, current network, list of networks)
// and Ethernet (status, connect/disconnect), all through NetworkManager; also XDP's
// DNS over TLS as a toggle, when the machine has retrobox-xdp-dns.
class GuiNetworkSettings : public GuiSettings
{
public:
	// autoSel: row to leave the cursor on when the screen is rebuilt (0 = first)
	GuiNetworkSettings(Window* window, int autoSel = 0);

private:
	void reopen(int autoSel);
	void runEthernet(const std::string& devicePath, bool connect, int autoSel);
	void runXdpDns(bool enable, int autoSel);
};

#endif
