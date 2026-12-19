// Stand-in for MobileConfigServer.cpp, built with -DNO_OPENSSL=ON.
//
// The phone configuration page is served over HTTPS and needs OpenSSL to make its
// certificate. Without it the page reports itself as unavailable, and the menu
// entry that opens it stays hidden.

#include "services/MobileConfigServer.h"

#include "services/httplib.h"

bool MobileConfigServer::isAvailable()
{
	return false;
}

MobileConfigServer::MobileConfigServer(Window* window) : mWindow(window)
{
}

MobileConfigServer::~MobileConfigServer()
{
}

std::string MobileConfigServer::start(const std::string& /*address*/)
{
	return "The phone configuration page is not available in this build";
}

void MobileConfigServer::stop()
{
}

void MobileConfigServer::setOnApplied(const std::function<void(int)>& /*onApplied*/)
{
}
