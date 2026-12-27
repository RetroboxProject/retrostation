#include "ImageIO.h"

#include "Log.h"
#ifndef ES_NO_FREEIMAGE
#include <FreeImage.h>
#endif
#include <string.h>
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"
#include <sstream>
#include <fstream>
#include <map>
#include <unordered_map>
#include <mutex>
#include "renderers/Renderer.h"
#include "Paths.h"
#include "math/Vector4f.h"
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <new>

#define STB_IMAGE_RESIZE_STATIC
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include "utils/stb_image_resize2.h"

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#ifdef ES_NO_FREEIMAGE
// stb is the decoder (Android helps with the rest, see decodeRGBA): keep the formats that matter for themes and scraped media
#define STBI_NO_PSD
#define STBI_NO_HDR
#define STBI_NO_PIC
#define STBI_NO_PNM
#else
// FreeImage decodes everything else
#define STBI_ONLY_PNG
#endif
#include "utils/stb_image.h"

#ifdef ES_NO_FREEIMAGE
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include "utils/stb_image_write.h"
#endif

#ifdef __ANDROID__
#include <android/bitmap.h>
#include <android/imagedecoder.h>
#endif

const MaxSizeInfo MaxSizeInfo::Empty;

namespace
{
	using Pixels = std::unique_ptr<unsigned char, decltype(&stbi_image_free)>;

#ifdef __ANDROID__
	Pixels decodeWithAndroid(const unsigned char* data, size_t size, int& width, int& height)
	{
		Pixels pixels(nullptr, &stbi_image_free);

		AImageDecoder* created = nullptr;
		if (AImageDecoder_createFromBuffer(data, size, &created) != ANDROID_IMAGE_DECODER_SUCCESS)
			return pixels;

		std::unique_ptr<AImageDecoder, decltype(&AImageDecoder_delete)> decoder(created, &AImageDecoder_delete);
		AImageDecoder_setAndroidBitmapFormat(decoder.get(), ANDROID_BITMAP_FORMAT_RGBA_8888);
		AImageDecoder_setUnpremultipliedRequired(decoder.get(), true); // (as stb gives them)

		const AImageDecoderHeaderInfo* info = AImageDecoder_getHeaderInfo(decoder.get());
		width = AImageDecoderHeaderInfo_getWidth(info);
		height = AImageDecoderHeaderInfo_getHeight(info);

		const size_t stride = size_t(width) * 4;
		pixels.reset(static_cast<unsigned char*>(STBI_MALLOC(stride * height)));
		if (pixels && AImageDecoder_decodeImage(decoder.get(), pixels.get(), stride, stride * height) != ANDROID_IMAGE_DECODER_SUCCESS)
			pixels.reset();

		return pixels;
	}
#endif

	// Tightly packed RGBA rows, top row first. What stb does not know (WebP) is decoded by Android, where there is no FreeImage
	Pixels decodeRGBA(const unsigned char* data, size_t size, int& width, int& height)
	{
		Pixels pixels(stbi_load_from_memory(data, static_cast<int>(size), &width, &height, nullptr, STBI_rgb_alpha), &stbi_image_free);
#ifdef __ANDROID__
		if (!pixels)
			return decodeWithAndroid(data, size, width, height);
#endif
		return pixels;
	}

	Vector2i getRasterOutputSize(
		const Vector2i& sourceSize, const MaxSizeInfo* maxSize, const Vector2i& screenSize)
	{
		if (maxSize == nullptr)
			return sourceSize;

		const int maxX = (int)Math::round(maxSize->x());
		const int maxY = (int)Math::round(maxSize->y());

		if (maxX <= 0 || maxY <= 0 || (sourceSize.x() <= maxX && sourceSize.y() <= maxY))
		{
			return sourceSize;
		}

		Vector2i output = ImageIO::adjustPictureSize(sourceSize, Vector2i(maxX, maxY), maxSize->externalZoom());

		if (output.x() > screenSize.x() || output.y() > screenSize.y())
			output = ImageIO::adjustPictureSize(output, screenSize, false);

		return output;
	}

	uint32_t readPngUint32(const unsigned char* p)
	{
		return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) |
			(uint32_t(p[2]) << 8) | p[3];
	}

	// The gamma tag comes before the palette and image data.
	uint32_t pngGamma(const unsigned char* data, size_t size)
	{
		for (size_t pos = 8; size - pos >= 12; )
		{
			const auto length = readPngUint32(data + pos);
			const auto type = data + pos + 4;
			if (length > size - pos - 12 || !memcmp(type, "IDAT", 4) || !memcmp(type, "PLTE", 4))
				break;
			if (!memcmp(type, "gAMA", 4) && length == 4)
				return readPngUint32(type + 4);
			pos += length + 12;
		}
		return 0;
	}

	void copyGammaCorrected(unsigned char* dest, const unsigned char* src,
		size_t pixels, const unsigned char* table)
	{
		for (size_t i = 0; i < pixels; ++i, dest += 4, src += 4)
		{
			dest[0] = table[src[0]];
			dest[1] = table[src[1]];
			dest[2] = table[src[2]];
			dest[3] = src[3];
		}
	}

	// Takes tightly packed RGBA rows (top row first), scales them to fit maxSize and
	// returns a new[] buffer with the bottom row first, as ES stores textures.
	// pixels is modified when correctGamma is set.
	unsigned char* finishStbRGBA(
		unsigned char* pixels, int sourceWidth, int sourceHeight,
		bool correctGamma, const unsigned char* gammaTable,
		size_t& width, size_t& height,
		MaxSizeInfo* maxSize, Vector2i* baseSize, Vector2i* packedSize)
	{
		const int maxStride = std::numeric_limits<int>::max();
		if (sourceWidth <= 0 || sourceHeight <= 0 || sourceWidth > maxStride / 4)
			return nullptr;

		const Vector2i target = getRasterOutputSize(
			Vector2i(sourceWidth, sourceHeight), maxSize,
			Vector2i(Renderer::getScreenWidth(), Renderer::getScreenHeight()));

		if (target.x() <= 0 || target.y() <= 0 || target.x() > maxStride / 4)
			return nullptr;

		const size_t rowBytes = static_cast<size_t>(target.x()) * 4;
		if (static_cast<size_t>(target.y()) >
			std::numeric_limits<size_t>::max() / rowBytes)
			return nullptr;

		const bool resized = target.x() != sourceWidth || target.y() != sourceHeight;

		std::unique_ptr<unsigned char[]> output(new (std::nothrow) unsigned char[rowBytes * target.y()]);
		if (!output)
			return nullptr;

		if (resized)
		{
			if (correctGamma)
				copyGammaCorrected(pixels, pixels, size_t(sourceWidth) * sourceHeight, gammaTable);

			// ES stores the bottom row first.
			void* result = stbir_resize(
				pixels, sourceWidth, sourceHeight, sourceWidth * 4,
				output.get() + rowBytes * (target.y() - 1),
				target.x(), target.y(), -static_cast<int>(rowBytes),
				STBIR_4CHANNEL, STBIR_TYPE_UINT8,
				STBIR_EDGE_CLAMP, STBIR_FILTER_BOX);

			if (result == nullptr)
				return nullptr;
		}
		else
		{
			for (int y = 0; y < sourceHeight; ++y)
			{
				auto dest = output.get() + rowBytes * (sourceHeight - 1 - y);
				auto src = pixels + rowBytes * y;
				if (correctGamma)
					copyGammaCorrected(dest, src, sourceWidth, gammaTable);
				else
					memcpy(dest, src, rowBytes);
			}
		}

		width = target.x();
		height = target.y();

		if (baseSize != nullptr)
			*baseSize = Vector2i(sourceWidth, sourceHeight);

		if (packedSize != nullptr)
			*packedSize = resized ? target : Vector2i(0, 0);

		return output.release();
	}

	unsigned char* loadStbRGBA(
		const unsigned char* data, size_t size,
		size_t& width, size_t& height,
		MaxSizeInfo* maxSize, Vector2i* baseSize, Vector2i* packedSize)
	{
		const bool isPng =
			size >= 8 &&
			data[0] == 0x89 && data[1] == 'P' &&
			data[2] == 'N' && data[3] == 'G' &&
			data[4] == 0x0D && data[5] == 0x0A &&
			data[6] == 0x1A && data[7] == 0x0A;

#ifdef ES_NO_FREEIMAGE
		const bool decodable = true;
#else
		const bool decodable = isPng;
#endif

		if (!decodable || size > static_cast<size_t>(std::numeric_limits<int>::max()))
			return nullptr;

		const auto gamma = isPng ? pngGamma(data, size) : 0;
		const double displayGamma = 2.2 * gamma / 100000.0;
		// Use the same rounding and cutoff as libpng.
		const double exponent = gamma ? std::round(100000.0 / displayGamma) / 100000.0 : 1.0;
		bool correctGamma = gamma && (displayGamma < 0.95 || exponent < 0.95);
		unsigned char gammaTable[256];
		if (correctGamma && (size < 33 || data[24] != 8 || gamma < 1000 || gamma > 1000000))
		{
#ifdef ES_NO_FREEIMAGE
			// No other decoder to hand this to: show the colors as stored.
			correctGamma = false;
#else
			// Let FreeImage handle colors this table can't match.
			return nullptr;
#endif
		}

		if (correctGamma)
		{
			for (int i = 0; i < 256; ++i)
				gammaTable[i] = static_cast<unsigned char>(std::lround(255 * std::pow(i / 255.0, exponent)));
		}

		int sourceWidth = 0;
		int sourceHeight = 0;

		const Pixels pixels = decodeRGBA(data, size, sourceWidth, sourceHeight);
		if (!pixels)
			return nullptr;

		return finishStbRGBA(
			pixels.get(), sourceWidth, sourceHeight, correctGamma, gammaTable,
			width, height, maxSize, baseSize, packedSize);
	}

#ifdef ES_NO_FREEIMAGE
	// One frame of an animated GIF, ready to hand out like any other image.
	unsigned char* loadStbGifFrame(
		const unsigned char* data, size_t size, int frameIndex,
		size_t& width, size_t& height,
		MaxSizeInfo* maxSize, Vector2i* baseSize, Vector2i* packedSize)
	{
		if (size > static_cast<size_t>(std::numeric_limits<int>::max()))
			return nullptr;

		int* delays = nullptr;
		int frameWidth = 0, frameHeight = 0, frames = 0, comp = 0;
		unsigned char* all = stbi_load_gif_from_memory(
			data, static_cast<int>(size), &delays,
			&frameWidth, &frameHeight, &frames, &comp, STBI_rgb_alpha);

		if (delays != nullptr)
			stbi_image_free(delays);

		if (all == nullptr)
			return nullptr;

		unsigned char* result = nullptr;
		if (frameIndex < frames && frameWidth > 0 && frameHeight > 0)
		{
			unsigned char* frame = all + size_t(frameIndex) * frameWidth * frameHeight * 4;
			result = finishStbRGBA(frame, frameWidth, frameHeight, false, nullptr,
				width, height, maxSize, baseSize, packedSize);
		}

		stbi_image_free(all);
		return result;
	}

	bool readWholeFile(const std::string& path, std::vector<unsigned char>& bytes)
	{
#if WIN32
		std::ifstream stream(Utils::String::convertToWideString(path), std::ios::binary | std::ios::ate);
#else
		std::ifstream stream(path, std::ios::binary | std::ios::ate);
#endif
		if (!stream)
			return false;

		const std::streamoff length = stream.tellg();
		if (length <= 0 || length > std::numeric_limits<int>::max())
			return false;

		bytes.resize(static_cast<size_t>(length));
		stream.seekg(0);
		stream.read(reinterpret_cast<char*>(bytes.data()), length);
		return static_cast<bool>(stream);
	}

	bool writeWholeFile(const std::string& path, const std::string& bytes)
	{
#if WIN32
		std::ofstream stream(Utils::String::convertToWideString(path), std::ios::binary | std::ios::trunc);
#else
		std::ofstream stream(path, std::ios::binary | std::ios::trunc);
#endif
		if (!stream)
			return false;

		stream.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
		return static_cast<bool>(stream);
	}

	void appendToString(void* context, void* data, int length)
	{
		static_cast<std::string*>(context)->append(static_cast<const char*>(data), static_cast<size_t>(length));
	}

	enum class StbFormat { Unknown, Png, Jpeg, Bmp, Gif };

	StbFormat sniffFormat(const std::vector<unsigned char>& b)
	{
		if (b.size() >= 8 && !memcmp(b.data(), "\x89PNG\r\n\x1a\n", 8))
			return StbFormat::Png;
		if (b.size() >= 3 && b[0] == 0xFF && b[1] == 0xD8 && b[2] == 0xFF)
			return StbFormat::Jpeg;
		if (b.size() >= 2 && b[0] == 'B' && b[1] == 'M')
			return StbFormat::Bmp;
		if (b.size() >= 6 && !memcmp(b.data(), "GIF8", 4))
			return StbFormat::Gif;
		return StbFormat::Unknown;
	}

	// Scales RGBA pixels with a triangle filter (what FreeImage calls bilinear).
	std::unique_ptr<unsigned char[]> scaleRGBA(const unsigned char* pixels, int w, int h, int newW, int newH)
	{
		std::unique_ptr<unsigned char[]> out(new (std::nothrow) unsigned char[size_t(newW) * newH * 4]);
		if (!out)
			return nullptr;

		if (stbir_resize(pixels, w, h, w * 4, out.get(), newW, newH, newW * 4,
			STBIR_4CHANNEL, STBIR_TYPE_UINT8, STBIR_EDGE_CLAMP, STBIR_FILTER_TRIANGLE) == nullptr)
			return nullptr;

		return out;
	}

	// Drops alpha, as JPEG has none.
	std::string encodeJpeg(const unsigned char* rgba, int w, int h, int quality)
	{
		std::vector<unsigned char> rgb(size_t(w) * h * 3);
		for (size_t i = 0, n = size_t(w) * h; i < n; ++i)
		{
			rgb[i * 3 + 0] = rgba[i * 4 + 0];
			rgb[i * 3 + 1] = rgba[i * 4 + 1];
			rgb[i * 3 + 2] = rgba[i * 4 + 2];
		}

		std::string out;
		if (!stbi_write_jpg_to_func(appendToString, &out, w, h, 3, rgb.data(), quality))
			out.clear();
		return out;
	}
#else
	FIBITMAP* resizeBitmap(FIBITMAP* source, int width, int height)
	{
		const unsigned int bpp = FreeImage_GetBPP(source);
		const unsigned int sourceWidth = FreeImage_GetWidth(source);
		const unsigned int sourceHeight = FreeImage_GetHeight(source);
		const unsigned int sourcePitch = FreeImage_GetPitch(source);
		const unsigned int intMax =
			static_cast<unsigned int>(std::numeric_limits<int>::max());

		if (FreeImage_GetImageType(source) == FIT_BITMAP &&
			(bpp == 24 || bpp == 32) &&
			sourceWidth > 0 && sourceHeight > 0 &&
			sourceWidth <= intMax && sourceHeight <= intMax &&
			sourcePitch <= intMax &&
			width > 0 && height > 0)
		{
			FIBITMAP* result = FreeImage_Allocate(width, height, bpp);

			if (result != nullptr)
			{
				const unsigned int destinationPitch = FreeImage_GetPitch(result);

				if (destinationPitch <= intMax)
				{
					// Keep alpha from changing how the colors are mixed.
					const stbir_pixel_layout layout = bpp == 32 ? STBIR_4CHANNEL : STBIR_RGB;

					void* resized = stbir_resize(
						FreeImage_GetBits(source),
						static_cast<int>(sourceWidth),
						static_cast<int>(sourceHeight),
						static_cast<int>(sourcePitch),
						FreeImage_GetBits(result),
						width, height,
						static_cast<int>(destinationPitch),
						layout, STBIR_TYPE_UINT8,
						STBIR_EDGE_CLAMP, STBIR_FILTER_BOX);

					if (resized != nullptr)
						return result;
				}

				FreeImage_Unload(result);
			}
		}

		return FreeImage_Rescale(source, width, height, FILTER_BOX);
	}
#endif
}

unsigned char* ImageIO::loadFromMemoryRGBA32(const unsigned char * data, const size_t size, size_t & width, size_t & height, MaxSizeInfo* maxSize, Vector2i* baseSize, Vector2i* packedSize, int subImageIndex)
{
	LOG(LogDebug) << "ImageIO::loadFromMemoryRGBA32";

	if (baseSize != nullptr)
		*baseSize = Vector2i(0, 0);

	if (packedSize != nullptr)
		*packedSize = Vector2i(0, 0);

	std::vector<unsigned char> rawData;
	width = 0;
	height = 0;

	if (data == nullptr || size == 0)
		return nullptr;

	if (subImageIndex < 0)
	{
		unsigned char* result = loadStbRGBA(data, size, width, height, maxSize, baseSize, packedSize);

		if (result != nullptr)
			return result;
	}

#ifndef ES_NO_FREEIMAGE
	FIMEMORY * fiMemory = FreeImage_OpenMemory((uint8_t*)data, (uint32_t)size);

	if (fiMemory != nullptr) 
	{
		//detect the filetype from data
		FREE_IMAGE_FORMAT format = FreeImage_GetFileTypeFromMemory(fiMemory);
		if (format != FIF_UNKNOWN && FreeImage_FIFSupportsReading(format))
		{			
			// file type is supported. load image
			FIMULTIBITMAP* fiMultiBitmap = nullptr;
			FIBITMAP* fiBitmap = nullptr;

			if (subImageIndex < 0)
				fiBitmap = FreeImage_LoadFromMemory(format, fiMemory);
			else 
			{
				fiMultiBitmap = FreeImage_LoadMultiBitmapFromMemory(format, fiMemory, GIF_PLAYBACK);
				if (fiMultiBitmap == nullptr)
					fiBitmap = FreeImage_LoadFromMemory(format, fiMemory);
				else
				{
					fiBitmap = FreeImage_LockPage(fiMultiBitmap, subImageIndex);
					if (fiBitmap == nullptr)
						FreeImage_CloseMultiBitmap(fiMultiBitmap);				
				}
			}
			
			if (fiBitmap != nullptr)
			{
				//loaded. convert to 32bit if necessary
				const int bitsPerPixel = FreeImage_GetBPP(fiBitmap);
				if ((fiMultiBitmap != nullptr && bitsPerPixel != 32) || (fiMultiBitmap == nullptr && bitsPerPixel != 32 && bitsPerPixel != 24 && bitsPerPixel != 8))
				{
					FIBITMAP * fiConverted = FreeImage_ConvertTo32Bits(fiBitmap);
					if (fiConverted != nullptr)
					{
						//free original bitmap data
						if (fiMultiBitmap != nullptr)
						{
							FreeImage_UnlockPage(fiMultiBitmap, fiBitmap, false);
							FreeImage_CloseMultiBitmap(fiMultiBitmap);
							fiMultiBitmap = nullptr;
						}
						else
							FreeImage_Unload(fiBitmap);

						fiBitmap = fiConverted;
					}
				}

				if (fiBitmap != nullptr)
				{
					width = FreeImage_GetWidth(fiBitmap);
					height = FreeImage_GetHeight(fiBitmap);

					if (baseSize != nullptr)
						*baseSize = Vector2i(width, height);

					const Vector2i sz = getRasterOutputSize(Vector2i(width, height), maxSize, Vector2i(Renderer::getScreenWidth(), Renderer::getScreenHeight()));
						
					if (sz.x() != width || sz.y() != height)
					{
						LOG(LogDebug) << "ImageIO : rescaling image from " << std::string(std::to_string(width) + "x" + std::to_string(height)).c_str() << " to " << std::string(std::to_string(sz.x()) + "x" + std::to_string(sz.y())).c_str();

						FIBITMAP* imageRescaled = resizeBitmap(fiBitmap, sz.x(), sz.y());

						if (imageRescaled == nullptr)
						{
							if (fiMultiBitmap != nullptr)
							{
								FreeImage_UnlockPage(fiMultiBitmap, fiBitmap, false);
								FreeImage_CloseMultiBitmap(fiMultiBitmap);
							}
							else
								FreeImage_Unload(fiBitmap);

							FreeImage_CloseMemory(fiMemory);
							return nullptr;
						}

						if (fiMultiBitmap != nullptr)
						{
							FreeImage_UnlockPage(fiMultiBitmap, fiBitmap, false);
							FreeImage_CloseMultiBitmap(fiMultiBitmap);
							fiMultiBitmap = nullptr;
						}
						else
							FreeImage_Unload(fiBitmap);

						fiBitmap = imageRescaled;

						width = FreeImage_GetWidth(fiBitmap);
						height = FreeImage_GetHeight(fiBitmap);

						if (packedSize != nullptr)
							*packedSize = Vector2i(width, height);
					}

					unsigned char* tempData = new unsigned char[width * height * 4];

					const size_t w = width;
					const size_t h = height;
					const int pitch = FreeImage_GetPitch(fiBitmap);
					const unsigned char* bits = FreeImage_GetBits(fiBitmap);
					const int bpp = FreeImage_GetBPP(fiBitmap);

					// FreeImage 3 has the colors as BGR and FreeImage 4 as RGB, in the pixels and in the palette
					auto abgr = [](const unsigned char* color, unsigned int alpha)
					{
						return (alpha << 24) | (color[FI_RGBA_BLUE] << 16) | (color[FI_RGBA_GREEN] << 8) | color[FI_RGBA_RED];
					};

					// (an image of 8 bits is of the colors of its palette, that may have their own transparency)
					const unsigned char* palette = (const unsigned char*)FreeImage_GetPalette(fiBitmap);
					const unsigned char* transparency = bpp == 8 && FreeImage_IsTransparent(fiBitmap) ? FreeImage_GetTransparencyTable(fiBitmap) : nullptr;

					for (size_t y = 0; y < h; y++)
					{
						const unsigned char* src = bits + y * pitch;
						unsigned int* dst = (unsigned int*)(tempData + y * w * 4);

						if (bpp == 32)
							for (size_t x = 0; x < w; x++)
								dst[x] = abgr(src + x * 4, src[x * 4 + FI_RGBA_ALPHA]);
						else if (bpp == 24)
							for (size_t x = 0; x < w; x++)
								dst[x] = abgr(src + x * 3, 0xFF);
						else if (bpp == 8)
							for (size_t x = 0; x < w; x++)
								dst[x] = abgr(palette + src[x] * 4, transparency != nullptr ? transparency[src[x]] : 0xFF);
					}

					if (fiMultiBitmap)
					{
						FreeImage_UnlockPage(fiMultiBitmap, fiBitmap, false);
						FreeImage_CloseMultiBitmap(fiMultiBitmap);
					}
					else
						FreeImage_Unload(fiBitmap);

					FreeImage_CloseMemory(fiMemory);

					return tempData;
				}
			}
			else
			{
				LOG(LogError) << "Error - Failed to load image from memory!";
			}
		}
		else
		{
			LOG(LogError) << "Error - File type " << (format == FIF_UNKNOWN ? "unknown" : "unsupported") << "!";
		}
		//free FIMEMORY again
		FreeImage_CloseMemory(fiMemory);
	}

	return nullptr;
#else
	if (subImageIndex >= 0)
	{
		unsigned char* frame = loadStbGifFrame(data, size, subImageIndex, width, height, maxSize, baseSize, packedSize);
		if (frame != nullptr)
			return frame;
	}

	LOG(LogError) << "Error - Failed to load image from memory!";
	return nullptr;
#endif
}

void ImageIO::flipPixelsVert(unsigned char* imagePx, const size_t& width, const size_t& height)
{
	unsigned int temp;
	unsigned int* arr = (unsigned int*)imagePx;
	for(size_t y = 0; y < height / 2; y++)
	{
		for(size_t x = 0; x < width; x++)
		{
			temp = arr[x + (y * width)];
			arr[x + (y * width)] = arr[x + (height * width) - ((y + 1) * width)];
			arr[x + (height * width) - ((y + 1) * width)] = temp;
		}
	}
}

Vector2f ImageIO::adjustPictureSizeF(Vector2f imageSize, Vector2f maxSize, bool externSize)
{
	return adjustPictureSizeF(imageSize.x(), imageSize.y(), maxSize.x(), maxSize.y(), externSize);
}

Vector2f ImageIO::adjustPictureSizeF(float cxDIB, float cyDIB, float iMaxX, float iMaxY, bool externSize)
{
	if (externSize)
		return getPictureMinSize(Vector2f(cxDIB, cyDIB), Vector2f(iMaxX, iMaxY));

	if (cxDIB == 0 || cyDIB == 0)
		return Vector2f(cxDIB, cyDIB);

	float xCoef = iMaxX / cxDIB;
	float yCoef = iMaxY / cyDIB;

	cyDIB = cyDIB * std::max(xCoef, yCoef);
	cxDIB = cxDIB * std::max(xCoef, yCoef);

	if (cxDIB > iMaxX)
	{
		cyDIB = cyDIB * iMaxX / cxDIB;
		cxDIB = iMaxX;
	}

	if (cyDIB > iMaxY)
	{
		cxDIB = cxDIB * iMaxY / cyDIB;
		cyDIB = iMaxY;
	}

	return Vector2f(cxDIB, cyDIB);
}

Vector2i ImageIO::adjustPictureSize(Vector2i imageSize, Vector2i maxSize, bool externSize)
{
	if (externSize)
	{
		Vector2f szf = getPictureMinSize(Vector2f(imageSize.x(), imageSize.y()), Vector2f(maxSize.x(), maxSize.y()));
		return Vector2i(szf.x(), szf.y());
	}

	int cxDIB = imageSize.x();
	int cyDIB = imageSize.y();

	if (cxDIB == 0 || cyDIB == 0)
		return imageSize;

	int iMaxX = maxSize.x();
	int iMaxY = maxSize.y();

	double xCoef = (double)iMaxX / (double)cxDIB;
	double yCoef = (double)iMaxY / (double)cyDIB;

#if WIN32
	cyDIB = (int)((double)cyDIB * std::fmax(xCoef, yCoef));
	cxDIB = (int)((double)cxDIB * std::fmax(xCoef, yCoef));
#else
	cyDIB = (int)((double)cyDIB * std::max(xCoef, yCoef));
	cxDIB = (int)((double)cxDIB * std::max(xCoef, yCoef));
#endif

	if (cxDIB > iMaxX)
	{
		cyDIB = (int)((double)cyDIB * (double)iMaxX / (double)cxDIB);
		cxDIB = iMaxX;
	}

	if (cyDIB > iMaxY)
	{
		cxDIB = (int)((double)cxDIB * (double)iMaxY / (double)cyDIB);
		cyDIB = iMaxY;
	}

	return Vector2i(cxDIB, cyDIB);
}

Vector2f ImageIO::getPictureMinSize(Vector2f imageSize, Vector2f maxSize)
{
	if (imageSize.x() == 0 || imageSize.y() == 0)
		return imageSize;

	float cxDIB = maxSize.x();
	float cyDIB = maxSize.y();

	float xCoef = maxSize.x() / imageSize.x();
	float yCoef = maxSize.y() / imageSize.y();

	if (imageSize.x() * yCoef < maxSize.x())
		cyDIB = imageSize.y() * xCoef;
	else
		cxDIB = imageSize.x() * yCoef;

	return Vector2f(cxDIB, cyDIB);
}

#ifdef ES_NO_FREEIMAGE

bool ImageIO::getMultiBitmapInformation(const std::string& path, int& totalFrames, int& frameTime)
{
	totalFrames = 1;
	frameTime = 0;

	// Only GIF is animated here; stb has no APNG support.
	std::vector<unsigned char> bytes;
	if (!readWholeFile(path, bytes) || sniffFormat(bytes) != StbFormat::Gif)
		return false;

	// stb has no "count the frames" call, so this decodes them all once.
	int* delays = nullptr;
	int w = 0, h = 0, frames = 0, comp = 0;
	unsigned char* all = stbi_load_gif_from_memory(
		bytes.data(), static_cast<int>(bytes.size()), &delays, &w, &h, &frames, &comp, STBI_rgb_alpha);

	if (all == nullptr)
	{
		if (delays != nullptr)
			stbi_image_free(delays);
		return false;
	}

	stbi_image_free(all);

	if (frames > 1)
	{
		totalFrames = frames;
		frameTime = (delays != nullptr) ? delays[0] : 0; // milliseconds
		if (frameTime <= 0)
			frameTime = 100;
	}

	if (delays != nullptr)
		stbi_image_free(delays);

	return frames > 1;
}

bool ImageIO::resizeFile(const std::string& path, int maxWidth, int maxHeight)
{
	// nothing to do
	if (maxWidth == 0 && maxHeight == 0)
		return true;

	std::vector<unsigned char> bytes;
	if (!readWholeFile(path, bytes))
	{
		LOG(LogError) << "Error - could not read image \"" << path << "\"!";
		return false;
	}

	const StbFormat format = sniffFormat(bytes);
	if (format == StbFormat::Unknown)
	{
		LOG(LogError) << "Error - could not detect filetype for image \"" << path << "\"!";
		return false;
	}

	int w = 0, h = 0;
	const Pixels pixels = decodeRGBA(bytes.data(), bytes.size(), w, h);
	if (!pixels || w <= 0 || h <= 0)
		return true; // same as an empty picture: leave it alone

	if (maxWidth == 0)
		maxWidth = (int)(((float)maxHeight / h) * w);
	else if (maxHeight == 0)
		maxHeight = (int)(((float)maxWidth / w) * h);

	if (w <= maxWidth && h <= maxHeight)
		return true;

	// stb cannot write GIF, and resizing would drop the animation anyway
	if (maxWidth <= 0 || maxHeight <= 0 || format == StbFormat::Gif)
		return format == StbFormat::Gif;

	auto scaled = scaleRGBA(pixels.get(), w, h, maxWidth, maxHeight);
	if (!scaled)
	{
		LOG(LogError) << "Could not resize image! (not enough memory? invalid bitdepth?)";
		return false;
	}

	std::string out;
	bool encoded = false;
	switch (format)
	{
	case StbFormat::Png: encoded = stbi_write_png_to_func(appendToString, &out, maxWidth, maxHeight, 4, scaled.get(), maxWidth * 4) != 0; break;
	case StbFormat::Bmp: encoded = stbi_write_bmp_to_func(appendToString, &out, maxWidth, maxHeight, 4, scaled.get()) != 0; break;
	case StbFormat::Jpeg: out = encodeJpeg(scaled.get(), maxWidth, maxHeight, 90); encoded = !out.empty(); break;
	default: break;
	}

	if (!encoded || !writeWholeFile(path, out))
	{
		LOG(LogError) << "Failed to save resized image!";
		return false;
	}

	return true;
}

bool ImageIO::savePngRGBA32(const std::string& path, const unsigned char* rgba, int width, int height)
{
	if (rgba == nullptr || width <= 0 || height <= 0)
		return false;

	std::string out;
	if (!stbi_write_png_to_func(appendToString, &out, width, height, 4, rgba, width * 4))
		return false;

	return writeWholeFile(path, out);
}

bool ImageIO::makeJpegThumbnail(const std::string& source, const std::string& destination, int side)
{
	std::vector<unsigned char> bytes;
	if (!readWholeFile(source, bytes))
		return false;

	int w = 0, h = 0;
	const Pixels pixels = decodeRGBA(bytes.data(), bytes.size(), w, h);
	if (!pixels || w <= 0 || h <= 0)
		return false;

	const float ratio = std::min(1.0f, (float)side / (float)std::max(w, h));
	const int newW = std::max(1, (int)(w * ratio));
	const int newH = std::max(1, (int)(h * ratio));

	auto scaled = scaleRGBA(pixels.get(), w, h, newW, newH);
	if (!scaled)
		return false;

	const std::string out = encodeJpeg(scaled.get(), newW, newH, 80);
	return !out.empty() && writeWholeFile(destination, out);
}

#else

bool ImageIO::getMultiBitmapInformation(const std::string& path, int& totalFrames, int& frameTime)
{	
	totalFrames = 1;
	frameTime = 0;

	FREE_IMAGE_FORMAT fileFormat;

#if WIN32
	fileFormat = FreeImage_GetFileTypeU(Utils::String::convertToWideString(path).c_str());
#else
	fileFormat = FreeImage_GetFileType(path.c_str());
#endif

	if (fileFormat != FIF_GIF && fileFormat != FIF_PNG)
		return false;

	if (!FreeImage_FIFSupportsReading(fileFormat))
		return false;

	auto size = Utils::FileSystem::getFileSize(path);
	if (size < 4)
		return false;

	unsigned char* data = new unsigned char[size]();
	if (data == nullptr)
		return false;

#if WIN32
	std::ifstream stream(Utils::String::convertToWideString(path), std::ios::binary);
#else
	std::ifstream stream(path, std::ios::binary);
#endif

	stream.read((char*)data, size);
	stream.close();

	bool result = false;

	FIMEMORY* fiMemory = FreeImage_OpenMemory((uint8_t*)data, (uint32_t)size);
	if (fiMemory != nullptr)
	{
		auto fiMultiBitmap = FreeImage_LoadMultiBitmapFromMemory(fileFormat, fiMemory);
		if (fiMultiBitmap != nullptr)
		{
			auto fiBitmap = FreeImage_LockPage(fiMultiBitmap, 0);
			if (fiBitmap != nullptr)
			{
				totalFrames = FreeImage_GetPageCount(fiMultiBitmap);
				if (totalFrames > 1)
				{
					FITAG* tagFrameTime = nullptr;
					FreeImage_GetMetadata(FIMD_ANIMATION, fiBitmap, "FrameTime", &tagFrameTime);
					if (tagFrameTime != nullptr && FreeImage_GetTagCount(tagFrameTime))
						frameTime = *static_cast<const uint32_t*>(FreeImage_GetTagValue(tagFrameTime));

					if (frameTime == 0)
						frameTime = 100;

					result = true;
				}

				FreeImage_UnlockPage(fiMultiBitmap, fiBitmap, false);
			}

			FreeImage_CloseMultiBitmap(fiMultiBitmap, 0);
		}

		FreeImage_CloseMemory(fiMemory);
	}

	delete[] data;

	return result;
}

bool ImageIO::resizeFile(const std::string& path, int maxWidth, int maxHeight)
{
	// nothing to do
	if(maxWidth == 0 && maxHeight == 0)
		return true;

	FREE_IMAGE_FORMAT format = FIF_UNKNOWN;
	FIBITMAP* image = NULL;
	
	//detect the filetype
#if WIN32
	format = FreeImage_GetFileTypeU(Utils::String::convertToWideString(path).c_str(), 0);
	if(format == FIF_UNKNOWN)
		format = FreeImage_GetFIFFromFilenameU(Utils::String::convertToWideString(path).c_str());
#else
	format = FreeImage_GetFileType(path.c_str(), 0);
	if(format == FIF_UNKNOWN)
		format = FreeImage_GetFIFFromFilename(path.c_str());
#endif
	if(format == FIF_UNKNOWN)
	{
		LOG(LogError) << "Error - could not detect filetype for image \"" << path << "\"!";
		return false;
	}

	//make sure we can read this filetype first, then load it
	if(FreeImage_FIFSupportsReading(format))
	{
#if WIN32
		image = FreeImage_LoadU(format, Utils::String::convertToWideString(path).c_str());
#else
		image = FreeImage_Load(format, path.c_str());
#endif
	}else{
		LOG(LogError) << "Error - file format reading not supported for image \"" << path << "\"!";
		return false;
	}

	float width = (float)FreeImage_GetWidth(image);
	float height = (float)FreeImage_GetHeight(image);

	if (width == 0 || height == 0)
	{
		FreeImage_Unload(image);
		return true;
	}

	if(maxWidth == 0)
		maxWidth = (int)((maxHeight / height) * width);
	else if(maxHeight == 0)
		maxHeight = (int)((maxWidth / width) * height);
	
	if (width <= maxWidth && height <= maxHeight)
	{
		FreeImage_Unload(image);
		return true;
	}
		
	FIBITMAP* imageRescaled = FreeImage_Rescale(image, maxWidth, maxHeight, FILTER_BILINEAR);
	FreeImage_Unload(image);

	if(imageRescaled == NULL)
	{
		LOG(LogError) << "Could not resize image! (not enough memory? invalid bitdepth?)";
		return false;
	}

	bool saved = false;
	
	try
	{
#if WIN32
		saved = (FreeImage_SaveU(format, imageRescaled, Utils::String::convertToWideString(path).c_str()) != 0);
#else
		saved = (FreeImage_Save(format, imageRescaled, path.c_str()) != 0);
#endif
	}
	catch(...) { }

	FreeImage_Unload(imageRescaled);

	if(!saved)
		LOG(LogError) << "Failed to save resized image!";

	return saved;
}

bool ImageIO::makeJpegThumbnail(const std::string& source, const std::string& destination, int side)
{
	bool made = false;
	FREE_IMAGE_FORMAT format = FIF_UNKNOWN;
#if WIN32
	format = FreeImage_GetFileTypeU(Utils::String::convertToWideString(source).c_str(), 0);
	FIBITMAP* image = format == FIF_UNKNOWN ? nullptr : FreeImage_LoadU(format, Utils::String::convertToWideString(source).c_str());
#else
	format = FreeImage_GetFileType(source.c_str(), 0);
	FIBITMAP* image = format == FIF_UNKNOWN ? nullptr : FreeImage_Load(format, source.c_str());
#endif
	if (image != nullptr)
	{
		const int width = (int)FreeImage_GetWidth(image), height = (int)FreeImage_GetHeight(image);
		const float ratio = std::min(1.0f, (float)side / (float)std::max(1, std::max(width, height)));

		FIBITMAP* small = FreeImage_Rescale(image, std::max(1, (int)(width * ratio)), std::max(1, (int)(height * ratio)), FILTER_BILINEAR);
		FreeImage_Unload(image);

		if (small != nullptr)
		{
			FIBITMAP* flat = FreeImage_ConvertTo24Bits(small);
			FreeImage_Unload(small);

			if (flat != nullptr)
			{
#if WIN32
				made = FreeImage_SaveU(FIF_JPEG, flat, Utils::String::convertToWideString(destination).c_str(), JPEG_QUALITYGOOD) != 0;
#else
				made = FreeImage_Save(FIF_JPEG, flat, destination.c_str(), JPEG_QUALITYGOOD) != 0;
#endif
				FreeImage_Unload(flat);
			}
		}
	}

	return made;
}

#endif // ES_NO_FREEIMAGE
