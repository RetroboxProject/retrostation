#include "systems/Catalog.h"

#include "HttpReq.h"
#include "Log.h"
#include "Paths.h"
#include "Settings.h"
#include "resources/ResourceManager.h"
#include "utils/FileSystemUtil.h"

#include <pugixml.hpp>

#include <fstream>
#include <sstream>
#include <thread>

namespace
{
	const int FORMAT = 1; // the one that is known here: one of another is as if it was not there

	std::string downloadedPath()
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

	void download(const std::string& url)
	{
		HttpReqOptions options;
		options.verifySsl = true; // (it says what is started)
		options.acceptCompressed = true;
		HttpReq request(url, &options);
		if (!request.wait())
		{
			LOG(LogWarning) << "Catalog: it cannot be downloaded: " << request.getErrorMsg();
			return;
		}

		const std::string text = request.getContent();
		const long long version = versionOf(text);
		if (version <= versionOf(Catalog::text()))
		{
			LOG(LogInfo) << "Catalog: " << (version == 0 ? "the one that is published cannot be used here" : "it is the last one");
			return;
		}

		const std::string path = downloadedPath(), temporary = path + ".tmp";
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
	const std::string own = readFile(ResourceManager::getInstance()->getResourcePath(":/catalog.xml"));
	const std::string downloaded = readFile(downloadedPath());
	return !downloaded.empty() && versionOf(downloaded) > versionOf(own) ? downloaded : own;
}

void Catalog::update()
{
	const std::string url = Settings::getInstance()->getString("CatalogUrl");
	if (!url.empty())
		std::thread([url] { download(url); }).detach();
}
