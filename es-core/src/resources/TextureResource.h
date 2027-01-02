#pragma once
#ifndef ES_CORE_RESOURCES_TEXTURE_RESOURCE_H
#define ES_CORE_RESOURCES_TEXTURE_RESOURCE_H

#include "math/Vector2i.h"
#include "math/Vector2f.h"
#include "resources/ResourceManager.h"
#include "resources/TextureDataManager.h"
#include "resources/TextureData.h"
#include <set>
#include <string>
#include <tuple>

// An OpenGL texture.
// Automatically recreates the texture with renderer deinit/reinit.
class TextureResource : public IReloadable
{
public:
	TextureResource(const std::string& path, bool tile, bool linear, bool dynamic, bool allowAsync, const MaxSizeInfo* maxSize = nullptr);

public:
	static void cancelAsync(std::shared_ptr<TextureResource> texture);

	static std::shared_ptr<TextureResource> get(const std::string& path, bool tile = false, bool linear = false, bool forceLoad = false, bool dynamic = true, bool asReloadable = true, const MaxSizeInfo* maxSize = nullptr, const std::string& shareId = "");
	static void cleanupTextureResourceCache();
	
	void initFromPixels(unsigned char* dataRGBA, size_t width, size_t height);
	void updateFromExternalPixels(unsigned char* dataRGBA, size_t width, size_t height);
	void initFromMemory(const char* file, size_t length);
	void initSVGFromMemory(const char* data, size_t length);

	// For scalable source images in textures we want to set the resolution to rasterize at
	void rasterizeAt(size_t width, size_t height);

	// The texture to draw `texture` at that size with. A vector image has one for each size, shared by all that draw it at that size:
	// with a single one, as big as the biggest needs, the small ones skip pixels of it (the filter only reads the four around a point)
	static std::shared_ptr<TextureResource> atSize(const std::shared_ptr<TextureResource>& texture, float width, float height);

	const Vector2i getSize() const;
	const Vector2f getPhysicalSize() const;

	virtual ~TextureResource();

	bool isLoaded() const;
	bool isTiled() const;
	void setRequired(bool value) const;
	bool isScalable() const;

	bool bind();

	static size_t getTotalMemoryUsage(MemoryUsageType type = MemoryUsageType::Allocated); // returns an approximation of memory used by textures
	size_t getMemoryUsage(MemoryUsageType type = MemoryUsageType::Allocated);

	virtual bool unload();
	virtual void reload() { reload(TextureLoadMode::STANDARD); }

	void reload(TextureLoadMode mode);

	static void clearQueue();
	static int getQueueSize();
	static bool uploadPending(); // see TextureDataManager

	static void cleanupVRAM();

private:
	// mTextureData is used for textures that are not loaded from a file - these ones
	// are permanently allocated and cannot be loaded and unloaded based on resources
	std::shared_ptr<TextureData>		mTextureData;

	// The texture data manager manages loading and unloading of filesystem based textures
	static TextureDataManager		sTextureDataManager;
	bool							mForceLoad;

	typedef std::tuple<std::string, bool, bool, std::string> TextureKeyType;
	TextureKeyType					mKey; // the one it has in the map
	static std::map< TextureKeyType, std::weak_ptr<TextureResource> > sTextureMap; // map of textures, used to prevent duplicate textures
	static std::set<TextureResource*> 	sNonDynamicTextureResources;
};

#endif // ES_CORE_RESOURCES_TEXTURE_RESOURCE_H
