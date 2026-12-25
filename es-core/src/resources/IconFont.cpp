#include "resources/IconFont.h"

#include "Log.h"
#include "resources/ResourceManager.h"
#include "utils/StringUtil.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H

#include <algorithm>
#include <cmath>
#include <mutex>
#include <vector>

static const std::string FOLDER = ":/icons/";
static const std::string EXTENSION = ".svg";

// (its own library: the textures are loaded in several threads, and the one of the texts is only for the main one)
static std::mutex sMutex;

static FT_Face openFace()
{
	static const ResourceData data = ResourceManager::getInstance()->getFileData(FOLDER + "icons.ttf"); // (FreeType reads from it)
	static FT_Library library = nullptr;

	FT_Face face = nullptr;
	if (data.length == 0 || FT_Init_FreeType(&library) != 0 || FT_New_Memory_Face(library, data.ptr.get(), (FT_Long)data.length, 0, &face) != 0)
		LOG(LogError) << "The font of the icons could not be opened";

	return face;
}

bool IconFont::isIcon(const std::string& path)
{
	return Utils::String::startsWith(path, FOLDER) && Utils::String::endsWith(path, EXTENSION);
}

bool IconFont::draw(const std::string& path, unsigned char* rgba, int width, int height)
{
	std::unique_lock<std::mutex> lock(sMutex);
	static const FT_Face face = openFace();
	if (face == nullptr)
		return false;

	const std::string name = path.substr(FOLDER.size(), path.size() - FOLDER.size() - EXTENSION.size());
	const FT_UInt glyph = FT_Get_Name_Index(face, name.c_str());
	if (glyph == 0 || FT_Load_Glyph(face, glyph, FT_LOAD_NO_SCALE) != 0)
	{
		LOG(LogError) << "There is no icon '" << name << "'";
		return false;
	}

	// from the units of the font to 1/64 of a pixel, with the bottom of the square at the bottom of the image
	const int side = std::min(width, height);
	const double scale = side * 64.0 / face->units_per_EM;
	FT_Outline& outline = face->glyph->outline;
	for (int i = 0; i < outline.n_points; i++)
	{
		outline.points[i].x = (FT_Pos)std::lround(outline.points[i].x * scale);
		outline.points[i].y = (FT_Pos)std::lround((outline.points[i].y - face->descender) * scale);
	}

	std::vector<unsigned char> coverage(width * height, 0);
	FT_Bitmap bitmap = {};
	bitmap.width = width;
	bitmap.rows = height;
	bitmap.pitch = width;
	bitmap.buffer = coverage.data();
	bitmap.num_grays = 256;
	bitmap.pixel_mode = FT_PIXEL_MODE_GRAY;
	if (FT_Outline_Get_Bitmap(face->glyph->library, &outline, &bitmap) != 0)
		return false;

	for (size_t i = 0; i < coverage.size(); i++)
	{
		rgba[i * 4] = rgba[i * 4 + 1] = rgba[i * 4 + 2] = 255;
		rgba[i * 4 + 3] = coverage[i];
	}
	return true;
}
