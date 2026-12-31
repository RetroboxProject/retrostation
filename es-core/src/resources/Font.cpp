#include "resources/Font.h"

#include "renderers/Renderer.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"
#include "Log.h"
#include "math/Misc.h"
#include "LocaleES.h"

#include "ResourceManager.h"
#include "TextureResource.h"
#include "Settings.h"
#include "ImageIO.h"
#include <algorithm>
#include <deque>
#include "math/Transform4x4f.h"

#ifdef HAVE_FRIBIDI
#include <fribidi.h>
#endif

#ifdef WIN32
#include <Windows.h>
#endif

FT_Library Font::sLibrary = NULL;

int Font::getSize() const { return mSize; }

std::map< std::pair<std::string, int>, std::weak_ptr<Font> > Font::sFontMap;
static std::map<unsigned int, std::string> substituableChars;

// The flags (resources/flags) are characters of a text. The themes know them by their number: a new one goes last
static const unsigned int FIRST_FLAG = 0xF300;
static const std::vector<std::string> FLAGS
{
	"au", "br", "ca", "cn", "de", "es", "eu", "fr", "gr", "in", "it", "jp", "kr", "nl", "no", "pt", "ru", "sw", "uk", "us", "wr", "pl",
	"es-an", "es-ar", "es-as", "es-cb", "es-ce", "es-cl", "es-cm", "es-cn", "es-ct", "es-ex", "es-ga", "es-ib", "es-mc", "es-md", "es-ml",
	"es-nc", "es-pv", "es-ri", "es-vc", "es-rep"
};

std::string Font::flag(const std::string& code)
{
	const auto it = std::find(FLAGS.cbegin(), FLAGS.cend(), code);
	return it == FLAGS.cend() ? "" : Utils::String::unicode2Chars(FIRST_FLAG + (unsigned int)(it - FLAGS.cbegin()));
}

Font::FontFace::FontFace(ResourceData&& d, int size) : data(d)
{
	int err = FT_New_Memory_Face(sLibrary, data.ptr.get(), (FT_Long)data.length, 0, &face);
	if (!err)
		FT_Set_Pixel_Sizes(face, 0, size);
	else
		face = nullptr;
}

Font::FontFace::~FontFace()
{
	if(face)
		FT_Done_Face(face);
}

void Font::initLibrary()
{
	if (sLibrary != nullptr)
		return;

	if(FT_Init_FreeType(&sLibrary))
	{
		sLibrary = NULL;
		LOG(LogError) << "Error initializing FreeType!";
	}
}

size_t Font::getMemoryUsage() const
{
	size_t memUsage = 0;
	
	for(auto tex : mTextures)
		memUsage += (tex->textureId != 0 ? tex->textureSize.x() * tex->textureSize.y() * 4 : 0);

	for(auto it = mFaceCache.cbegin(); it != mFaceCache.cend(); it++)
		memUsage += it->second->data.length;

	return memUsage;
}

size_t Font::getTotalMemoryUsage()
{
	size_t total = 0;

	auto it = sFontMap.cbegin();
	while(it != sFontMap.cend())
	{
		if(it->second.expired())
		{
			it = sFontMap.erase(it);
			continue;
		}

		total += it->second.lock()->getMemoryUsage();
		it++;
	}

	return total;
}

Font::Font(int size, const std::string& path, bool menuScaling) : mSize(size), mPath(path)
{
	mSize = size;
	//if(mSize > 160) mSize = 160; // maximize the font size while it is causing issues on linux

	// GPI
	float scale = menuScaling ? Renderer::ScreenSettings::menuFontScale() : Renderer::ScreenSettings::fontScale();
	if (scale > 0.0f && scale != 1.0f)
		mSize = size * scale;

	if (mSize == 0)
		mSize = 2;

	mLoaded = true;
	mMaxGlyphHeight = 0;

	if(!sLibrary)
		initLibrary();

	for (unsigned int i = 0; i < 255; i++)
		mGlyphCacheArray[i] = NULL;

	// The height of the lines is the one of the tallest letter, which is one of these. The rest are drawn when they are asked for: all
	// of them for every font took a few milliseconds each time
	for (const char* c = "$()/@Qj{|}[]\\?f"; *c != 0; c++)
	{
		const Glyph* glyph = getGlyph(*c);
		if (glyph != nullptr)
			mMaxGlyphHeight = std::max(mMaxGlyphHeight, glyph->glyphSize.y());
	}

	clearFaceCache();
}

Font::~Font()
{
	unload();

	for (auto tex : mTextures)
		delete tex;

	mTextures.clear();
}

void Font::reload()
{
	if (mLoaded)
		return;
	
	Renderer::bindTexture(0);
	rebuildTextures();
	clearFaceCache();
	Renderer::bindTexture(0);

	mLoaded = true;
}

bool Font::unload()
{
	if (mLoaded)
	{		
		for (auto tex : mTextures)
			tex->deinitTexture();

		clearFaceCache();

		mLoaded = false;
		return true;
	}

	return false;
}

// Where a font of the interface really is: retrobox-core has them in its tree, and links them in the folder of the paths.
// Without Retrobox, the same style of Noto Sans. Any other path is returned as it is.
static std::string interfaceFont(const std::string& path)
{
#ifndef __ANDROID__
	const std::string dir = UI_FONT_DIR;
	if (!Utils::String::startsWith(path, dir) || Utils::FileSystem::exists(path))
		return path;

	const std::string name = path.substr(dir.size());

	if (const char* root = getenv("RETROBOX_ROOTDIR"))
	{
		const std::string own = std::string(root) + "/share/fonts/" + name;
		if (Utils::FileSystem::exists(own))
			return own;
	}

	if (path == FONT_PATH_CONDENSED)
		return FONT_PATH_FALLBACK;

	if (path == FONT_PATH_MEDIUM) // (a retrobox-core that does not have it yet)
		return interfaceFont(FONT_PATH_REGULAR);

	return Font::getNotoSansPath(path == FONT_PATH_BOLD ? "Bold" : "Regular");
#else
	return path;
#endif
}

std::string Font::boldOf(const std::string& path)
{
	const size_t dot = path.rfind('.');
	if (dot == std::string::npos || path.find('/', dot) != std::string::npos)
		return path;

	const size_t dash = path.rfind('-', dot);
	const bool named = dash != std::string::npos && path.find('/', dash) == std::string::npos;
	const std::string bold = path.substr(0, named ? dash : dot) + "-Bold" + path.substr(dot);
	return ResourceManager::getInstance()->fileExists(bold) ? bold : path;
}

std::shared_ptr<Font> Font::get(int size, const std::string& path, bool menuScaling)
{
	const std::string canonicalPath = Utils::FileSystem::getCanonicalPath(path);

	float scale = menuScaling ? Renderer::ScreenSettings::menuFontScale() : Renderer::ScreenSettings::fontScale();
	int scaledSize = size * scale;

	std::pair<std::string, int> def(canonicalPath.empty() ? getDefaultPath() : canonicalPath, scaledSize);
	auto foundFont = sFontMap.find(def);
	if(foundFont != sFontMap.cend())
	{
		if(!foundFont->second.expired())
			return foundFont->second.lock();
	}

	std::shared_ptr<Font> font = std::shared_ptr<Font>(new Font(size, interfaceFont(def.first), menuScaling));
	sFontMap[def] = std::weak_ptr<Font>(font);
	ResourceManager::getInstance()->addReloadable(font);

	// The last ones stay: many are asked for, dropped and asked for again (the help, with every change of screen), and making one
	// means reading its file and drawing its letters. Never deleted: the window goes before
	static std::deque<std::shared_ptr<Font>>& recent = *new std::deque<std::shared_ptr<Font>>();
	recent.push_back(font);
	if (recent.size() > 8)
		recent.pop_front();

	return font;
}

Font::FontTexture::FontTexture()
{
	textureId = 0;
	textureSize = Vector2i(2048, 512);
	writePos = Vector2i::Zero();
	rowHeight = 0;
}

Font::FontTexture::~FontTexture()
{
	deinitTexture();
}

bool Font::FontTexture::findEmpty(const Vector2i& size, Vector2i& cursor_out)
{
	if(size.x() >= textureSize.x() || size.y() >= textureSize.y())
		return false;

	if(writePos.x() + size.x() >= textureSize.x() && writePos.y() + rowHeight + size.y() + 1 < textureSize.y())
	{
		// row full, but it should fit on the next row
		// move cursor to next row
		writePos = Vector2i(0, writePos.y() + rowHeight + 1); // leave 1px of space between glyphs
		rowHeight = 0;
	}

	if(writePos.x() + size.x() >= textureSize.x() || writePos.y() + size.y() >= textureSize.y())
	{
		// nope, still won't fit
		return false;
	}

	cursor_out = writePos;
	writePos[0] += size.x() + 1; // leave 1px of space between glyphs

	if(size.y() > rowHeight)
		rowHeight = size.y();

	return true;
}

void Font::FontTexture::initTexture()
{
	if (textureId == 0)
	{
		textureId = Renderer::createTexture(Renderer::Texture::ALPHA, true, false, textureSize.x(), textureSize.y(), nullptr);
		if (textureId == 0)
			LOG(LogError) << "FontTexture::initTexture() failed to create texture " << textureSize.x() << "x" << textureSize.y();
	}
}

void Font::FontTexture::deinitTexture()
{
	if(textureId != 0)
	{
		Renderer::destroyTexture(textureId);
		textureId = 0;
	}
}

void Font::getTextureForNewGlyph(const Vector2i& glyphSize, FontTexture*& tex_out, Vector2i& cursor_out)
{
	if(mTextures.size())
	{
		// check if the most recent texture has space
		tex_out = mTextures.back();

		// will this one work?
		if(tex_out->findEmpty(glyphSize, cursor_out))
			return; // yes

		LOG(LogDebug) << "Glyph texture cache full, creating a new texture cache for " << Utils::FileSystem::getFileName(mPath) << " " << mSize << "pt";
	}

	// current textures are full,
	// make a new one
	FontTexture* tex = new FontTexture();

	int x = Math::min(2048, mSize * 64);
	int y = Math::min(2048, Math::max(glyphSize.y(), mSize) + 2) * 1.2;

	tex->textureSize = Vector2i(x, y);
	tex->initTexture();

	tex_out = tex;

	mTextures.push_back(tex);
	
	bool ok = tex_out->findEmpty(glyphSize, cursor_out);
	if(!ok)
	{
		LOG(LogError) << "Glyph too big to fit on a new texture (glyph size > " << tex_out->textureSize.x() << ", " << tex_out->textureSize.y() << ")!";
		delete tex;
		tex_out = NULL;
	}
}

std::string Font::getNotoSansPath(const std::string& style)
{
#ifdef __ANDROID__
	return FONT_PATH_FALLBACK;
#else
	static const char* dirs[] = {
		"/usr/share/fonts/truetype/noto", "/usr/share/fonts/opentype/noto", "/usr/share/fonts/noto",
		"/usr/share/fonts/google-noto", "/usr/share/fonts/google-noto-vf", "/usr/share/fonts/TTF", "/usr/share/fonts/noto-sans" };

	// (fonts-noto-core has no light style, and Fedora installs the variable font, which is drawn in its regular style)
	for (const std::string& name : { "NotoSans-" + style + ".ttf", std::string("NotoSans-Regular.ttf"), std::string("NotoSans[wght].ttf") })
		for (auto dir : dirs)
		{
			const std::string path = std::string(dir) + "/" + name;
			if (Utils::FileSystem::exists(path))
				return path;
		}

	return FONT_PATH_FALLBACK;
#endif
}

std::vector<std::string> getFallbackFontPaths()
{
#ifdef __ANDROID__
	// Nunito covers Latin and Cyrillic. Whatever else is asked for comes from the fonts of the
	// system, which Android keeps one file per script: the ones this device has are used, in this order.
	std::vector<std::string> fallbackFonts =
	{
		":/icons/icons.ttf", // (the icons in the texts: see IconFont.h)
		"/system/fonts/NotoSans-Regular.ttf",       // some ROMs carry the full Noto Sans
		"/system/fonts/Roboto-Regular.ttf",         // Latin extended, Greek, Cyrillic
		"/system/fonts/NotoSansCJK-Regular.ttc",    // japanese, chinese, korean
		"/system/fonts/NotoNaskhArabic-Regular.ttf",
		"/system/fonts/NotoSansHebrew-Regular.ttf",
		"/system/fonts/NotoSansThai-Regular.ttf",
		"/system/fonts/NotoSansDevanagari-Regular.ttf",
		"/system/fonts/NotoSansSymbols-Regular-Subsetted.ttf",
		FONT_PATH_FALLBACK,
		":/fontawesome-webfont.ttf" // (only for the icons that a theme has and the frontend does not)
	};
#else
	std::vector<std::string> fallbackFonts = 
	{
		":/icons/icons.ttf", // (the icons in the texts: see IconFont.h)
		":/DroidSansFallbackFull.ttf",// japanese, chinese, present on Debian
		":/PyeojinGothic-Medium.ttf", // korean font		
		":/Vazirmatn-Regular.ttf", // arabic
		":/Rubik-Regular.ttf" // hebrew (https://fontmeme.com/polices/police-rubik-hebrew public domain)
	};

	// last resort for what the other ones do not have (Latin extended, Cyrillic, Greek...)
	const std::string noto = Font::getNotoSansPath();
	if (!noto.empty())
		fallbackFonts.push_back(noto);
	fallbackFonts.push_back(":/fontawesome-webfont.ttf"); // (only for the icons that a theme has and the frontend does not)
#endif

	std::vector<std::string> paths;

	for (auto font : fallbackFonts)
		if (ResourceManager::getInstance()->fileExists(font))
			paths.push_back(font);

	paths.shrink_to_fit();
	return paths;
}

static std::map<std::string, ResourceData> globalTTFCache;

FT_Face Font::getFaceForChar(unsigned int id)
{
	static const std::vector<std::string> fallbackFonts = getFallbackFontPaths();

	// look through our current font + fallback fonts to see if any have the glyph we're looking for
	for(unsigned int i = 0; i < fallbackFonts.size() + 1; i++)
	{
		auto fit = mFaceCache.find(i);

		if(fit == mFaceCache.cend()) // doesn't exist yet
		{
			// i == 0 -> mPath
			// otherwise, take from fallbackFonts
			const std::string& path = (i == 0 ? mPath : fallbackFonts.at(i - 1));

			auto itCache = globalTTFCache.find(path);
			if (itCache == globalTTFCache.cend())
			{
				ResourceData dataX = ResourceManager::getInstance()->getFileData(path);
				globalTTFCache.insert(std::pair<std::string, ResourceData>(path, dataX));
				itCache = globalTTFCache.find(path);
			}
						
			if (itCache == globalTTFCache.cend())
				continue;

			mFaceCache[i] = std::unique_ptr<FontFace>(new FontFace(ResourceData(itCache->second), mSize));
			fit = mFaceCache.find(i);
		}

		// DroidSansFallbackFull has a bug when handling Korean characters.
		// It is found by name, because the list of fallback fonts is not the same everywhere.
		if (i > 0 && fallbackFonts.at(i - 1) == ":/DroidSansFallbackFull.ttf" && Utils::String::isKorean(id))
			continue;

		if(FT_Get_Char_Index(fit->second->face, id) != 0)
			return fit->second->face;
	}

	// nothing has a valid glyph - return the "real" face so we get a "missing" character
	return mFaceCache.cbegin()->second->face;
}

void Font::clearFaceCache()
{
	mFaceCache.clear();
}

Font::Glyph* Font::getGlyph(unsigned int id)
{
	if (id < 255)
	{
		// FCA Optimisation : array is faster than a map
		// When computing & displaying long descriptions in gamelist views, it can come here textsize*2 times per frame
		Glyph* fastCache = mGlyphCacheArray[id];
		if (fastCache != NULL)
			return fastCache;
	}
	else
	{
		// is it already loaded?
		auto it = mGlyphMap.find(id);
		if (it != mGlyphMap.cend())
			return it->second;
	}

	// nope, need to make a glyph
	FT_Face face = getFaceForChar(id);
	if(!face)
	{
		LOG(LogError) << "Could not find appropriate font face for character " << id << " for font " << mPath;
		return NULL;
	}

	FT_GlyphSlot g = face->glyph;

	if(FT_Load_Char(face, id, FT_LOAD_RENDER))
	{
		LOG(LogError) << "Could not find glyph for character " << id << " for font " << mPath << ", size " << mSize << "!";
		return NULL;
	}

	Vector2i glyphSize(g->bitmap.width, g->bitmap.rows);

	FontTexture* tex = NULL;
	Vector2i cursor;
	getTextureForNewGlyph(glyphSize, tex, cursor);

	// getTextureForNewGlyph can fail if the glyph is bigger than the max texture size (absurdly large font size)
	if(tex == NULL)
	{
		LOG(LogError) << "Could not create glyph for character " << id << " for font " << mPath << ", size " << mSize << " (no suitable texture found)!";
		return NULL;
	}

	// create glyph
	Glyph* pGlyph = new Glyph();
	
	pGlyph->texture = tex;
	pGlyph->texPos = Vector2f((float)cursor.x() / (float)tex->textureSize.x(), (float)cursor.y() / (float)tex->textureSize.y());
	pGlyph->texSize = Vector2f((float)glyphSize.x() / (float)tex->textureSize.x(), (float)glyphSize.y() / (float)tex->textureSize.y());
	pGlyph->advance = Vector2f((float)g->metrics.horiAdvance / 64.0f, (float)g->metrics.vertAdvance / 64.0f);
	pGlyph->bearing = Vector2f((float)g->metrics.horiBearingX / 64.0f, (float)g->metrics.horiBearingY / 64.0f);	
	pGlyph->cursor = cursor;
	pGlyph->glyphSize = glyphSize;

	// upload glyph bitmap to texture
	if (glyphSize.x() > 0 && glyphSize.y() > 0)
		Renderer::updateTexture(tex->textureId, Renderer::Texture::ALPHA, cursor.x(), cursor.y(), glyphSize.x(), glyphSize.y(), g->bitmap.buffer);

	mGlyphMap[id] = pGlyph;

	if (id < 255)
		mGlyphCacheArray[id] = pGlyph;

	// done
	return pGlyph;
}

// completely recreate the texture data for all textures based on mGlyphs information
void Font::rebuildTextures()
{
	// recreate OpenGL textures
	for(auto tex : mTextures)
		tex->initTexture();

	// reupload the texture data
	for(auto it = mGlyphMap.cbegin(); it != mGlyphMap.cend(); it++)
	{
		FT_Face face = getFaceForChar(it->first);
		FT_GlyphSlot glyphSlot = face->glyph;

		// load the glyph bitmap through FT
		FT_Load_Char(face, it->first, FT_LOAD_RENDER);

		Glyph* glyph = it->second;
		
		// upload to texture
		Renderer::updateTexture(glyph->texture->textureId, Renderer::Texture::ALPHA,
			glyph->cursor.x(), glyph->cursor.y(),
			glyph->glyphSize.x(), glyph->glyphSize.y(),
			glyphSlot->bitmap.buffer);
	}
}

void Font::renderSingleGlow(TextCache* cache, const Transform4x4f& parentTrans, float x, float y, bool verticesChanged)
{
	Transform4x4f trans = parentTrans;
	trans.translate(x, y);
	trans.round();
	Renderer::setMatrix(trans);
	renderTextCache(cache, verticesChanged);
}

void Font::renderTextCacheEx(TextCache* cache, const Transform4x4f& parentTrans, unsigned int mGlowSize, unsigned int mGlowColor, Vector2f& mGlowOffset, unsigned char mOpacity)
{
	if ((mGlowColor & 0x000000FF) != 0 && mGlowSize > 0)
	{
		Transform4x4f glowTrans = parentTrans;
		glowTrans.translate(mGlowOffset.x(), mGlowOffset.y());
		glowTrans.round();
		Renderer::setMatrix(glowTrans);

		auto copy = cache->vertexLists;

		cache->setRenderingGlow(true);

		if (mGlowSize == 1 && mGlowOffset == Vector2f::Zero())
		{
			int a = Math::min(0xFF, (mGlowColor & 0xFF) * 2);
			cache->setColor((mGlowColor & 0xFFFFFF00) | (unsigned char)(a * (mOpacity / 255.0)));

			renderSingleGlow(cache, glowTrans, 1, 0);
			renderSingleGlow(cache, glowTrans, 0, 1, false);
			renderSingleGlow(cache, glowTrans, -1, 0, false);
			renderSingleGlow(cache, glowTrans, 0, -1, false);
		}
		else
		{
			cache->setColor((mGlowColor & 0xFFFFFF00) | (unsigned char)((mGlowColor & 0xFF) * (mOpacity / 255.0)));

			int x = -mGlowSize;
			int y = -mGlowSize;

			renderSingleGlow(cache, glowTrans, x, y);

			for (int i = 0; i < 2 * mGlowSize; i++)
				renderSingleGlow(cache, glowTrans, ++x, y, false);

			for (int i = 0; i < 2 * mGlowSize; i++)
				renderSingleGlow(cache, glowTrans, x, ++y, false);

			for (int i = 0; i < 2 * mGlowSize; i++)
				renderSingleGlow(cache, glowTrans, --x, y, false);

			for (int i = 0; i < 2 * mGlowSize; i++)
				renderSingleGlow(cache, glowTrans, x, --y, false);
		}

		cache->setRenderingGlow(false);
		cache->vertexLists = copy;
	}

	auto trans = parentTrans;
	trans.round();
	Renderer::setMatrix(trans);
	renderTextCache(cache);
}

void Font::renderTextCache(TextCache* cache, bool verticesChanged)
{
	if(cache == NULL)
	{
		LOG(LogError) << "Attempted to draw NULL TextCache!";
		return;
	}

	int tex = -1;

	for(auto& vertex : cache->vertexLists)
	{		
		if (vertex.textureIdPtr == nullptr)
			continue;
		
		if (tex != *vertex.textureIdPtr)
		{
			tex = *vertex.textureIdPtr;
			Renderer::bindTexture(tex);			
		}

		if (tex != 0)
		{
			vertex.verts[0].customShader = cache->customShader.path.empty() ? nullptr : &cache->customShader;
			Renderer::drawTriangleStrips(&vertex.verts[0], vertex.verts.size(), Renderer::Blend::SRC_ALPHA, Renderer::Blend::ONE_MINUS_SRC_ALPHA, cache->vertexLists.size() > 1 || verticesChanged);
			vertex.verts[0].customShader = nullptr;
		}
	}

	if (cache->renderingGlow || !verticesChanged)
		return;

	for (auto sub : cache->imageSubstitutes)
	{
		if (sub.texture && sub.texture->bind())
		{
			if (Settings::DebugImage())
				Renderer::drawRect(
					sub.vertex[0].pos.x(), 
					sub.vertex[0].pos.y(), 
					sub.vertex[3].pos.x() - sub.vertex[0].pos.x(),
					sub.vertex[3].pos.x() - sub.vertex[0].pos.x(), 
					0xFF000033, 0xFF000033);

			Renderer::drawTriangleStrips(&sub.vertex[0], 4);
		}
	}
}

void Font::renderGradientTextCache(TextCache* cache, unsigned int colorTop, unsigned int colorBottom, bool horz)
{
	if (cache == NULL)
	{
		LOG(LogError) << "Attempted to draw NULL TextCache!";
		return;
	}

	for (auto it = cache->vertexLists.cbegin(); it != cache->vertexLists.cend(); it++)
	{
		if (*it->textureIdPtr == 0)
			continue;

		std::vector<Renderer::Vertex> vxs;
		vxs.resize(it->verts.size());

		float maxY = -1;

		for (int i = 0; i < it->verts.size(); i += 6)
			if (maxY == -1 || maxY < it->verts[i + 2].pos.y())
				maxY = it->verts[i + 2].pos.y();

		for (int i = 0; i < it->verts.size(); i += 6)
		{
			float topOffset = it->verts[i + 1].pos.y();
			float bottomOffset = it->verts[i + 2].pos.y();
			
			float topPercent = (maxY == 0 ? 1.0 : topOffset / maxY);
			float bottomPercent = (maxY == 0 ? 1.0 : bottomOffset / maxY);

			const unsigned int colorT = Renderer::mixColors(colorTop, colorBottom, topPercent);
			const unsigned int colorB = Renderer::mixColors(colorTop, colorBottom, bottomPercent);
		
			vxs[i + 1] = it->verts[i + 1];
			vxs[i + 1].col = colorT;

			vxs[i + 2] = it->verts[i + 2];
			vxs[i + 2].col = colorB;

			vxs[i + 3] = it->verts[i + 3];
			vxs[i + 3].col = colorT;

			vxs[i + 4] = it->verts[i + 4];
			vxs[i + 4].col = colorB;

			// make duplicates of first and last vertex so this can be rendered as a triangle strip
			vxs[i + 0] = vxs[i + 1];
			vxs[i + 5] = vxs[i + 4];
		}

		Renderer::bindTexture(*it->textureIdPtr);
		Renderer::drawTriangleStrips(&vxs[0], vxs.size());		
	}
}

bool isBidiChar(char c)
{
    return (c & 0xE0) == 0xC0 && (c & 0x10) == 0x10;
}

std::string Font::processRTLText(const std::string& text)
{
#ifdef HAVE_FRIBIDI
    if (text.empty()) return text;

    std::vector<std::string> lines = Utils::String::split(text, '\n', false);
    std::string result;

    for (size_t i = 0; i < lines.size(); ++i)
    {
        const std::string& line = lines[i];

        if (!line.empty())
        {
            size_t len = line.length();

            // 1. Convert UTF-8 to UTF-32 for FriBidi
            std::vector<FriBidiChar> unicode_in(len + 1);
            std::vector<FriBidiChar> unicode_out(len + 1);
            int ulen = fribidi_charset_to_unicode(FRIBIDI_CHAR_SET_UTF8, line.c_str(), len, unicode_in.data());

            // 2. Apply FriBidi for shaping + reorganisation BiDi
            FriBidiParType base_dir = FRIBIDI_PAR_ON; // auto dectect, to apply ponctuation depending on the language
            fribidi_boolean ok = fribidi_log2vis(unicode_in.data(), ulen, &base_dir, unicode_out.data(), nullptr, nullptr, nullptr);

            if(ok)
            {
                // 3. Convert UTF-32 to UTF-8 for es
                std::vector<char> utf8_out(len * 4 + 1);
                int out_len = fribidi_unicode_to_charset(FRIBIDI_CHAR_SET_UTF8, unicode_out.data(), ulen, utf8_out.data());
                result += std::string(utf8_out.data(), out_len);
            }
            else
            {
                result += line;
            }
        }

        if (i < lines.size() - 1)
            result += "\n";
    }

    return result;
#else
    return text;
#endif
}

std::string tryFastBidi(const std::string& text)
{
    std::string ret = "";

    size_t lastCursor = 0;
    size_t i = 0;
    while (i < text.length())
    {
        const char&  c = text[i];
        
        if ((c & 0xE0) == 0xC0)
        {
            if (isBidiChar(c))
            {
                ret.insert(lastCursor, text.substr(i + 1, 1));
                ret.insert(lastCursor, text.substr(i, 1));
                i += 2;
            }
            else
            {
                ret += text[i++];
                ret += text[i++];
                lastCursor = i;
            }
        }
        else if ((c & 0xF0) == 0xE0)
        {
            ret += text[i++];
            ret += text[i++];
            ret += text[i++];
            lastCursor = i;
        }
        else if ((c & 0xF8) == 0xF0)
        {
            ret += text[i++];
            ret += text[i++];
            ret += text[i++];
            ret += text[i++];
            lastCursor = i;
        }
        else
        {
            if (c == 32 && i + 1 < text.length() && isBidiChar(text[i + 1]) && i > 1 && isBidiChar(text[i - 2]))
            {
                ret.insert(lastCursor, text.substr(i, 1));
                i++;
            }
            else
            {
                ret += text[i++];
                lastCursor = i;
            }
        }
    }

    return ret;
}

Vector2f Font::sizeText(const std::string& text, float lineSpacing)
{
	float lineWidth = 0.0f;
	float highestWidth = 0.0f;

	const float lineHeight = getHeight(lineSpacing);

	float y = lineHeight;

	size_t i = 0;
	while(i < text.length())
	{
		unsigned int character = Utils::String::chars2Unicode(text, i); // advances i

		if (substituableChars.find(character) != substituableChars.cend())
		{
			lineWidth += lineHeight;
			continue;
		}

		if(character == '\n')
		{
			if(lineWidth > highestWidth)
				highestWidth = lineWidth;

			lineWidth = 0.0f;
			y += lineHeight;
		}

		Glyph* glyph = getGlyph(character);
		if(glyph)
			lineWidth += glyph->advance.x();
	}

	if(lineWidth > highestWidth)
		highestWidth = lineWidth;

	return Vector2f(highestWidth, y);
}

float Font::getHeight(float lineSpacing) const
{
	return mMaxGlyphHeight * lineSpacing;
}

float Font::getLetterHeight()
{
	Glyph* glyph = getGlyph('S');
	if (glyph != nullptr)
		return glyph->glyphSize.y();

	return mSize;
}

static inline bool isWhiteSpace(unsigned int c)
{
	return c == (unsigned int) ' ' || c == (unsigned int) '\n' || c == (unsigned int) '\t' || c == (unsigned int) '\v' || c == (unsigned int) '\f' || (unsigned int) c == '\r';
}

// Thanks eagle0wl'PR @ Retropie EmulationStation https://github.com/RetroPie/EmulationStation/pull/269/files
// Breaks up a normal string with newlines to make it fit xLen
std::string Font::wrapText(std::string text, float maxWidth)
{
	std::string out;

	int lastCursor = 0;

	while (text.length() > 0)  // find next cut-point
	{
		size_t cursor = 0;
		float lineWidth = 0.0f;
		size_t lastWhiteSpace = 0;
		while (lineWidth < maxWidth && cursor < text.length())
		{
			lastCursor = cursor;
			unsigned int c = Utils::String::chars2Unicode(text, cursor);

			if (c == (unsigned int) '\n' || c == (unsigned int) '\r')
				lineWidth = 0.0f;
			else
			{
				Glyph* glyph = getGlyph(c);
				if (glyph)
					lineWidth += glyph->advance.x();
			}
						
			if (isWhiteSpace(c))
				lastWhiteSpace = cursor;			
		}

		if (cursor == text.length()) // arrived at end of text.
		{
			out += text;
			text.erase();
		}
		else // need to cut at last whitespace or lacking that, the previous cursor.
		{
			size_t cut = (lastWhiteSpace != 0) ? lastWhiteSpace : lastCursor;
			if (cut == 0)
				break;

			out += text.substr(0, cut) + "\n";
			text.erase(0, cut);
			lineWidth = 0.0f;
		}
	}

	return out;
}

Vector2f Font::sizeWrappedText(const std::string& text, float xLen, float lineSpacing)
{
	auto wrapped = wrapText(text, xLen);
	return sizeText(wrapped, lineSpacing);
}

Vector2f Font::getWrappedTextCursorOffset(const std::string& text, float xLen, size_t stop, float lineSpacing)
{
	std::string wrappedText = wrapText(text, xLen);

	float lineWidth = 0.0f;
	float y = 0.0f;

	size_t wrapCursor = 0;
	size_t cursor = 0;
	while(cursor < stop)
	{
		unsigned int wrappedCharacter = Utils::String::chars2Unicode(wrappedText, wrapCursor);
		unsigned int character = Utils::String::chars2Unicode(text, cursor);

		if(wrappedCharacter == '\n' && character != '\n')
		{
			//this is where the wordwrap inserted a newline
			//reset lineWidth and increment y, but don't consume a cursor character
			lineWidth = 0.0f;
			y += getHeight(lineSpacing);

			cursor = Utils::String::prevCursor(text, cursor); // unconsume
			continue;
		}

		if(character == '\n')
		{
			lineWidth = 0.0f;
			y += getHeight(lineSpacing);
			continue;
		}

		Glyph* glyph = getGlyph(character);
		if(glyph)
			lineWidth += glyph->advance.x();
	}

	return Vector2f(lineWidth, y);
}

//=============================================================================================================
//TextCache
//=============================================================================================================

float Font::getNewlineStartOffset(const std::string& text, const unsigned int& charStart, const float& xLen, const Alignment& alignment)
{
	switch(alignment)
	{
	case ALIGN_LEFT:
		return 0;
	case ALIGN_CENTER:
		{
			unsigned int endChar = (unsigned int)text.find('\n', charStart);
			return (xLen - sizeText(text.substr(charStart, endChar != std::string::npos ? endChar - charStart : endChar)).x()) / 2.0f;
		}
	case ALIGN_RIGHT:
		{
			unsigned int endChar = (unsigned int)text.find('\n', charStart);
			return xLen - (sizeText(text.substr(charStart, endChar != std::string::npos ? endChar - charStart : endChar)).x());
		}
	default:
		return 0;
	}
}

TextCache* Font::buildTextCache(const std::string& _text, Vector2f offset, unsigned int color, float xLen, Alignment alignment, float lineSpacing, float cell)
{
	const bool rightToLeft = cell == 0.0f && EsLocale::isRTL();
#ifdef HAVE_FRIBIDI
	std::string text = rightToLeft ? processRTLText(_text) : _text;
#else
	std::string text = rightToLeft ? tryFastBidi(_text) : _text;
#endif
	float x = offset[0] + (xLen != 0 ? getNewlineStartOffset(text, 0, xLen, alignment) : 0);
	
	auto glyph = getGlyph('S');
	float yTop = glyph ? glyph->bearing.y() : 35;
	float yBot = getHeight(lineSpacing);
	float yDecal = (yBot + yTop) / 2.0f;
	float y = offset[1] + (yBot + yTop)/2.0f;

	// vertices by texture
	std::map< FontTexture*, std::vector<Renderer::Vertex> > vertMap;

	std::map<int, int> tabStops;
	int tabIndex = 0;

	if (alignment == ALIGN_LEFT && text.find("\t") != std::string::npos)
	{
		for (auto line : Utils::String::split(text, '\n', true))
		{
			if (line.find("\t") == std::string::npos)
				continue;

			tabIndex = 0;
			int curTab = 0;
			int xpos = x;

			size_t pos = 0;
			while (pos < text.length())
			{
				unsigned int character = Utils::String::chars2Unicode(text, pos); // also advances cursor
				if (character == 0 || character == '\r')
					continue;

				if (substituableChars.find(character) != substituableChars.cend())
				{
					x += yBot;
					continue;
				}

				if (character == '\t')
				{
					auto it = tabStops.find(tabIndex);
					if (it != tabStops.cend())
						it->second = Math::max(it->second, xpos);
					else
						tabStops[tabIndex] = xpos;

					curTab = xpos;
					tabIndex++;
				}

				auto glyph = getGlyph(character);
				if (glyph == NULL)
					continue;

				xpos += glyph->advance.x();
			}
		}
	}

	std::vector<TextImageSubstitute> imageSubstitutes;

	bool inParenthesis = false;
	bool inBlock = false;

	tabIndex = 0;
	size_t cursor = 0;
	while(cursor < text.length())
	{
		unsigned int character = Utils::String::chars2Unicode(text, cursor); // also advances cursor

		auto it = substituableChars.find(character);
		if (it != substituableChars.cend() && ResourceManager::getInstance()->fileExists(it->second))
		{
			auto padding = (yTop / 4.0f);

			// (made at the size that it is drawn at, which has a texture of its own: see ButtonGlyph)
			const MaxSizeInfo mx(yBot - (2.0f * padding), yBot - padding);

			TextImageSubstitute is;
			is.texture = TextureResource::get(it->second, true, true, true, false, true, &mx, std::to_string((int)mx.x()));
			if (is.texture != nullptr)
			{
				Renderer::Rect rect(
					x,
					y - yDecal + padding,
					yBot - (2.0f * padding),
					yBot - padding);

				auto imgSize = is.texture->getPhysicalSize();
				auto sz = ImageIO::adjustPictureSize(Vector2i(imgSize.x(), imgSize.y()), Vector2i(rect.w, rect.h));

				Renderer::Rect rc(
					rect.x + (rect.w / 2.0f) - (sz.x() / 2.0f), 
					rect.y + (rect.h / 2.0f) - (sz.y() / 2.0f),
					sz.x(),
					sz.y());
				
				unsigned int vertexColor = Renderer::convertColor(0xFFFFFF00 | (color & 0xFF));
				
				is.vertex[0] = { { (float) rc.x			, (float) rc.y + rc.h }	, { 0.0f, 0.0f }, vertexColor };
				is.vertex[1] = { { (float) rc.x			, (float) rc.y }		, { 0.0f, 1.0f }, vertexColor };
				is.vertex[2] = { { (float) rc.x + rc.w  , (float) rc.y + rc.h }	, { 1.0f, 0.0f }, vertexColor };
				is.vertex[3] = { { (float) rc.x + rc.w  , (float) rc.y }		, { 1.0f, 1.0f }, vertexColor };

				imageSubstitutes.push_back(is);

				x += yBot - (2.0f*padding);
				continue;
			}
		}

		Glyph* glyph;

		// invalid character
		if (character == 0)
			continue;

		if (character == '\r')
			continue;

		if(character == '\n')
		{
			tabIndex = 0;
			y += getHeight(lineSpacing);
			x = offset[0] + (xLen != 0 ? getNewlineStartOffset(text, (const unsigned int)cursor /* cursor is already advanced */, xLen, alignment) : 0);
			continue;
		}

		if (character == '\t')
		{
			auto it = tabStops.find(tabIndex);
			if (it != tabStops.cend())
			{
				x = it->second + Renderer::getScreenWidth() * 0.01f;
				tabIndex++;
				continue;
			}

			character = ' ';
			tabIndex++;
		}

		if (character == '(')
			inParenthesis = true;
		else if (character == ')')
			inParenthesis = false;

		if (character == '[')
			inBlock = true;
		else if (character == ']')
			inBlock = false;

		glyph = getGlyph(character);
		if(glyph == NULL)
			continue;

		std::vector<Renderer::Vertex>& verts = vertMap[glyph->texture];
		size_t oldVertSize = verts.size();
		verts.resize(oldVertSize + 6);
		Renderer::Vertex* vertices = verts.data() + oldVertSize;

		const float        glyphStartX    = x + glyph->bearing.x();
		const unsigned int convertedColor = Renderer::convertColor(color);

		vertices[1] = { { glyphStartX                                       , y - glyph->bearing.y()                                          }, { glyph->texPos.x(),                      glyph->texPos.y()                      }, convertedColor };
		vertices[2] = { { glyphStartX                                       , y - glyph->bearing.y() + (glyph->glyphSize.y())                 }, { glyph->texPos.x(),                      glyph->texPos.y() + glyph->texSize.y() }, convertedColor };
		vertices[3] = { { glyphStartX + glyph->glyphSize.x()                , y - glyph->bearing.y()                                          }, { glyph->texPos.x() + glyph->texSize.x(), glyph->texPos.y()                      }, convertedColor };
		vertices[4] = { { glyphStartX + glyph->glyphSize.x()                , y - glyph->bearing.y() + (glyph->glyphSize.y())                 }, { glyph->texPos.x() + glyph->texSize.x(), glyph->texPos.y() + glyph->texSize.y() }, convertedColor };

		// round vertices
		for (int i = 1; i < 5; ++i)
		{
			vertices[i].pos.round();

			if (cell == 0.0f && (inParenthesis || inBlock || character == ']' || character == ')'))
				vertices[i].saturation = 0.0f;
			else
				vertices[i].saturation = 1.0f;
		}

		// make duplicates of first and last vertex so this can be rendered as a triangle strip
		vertices[0] = vertices[1];
		vertices[5] = vertices[4];

		// advance
		x += cell != 0.0f ? cell : glyph->advance.x();
	}

	//TextCache::CacheMetrics metrics = { sizeText(text, lineSpacing) };

	TextCache* cache = new TextCache();
	cache->vertexLists.resize(vertMap.size());
	cache->metrics = { sizeText(text, lineSpacing) };
	cache->imageSubstitutes = imageSubstitutes;

	unsigned int i = 0;
	for(auto it = vertMap.cbegin(); it != vertMap.cend(); it++)
	{
		TextCache::VertexList& vertList = cache->vertexLists.at(i);

		vertList.textureIdPtr = &it->first->textureId;
		vertList.verts = it->second;
		i++;
	}

	clearFaceCache();

	return cache;
}

TextCache* Font::buildTextCache(const std::string& text, float offsetX, float offsetY, unsigned int color)
{
	return buildTextCache(text, Vector2f(offsetX, offsetY), color, 0.0f);
}

void TextCache::setColors(unsigned int color, unsigned int extraColor)
{
	const unsigned int convertedColor = Renderer::convertColor(color);
	const unsigned int convertedExtraColor = Renderer::convertColor(extraColor);

	for (auto it = vertexLists.begin(); it != vertexLists.end(); it++)
	{
		for (auto it2 = it->verts.begin(); it2 != it->verts.end(); it2++)
		{
			if (!renderingGlow && it2->saturation == 0)
				it2->col = convertedExtraColor;
			else
				it2->col = convertedColor;
		}
	}

	if (renderingGlow)
		return;

	unsigned int substitColor = Renderer::convertColor(0xFFFFFF00 | (color & 0xFF));

	for (TextImageSubstitute& it : imageSubstitutes)
		for (int i = 0; i < 4; i++)
			it.vertex[i].col = substitColor;
}

void TextCache::setColor(unsigned int color)
{
	const unsigned int convertedColor = Renderer::convertColor(color);

	for (auto it = vertexLists.begin(); it != vertexLists.end(); it++)
		for (auto it2 = it->verts.begin(); it2 != it->verts.end(); it2++)
				it2->col = convertedColor;
	
	if (renderingGlow)
		return;

	unsigned int substitColor = Renderer::convertColor(0xFFFFFF00 | (color & 0xFF));

	for (TextImageSubstitute& it : imageSubstitutes)
		for (int i = 0; i < 4; i++)
			it.vertex[i].col = substitColor;
}

std::shared_ptr<Font> Font::getFromTheme(const ThemeData::ThemeElement* elem, unsigned int properties, const std::shared_ptr<Font>& orig, bool menu)
{
	using namespace ThemeFlags;
	if(!(properties & FONT_PATH) && !(properties & FONT_SIZE))
		return orig;
	
	std::shared_ptr<Font> font;
	int size = (orig ? orig->mSize : FONT_SIZE_MEDIUM);
	std::string path = (orig ? orig->mPath : getDefaultPath());

	float sh = (float) Math::min(menu ? Renderer::getScreenHeight() : Renderer::getScreenHeight(), Renderer::getScreenWidth());
	if(properties & FONT_SIZE && elem->has("fontSize")) 
	{
		if ((int)(sh * elem->get<float>("fontSize")) > 0)
			size = (int)(sh * elem->get<float>("fontSize"));
	}

	if(properties & FONT_PATH && elem->has("fontPath"))
	{
		std::string tmppath = elem->get<std::string>("fontPath");
		if (!tmppath.empty())
			path = tmppath;
	}

	return get(size, path, menu);
}

void Font::OnThemeChanged()
{
	substituableChars.clear();
	for (size_t i = 0; i < FLAGS.size(); i++)
		substituableChars[FIRST_FLAG + i] = ":/flags/" + FLAGS[i] + ".svg";

	auto paths = ResourceManager::getInstance()->getResourcePaths();
	std::reverse(paths.begin(), paths.end());

	for (auto testPath : paths)
	{
		auto fontoverrides = Utils::FileSystem::combine(testPath, "fontoverrides");
		for (auto file : Utils::FileSystem::getDirectoryFiles(fontoverrides))
		{
			if (file.directory || file.hidden)
				continue;

			if (Utils::FileSystem::getLowerExtension(file.path) != ".png")
				continue;

			auto stem = Utils::FileSystem::getStem(file.path);

			auto val = Utils::String::fromHexString(stem);
			if (val >= 0xF000)
			{
				substituableChars.erase(val);
				substituableChars.insert(std::pair<unsigned int, std::string>(val, file.path));
			}
		}
	}
}
