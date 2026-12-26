#pragma once
#ifndef ES_APP_SERVICES_MOBILE_CONFIG_SERVER_H
#define ES_APP_SERVICES_MOBILE_CONFIG_SERVER_H

#include <functional>
#include <memory>
#include <string>
#include <thread>

class Window;
struct MobileConfigState;

namespace httplib { class Server; }

// The page "configure from your phone": a small web page, over HTTPS, to set what is hard to type with a controller
// (the logins of RetroAchievements, the keys of the scrapers).
//
// It is served only while an object of this class is alive: the screen of the QR code (GuiMobileConfig) makes it when it opens and
// deletes it when it closes, and from then on nothing listens on the port. What it serves:
//   - the page (resources/mobileconfig/index.html), a single file with its style and script;
//   - /api/config: what can be set, with what each has now (the secrets are never sent, only whether they have a value);
//   - /api/apply: the changes of the page, which are applied when it asks (its "Save & apply" button).
// Every request has to carry the token of this opening, which is in the address of the QR code and changes each time. The
// certificate is made for each opening, in memory, and is never kept.
class MobileConfigServer
{
public:
	// The port retrobox-console-settings opens in the firewall (retrobox-mobile-firewall)
	static const int PORT = 28087;

	// Whether this machine can offer it: retrobox-console-settings is installed and says it has the mobile-config capability
	static bool isAvailable();

	explicit MobileConfigServer(Window* window);
	~MobileConfigServer();

	MobileConfigServer(const MobileConfigServer&) = delete;
	MobileConfigServer& operator=(const MobileConfigServer&) = delete;

	// Starts serving on this address (the one of the network the phone is in). Returns what went wrong, or nothing.
	std::string start(const std::string& address);

	// Stops serving: the port is closed when this returns. It does not wait for a request that is in flight.
	void stop();

	// The address the QR code has (empty until started)
	std::string url() const { return mUrl; }

	// Called, in the UI thread, with how many settings a request of the page changed
	void setOnApplied(const std::function<void(int)>& onApplied);

private:
	Window* mWindow;
	std::shared_ptr<MobileConfigState> mState;
	std::unique_ptr<httplib::Server> mServer;
	std::thread mThread;
	std::string mUrl;
};

#endif // ES_APP_SERVICES_MOBILE_CONFIG_SERVER_H
