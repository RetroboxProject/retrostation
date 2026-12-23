#pragma once
#ifndef ES_APP_SYSTEM_INFO_H
#define ES_APP_SYSTEM_INFO_H

#include <string>
#include <utility>
#include <vector>

// What the machine is, asked of the kernel and of the drivers: the same on every system, without any script
namespace SystemInfo
{
	struct Group
	{
		std::string title;
		std::vector<std::pair<std::string, std::string>> rows; // label (to be translated), value
	};

	// What the driver in use says of itself (see Renderer::getDriverInformation): it can only be asked from the thread that draws
	typedef std::vector<std::pair<std::string, std::string>> Driver;

	// The software, the machine and a group for each graphics card. It loads drivers, which takes a moment: not for the thread
	// that draws
	std::vector<Group> read(const Driver& driver);

	// The version of retrobox-core, or "" when it is not here
	std::string retroboxVersion();
}

#endif // ES_APP_SYSTEM_INFO_H
