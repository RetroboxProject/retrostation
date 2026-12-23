#include "SystemLoader.h"

#include "CollectionSystemManager.h"
#include "CustomFeatures.h"
#include "Log.h"
#include "PowerSaver.h"
#include "SystemData.h"
#include "romm/RommCatalog.h"
#include "utils/FileSystemUtil.h"
#include "views/UIModeController.h"

SystemLoader::~SystemLoader()
{
	mPool.reset();

	for (SystemData* system : take())
		delete system;
}

bool SystemLoader::open()
{
	UIModeController::getInstance(); // Init UIModeController before loading systems

	const std::string path = SystemData::getConfigPath();
	LOG(LogInfo) << "Loading system config file " << path << "...";

	if (!Utils::FileSystem::exists(path))
	{
		LOG(LogError) << "es_systems.cfg file does not exist!";
		return false;
	}

	mText = Utils::FileSystem::readAllBytes(path);
	if (mText.empty())
	{
		LOG(LogError) << "Could not open es_systems.cfg file!";
		return false;
	}

	pugi::xml_parse_result res = mDocument.load_buffer_inplace(mText.data(), mText.size(), pugi::parse_default);
	if (!res)
	{
		LOG(LogError) << "Could not parse es_systems.cfg file!";
		LOG(LogError) << res.description();
		return false;
	}

	pugi::xml_node systemList = mDocument.child("systemList");
	if (!systemList)
	{
		LOG(LogError) << "es_systems.cfg is missing the <systemList> tag!";
		return false;
	}

	SystemData::loadAdditionnalConfig(systemList);

	// Reads the RomM settings and library snapshot (no-op unless RomM is enabled)
	Romm::RommCatalog::prepare(systemList);

	for (pugi::xml_node system = systemList.child("system"); system; system = system.next_sibling("system"))
	{
		Entry entry;
		entry.node = system;
		entry.name = system.child("fullname").text().get();
		mEntries.push_back(entry);
	}

	if (mEntries.empty())
	{
		LOG(LogError) << "no system found in es_systems.cfg";
		return false;
	}

	CustomFeatures::loadEsFeaturesFile();
	return true;
}

void SystemLoader::load(int index)
{
	mCurrent = index;
	mEntries[index].system = SystemData::loadSystem(mEntries[index].node);
	mDone++;
	PowerSaver::pushRefreshEvent(); // (the main loop may be asleep, and there is something new to show)
}

void SystemLoader::start(int threads)
{
	mPool.reset(new Utils::ThreadPool("SystemLoader", threads));
	mPool->queueWorkItem([] { CollectionSystemManager::get()->loadCollectionSystems(); });

	for (int i = 0; i < (int)mEntries.size(); i++)
		mPool->queueWorkItem([this, i] { load(i); });

	mPool->start();
}

void SystemLoader::run(const std::function<void()>& onProgress)
{
	for (int i = 0; i < (int)mEntries.size(); i++)
	{
		mCurrent = i;
		onProgress();
		load(i);
	}

	CollectionSystemManager::get()->loadCollectionSystems();
}

void SystemLoader::wait(const std::function<void()>& onProgress)
{
	mPool->wait(onProgress);
}

std::string SystemLoader::current() const
{
	return mEntries.empty() ? "" : mEntries[mCurrent].name;
}

float SystemLoader::progress() const
{
	return mEntries.empty() ? 0.0f : (float)mDone / (float)mEntries.size();
}

std::vector<SystemData*> SystemLoader::take()
{
	std::vector<SystemData*> systems;
	for (Entry& entry : mEntries)
		if (entry.system != nullptr)
			systems.push_back(entry.system);

	mEntries.clear();
	return systems;
}
