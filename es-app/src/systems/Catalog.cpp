#include "systems/Catalog.h"

#include "HttpReq.h"
#include "Log.h"
#include "Paths.h"
#include "Settings.h"
#include "resources/ResourceManager.h"
#include "utils/FileSystemUtil.h"

#include <pugixml.hpp>

#include <chrono>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>

namespace
{
	const int FORMAT = 1; // the one that is known here: one of another is as if it was not there

	// The one that was downloaded, or that Retrobox wrote
	std::string herePath()
	{
		return Paths::getUserEmulationStationPath() + "/catalog.xml";
	}

	std::string readFile(const std::string& path)
	{
		std::ifstream stream(path, std::ios::in | std::ios::binary);
		std::stringstream content;
		content << stream.rdbuf();
		return content.str();
	}

	// When it was made, in seconds: 0 if it cannot be used
	long long versionOf(const std::string& text)
	{
		pugi::xml_document doc;
		if (!doc.load_buffer(text.data(), text.size()))
			return 0;

		const pugi::xml_node list = doc.child("systemList");
		if (list.attribute("format").as_int() != FORMAT || !list.child("system") || !list.child("emulator"))
			return 0;

		return list.attribute("version").as_llong();
	}

	const long BEHIND_TIMEOUT = 60000;
	std::mutex sSaving;

	void download(const std::string& url, long timeout, const std::function<void()>& onWait)
	{
		HttpReqOptions options;
		options.verifySsl = true; // (it says what is started)
		options.acceptCompressed = true;
		options.connectTimeout = timeout;
		HttpReq request(url, &options);

		const auto limit = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout);
		while (request.status() == HttpReq::REQ_IN_PROGRESS && std::chrono::steady_clock::now() < limit)
		{
			if (onWait)
				onWait();

			std::this_thread::sleep_for(std::chrono::milliseconds(20));
		}

		if (request.status() == HttpReq::REQ_IN_PROGRESS)
		{
			LOG(LogWarning) << "Catalog: the network takes too long: the one that there is stays";
			return;
		}

		if (request.status() != HttpReq::REQ_SUCCESS)
		{
			LOG(LogWarning) << "Catalog: it cannot be downloaded: " << request.getErrorMsg();
			return;
		}

		const std::string text = request.getContent();
		const long long version = versionOf(text);
		std::lock_guard<std::mutex> lock(sSaving);
		if (version <= versionOf(Catalog::text()))
		{
			LOG(LogInfo) << "Catalog: " << (version == 0 ? "the one that is published cannot be used here" : "it is the last one");
			return;
		}

		const std::string path = herePath(), temporary = path + ".tmp";
		std::ofstream stream(temporary, std::ios::out | std::ios::trunc | std::ios::binary);
		stream << text;
		stream.close();

		if (stream && Utils::FileSystem::renameFile(temporary, path))
			LOG(LogInfo) << "Catalog: there is a new one, " << version;
		else
			Utils::FileSystem::removeFile(temporary);
	}
}

std::string Catalog::text()
{
	const std::string here = readFile(herePath());
	if (Paths::isRetrobox())
		return here;

	const std::string own = readFile(ResourceManager::getInstance()->getResourcePath(":/catalog.xml"));
	return !here.empty() && versionOf(here) > versionOf(own) ? here : own;
}

void Catalog::update(long timeout, const std::function<void()>& onWait)
{
	const std::string url = Settings::getInstance()->getString("CatalogUrl");
	if (!url.empty())
		download(url, timeout, onWait);
}

void Catalog::updateBehind()
{
	std::thread([] { update(BEHIND_TIMEOUT); }).detach();
}
