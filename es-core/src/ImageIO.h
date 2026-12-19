#pragma once
#ifndef ES_CORE_IMAGE_IO
#define ES_CORE_IMAGE_IO

#include <stdlib.h>
#include <string>
#include <vector>
#include "math/Vector2f.h"
#include "math/Vector2i.h"


class MaxSizeInfo
{
public:
	static const MaxSizeInfo Empty;

	MaxSizeInfo(float x, float y) : mSize(Vector2f(x, y)), mExternalZoom(false), mExternalZoomKnown(false) { }
	MaxSizeInfo(Vector2f size) : mSize(size), mExternalZoom(false), mExternalZoomKnown(false) { }

	MaxSizeInfo(float x, float y, bool externalZoom) : mSize(Vector2f(x, y)), mExternalZoom(externalZoom), mExternalZoomKnown(true) { }
	MaxSizeInfo(Vector2f size, bool externalZoom) : mSize(size), mExternalZoom(externalZoom), mExternalZoomKnown(true) { }

	const bool empty() const { return mSize.x() <= 1 && mSize.y() <= 1; }

	const float x() const { return mSize.x(); }
	const float y() const { return mSize.y(); }
	const Vector2f& size() const { return mSize; }

	const bool externalZoom() const { return mExternalZoom; }
private:
	MaxSizeInfo() : mSize(Vector2f(0, 0)), mExternalZoom(false), mExternalZoomKnown(false) { }

	Vector2f mSize;
	bool	 mExternalZoom;
	bool	 mExternalZoomKnown;
};

class ImageIO
{
public:
	static unsigned char*  loadFromMemoryRGBA32(const unsigned char * data, const size_t size, size_t & width, size_t & height, MaxSizeInfo* maxSize = nullptr, Vector2i* baseSize = nullptr, Vector2i* packedSize = nullptr, int subImageIndex = -1);
	static void flipPixelsVert(unsigned char* imagePx, const size_t& width, const size_t& height);
	
	static Vector2f getPictureMinSize(Vector2f imageSize, Vector2f maxSize);
	
	static Vector2i adjustPictureSize(Vector2i imageSize, Vector2i maxSize, bool externSize = false);	
	static Vector2f adjustPictureSizeF(float cxDIB, float cyDIB, float iMaxX, float iMaxY, bool externSize = false);
	static Vector2f adjustPictureSizeF(Vector2f imageSize, Vector2f maxSize, bool externSize = false);

	static bool		getMultiBitmapInformation(const std::string& path, int& totalFrames, int& frameTime);

	// Shrinks the file in place (same format) so it fits maxWidth x maxHeight. A 0 keeps the aspect ratio.
	static bool		resizeFile(const std::string& path, int maxWidth, int maxHeight);
	// Writes a JPEG copy of source whose longest side is at most side pixels.
	static bool		makeJpegThumbnail(const std::string& source, const std::string& destination, int side);
#ifdef ES_NO_FREEIMAGE
	// Writes size * size RGBA pixels (not premultiplied) as a PNG file
	static bool		savePngRGBA32(const std::string& path, const unsigned char* rgba, int width, int height);
#endif
};

#endif // ES_CORE_IMAGE_IO
