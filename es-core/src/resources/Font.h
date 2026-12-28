#pragma once
#ifndef ES_CORE_RESOURCES_FONT_H
#define ES_CORE_RESOURCES_FONT_H

#include "math/Vector2f.h"
#include "math/Vector2i.h"
#include "renderers/Renderer.h"
#include "resources/ResourceManager.h"
#include "ThemeData.h"
#include <ft2build.h>
#include FT_FREETYPE_H
#include <vector>
#include <unordered_map>

class TextCache;
class TextureResource;

#define FONT_SIZE_MINI ((unsigned int)(0.030f * Math::min((int)Renderer::getScreenHeight(), (int)Renderer::getScreenWidth())))
#define FONT_SIZE_SMALL ((unsigned int)(0.035f * Math::min((int)Renderer::getScreenHeight(), (int)Renderer::getScreenWidth())))
#define FONT_SIZE_MEDIUM ((unsigned int)(0.045f * Math::min((int)Renderer::getScreenHeight(), (int)Renderer::getScreenWidth())))
#define FONT_SIZE_LARGE ((unsigned int)(0.085f * Math::min((int)Renderer::getScreenHeight(), (int)Renderer::getScreenWidth())))

// The fonts of the interface: Nunito, and its condensed companion. Android bundles them; on the desktop retrobox-core
// installs them, and Noto Sans takes their place without it (see interfaceFont in Font.cpp).
#ifdef __ANDROID__
#define UI_FONT_DIR ":/"
#else
#define UI_FONT_DIR "/usr/local/share/retrobox/fonts/"
#endif
#define FONT_PATH_REGULAR UI_FONT_DIR "Nunito-Regular.ttf" // the small texts, that are under the others
#define FONT_PATH_MEDIUM UI_FONT_DIR "Nunito-Medium.ttf"
#define FONT_PATH_BOLD UI_FONT_DIR "Nunito-Bold.ttf"
#define FONT_PATH_CONDENSED UI_FONT_DIR "RetroboxCondensed-Regular.ttf"

// The only text font that is bundled everywhere: for when the system has no Noto Sans
#define FONT_PATH_FALLBACK ":/NotoSans-Condensed.ttf"

enum Alignment
{
	ALIGN_LEFT = 0,
	ALIGN_CENTER = 1, // centers both horizontally and vertically
	ALIGN_RIGHT = 2,
	ALIGN_TOP = 3,
	ALIGN_BOTTOM = 4
};


//A TrueType Font renderer that uses FreeType and OpenGL.
//The library is automatically initialized when it's needed.
class Font : public IReloadable
{
public:
	static void initLibrary();

	static std::shared_ptr<Font> get(int size, const std::string& path = getDefaultPath(), bool menuScaling = false);
	static void OnThemeChanged();

	// The character of a flag, by its code ("" if there is none)
	static std::string flag(const std::string& code);

	// The bold of the family of a font, if it is beside it (Nunito-Regular.ttf or Nunito.ttf, Nunito-Bold.ttf): otherwise, the same one
	static std::string boldOf(const std::string& path);

	virtual ~Font();

	Vector2f sizeText(const std::string& text, float lineSpacing = 1.5f); // Returns the expected size of a string when rendered.  Extra spacing is applied to the Y axis.
	TextCache* buildTextCache(const std::string& text, float offsetX, float offsetY, unsigned int color);
	// `cell`: the width that every character takes, as in a terminal (0: its own)
	TextCache* buildTextCache(const std::string& text, Vector2f offset, unsigned int color, float xLen, Alignment alignment = ALIGN_LEFT, float lineSpacing = 1.5f, float cell = 0.0f);
	
	void renderTextCache(TextCache* cache, bool verticesChanged = true);
	void renderTextCacheEx(TextCache* cache, const Transform4x4f& parentTrans, unsigned int mGlowSize, unsigned int mGlowColor, Vector2f& mGlowOffset, unsigned char mOpacity = 255);

	void renderGradientTextCache(TextCache* cache, unsigned int colorTop, unsigned int colorBottom, bool horz = false);
	
	std::string wrapText(std::string text, float xLen); // Inserts newlines into text to make it wrap properly.
	Vector2f sizeWrappedText(const std::string& text, float xLen, float lineSpacing = 1.5f); // Returns the expected size of a string after wrapping is applied.
	Vector2f getWrappedTextCursorOffset(const std::string& text, float xLen, size_t cursor, float lineSpacing = 1.5f); // Returns the position of of the cursor after moving "cursor" characters.

	float getHeight(float lineSpacing = 1.5f) const;
	float getLetterHeight();

	bool unload() override;
	void reload() override;

	int getSize() const;
	inline const std::string& getPath() const { return mPath; }

	// Noto Sans (package fonts-noto-core) in a style ("Regular", "Light", "Bold"): the fallback for missing glyphs, and for
	// the fonts of the interface. The bundled condensed one when it is not installed.
	static std::string getNotoSansPath(const std::string& style = "Regular");

	inline static const char* getDefaultPath() { return FONT_PATH_MEDIUM; }

	static std::shared_ptr<Font> getFromTheme(const ThemeData::ThemeElement* elem, unsigned int properties, const std::shared_ptr<Font>& orig, bool menu = false);

	size_t getMemoryUsage() const; // returns an approximation of VRAM used by this font's texture (in bytes)
	static size_t getTotalMemoryUsage(); // returns an approximation of total VRAM used by font textures (in bytes)

	static std::string processRTLText(const std::string& text);

private:
	void renderSingleGlow(TextCache* cache, const Transform4x4f& parentTrans, float x, float y, bool verticesChanged = true);

	static FT_Library sLibrary;
	static std::map< std::pair<std::string, int>, std::weak_ptr<Font> > sFontMap;

	Font(int size, const std::string& path, bool menuScaling = false);

	class FontTexture
	{
	public:
		unsigned int textureId;
		Vector2i textureSize;

		Vector2i writePos;
		int rowHeight;

		FontTexture();
		~FontTexture();
		bool findEmpty(const Vector2i& size, Vector2i& cursor_out);

		// you must call initTexture() after creating a FontTexture to get a textureId
		void initTexture(); // initializes the OpenGL texture according to this FontTexture's settings, updating textureId
		void deinitTexture(); // deinitializes the OpenGL texture if any exists, is automatically called in the destructor
	};

	struct FontFace
	{
		const ResourceData data;
		FT_Face face;

		FontFace(ResourceData&& d, int size);
		virtual ~FontFace();
	};

	void rebuildTextures();

	std::vector<FontTexture*> mTextures;

	void getTextureForNewGlyph(const Vector2i& glyphSize, FontTexture*& tex_out, Vector2i& cursor_out);

	std::map< unsigned int, std::unique_ptr<FontFace> > mFaceCache;
	FT_Face getFaceForChar(unsigned int id);
	void clearFaceCache();

	struct Glyph
	{
		FontTexture* texture;
		
		Vector2f texPos;
		Vector2f texSize; // in texels!

		Vector2f advance;
		Vector2f bearing;

		Vector2i cursor;
		Vector2i glyphSize;
	};

	Glyph* mGlyphCacheArray[255]; // used to cache 255 first chars
	std::unordered_map<unsigned int, Glyph*> mGlyphMap;

	Glyph* getGlyph(unsigned int id);

	int mMaxGlyphHeight;
	
	int mSize;
	const std::string mPath;
	bool mLoaded;

	float getNewlineStartOffset(const std::string& text, const unsigned int& charStart, const float& xLen, const Alignment& alignment);

	friend TextCache;
};

struct TextImageSubstitute
{
	//Vector2f pos;
	//Vector2f size;
	// unsigned int character;

	Renderer::Vertex vertex[4];
	std::shared_ptr<TextureResource> texture;
};

// Used to store a sort of "pre-rendered" string.
// When a TextCache is constructed (Font::buildTextCache()), the vertices and texture coordinates of the string are calculated and stored in the TextCache object.
// Rendering a previously constructed TextCache (Font::renderTextCache) every frame is MUCH faster than rebuilding one every frame.
// Keep in mind you still need the Font object to render a TextCache (as the Font holds the OpenGL texture), and if a Font changes your TextCache may become invalid.
class TextCache
{
protected:

	struct VertexList
	{
		std::vector<Renderer::Vertex> verts;
		unsigned int* textureIdPtr; // this is a pointer because the texture ID can change during deinit/reinit (when launching a game)
	};

	std::vector<VertexList> vertexLists;
	std::vector<TextImageSubstitute> imageSubstitutes;
	bool renderingGlow;

	Renderer::ShaderInfo customShader;

public:
	TextCache()
	{
		renderingGlow = false;
	}

	struct CacheMetrics
	{
		Vector2f size;
	} metrics;

	void setColor(unsigned int color);
	void setColors(unsigned int color, unsigned int extraColor);

	void setRenderingGlow(bool glow) { renderingGlow = glow; }
	void setCustomShader(Renderer::ShaderInfo* shader) { if (shader == nullptr) customShader.path = ""; else customShader = *shader; }

	friend Font;
};

#endif // ES_CORE_RESOURCES_FONT_H
