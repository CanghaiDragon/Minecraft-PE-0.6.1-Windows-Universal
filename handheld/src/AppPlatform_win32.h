#ifndef APPPLATFORM_WIN32_H__
#define APPPLATFORM_WIN32_H__

#include "AppPlatform.h"
#include "platform/log.h"
#include "client/renderer/gles.h"
#include "world/level/storage/FolderMethods.h"
#include <png.h>
#include <cmath>
#include <fstream>
#include <sstream>
#include <cstdio>
#include <vector>
#include <setjmp.h>
#include <windows.h>

static void png_funcReadFile(png_structp pngPtr, png_bytep data, png_size_t length) {
	((std::istream*)png_get_io_ptr(pngPtr))->read((char*)data, length);
}

class AppPlatform_win32: public AppPlatform
{
public:
    AppPlatform_win32()
    {
    }

	virtual std::string getLanguageCode()
	{
		return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_CHINESE
			? "zh_CN" : "en_US";
	}

	BinaryBlob readAssetFile(const std::string& filename) {
		// Runtime assets are deployed beside the executable.  Visual Studio's
		// working directory is not stable across configurations, so do not make
		// language files and other non-texture assets depend on it.
		char executablePath[MAX_PATH] = {0};
		DWORD length = GetModuleFileNameA(NULL, executablePath, MAX_PATH);
		std::string executableDirectory(executablePath, length);
		std::string::size_type slash = executableDirectory.find_last_of("\\/");
		if (slash != std::string::npos)
			executableDirectory.erase(slash + 1);
		else
			executableDirectory.clear();

		FILE* fp = fopen((executableDirectory + "data/" + filename).c_str(), "rb");
		if (!fp)
			fp = fopen(("data/" + filename).c_str(), "rb");
		if (!fp)
			return BinaryBlob();

		int size = getRemainingFileSize(fp);

		BinaryBlob blob;
		blob.size = size;
		blob.data = new unsigned char[size];

		fread(blob.data, 1, size, fp);
		fclose(fp);

		return blob;
	}

    void saveScreenshot(const std::string& filename, int glWidth, int glHeight) {
        if (glWidth <= 0 || glHeight <= 0) return;
		char executablePath[MAX_PATH] = {0};
		DWORD length = GetModuleFileNameA(NULL, executablePath, MAX_PATH);
		if (length == 0 || length >= MAX_PATH) return;
		std::string directory(executablePath, length);
		const std::string::size_type slash = directory.find_last_of("\\/");
		if (slash == std::string::npos) return;
		directory.erase(slash + 1);
		const std::string screenshotDirectory = directory + "Screenshots";
		if (!CreateDirectoryA(screenshotDirectory.c_str(), NULL) &&
			GetLastError() != ERROR_ALREADY_EXISTS) return;
		std::string safeName = filename;
		const std::string::size_type nameStart = safeName.find_last_of("\\/");
		if (nameStart != std::string::npos) safeName.erase(0, nameStart + 1);
		if (safeName.empty()) return;
		const std::string path = screenshotDirectory + "\\" + safeName;
		std::string outputPath = path;
		for (int suffix = 1; GetFileAttributesA(outputPath.c_str()) != INVALID_FILE_ATTRIBUTES; ++suffix) {
			const std::string::size_type dot = path.find_last_of('.');
			const std::string stem = dot == std::string::npos ? path : path.substr(0, dot);
			const std::string extension = dot == std::string::npos ? std::string() : path.substr(dot);
			char numbered[24];
			sprintf(numbered, "_%d", suffix);
			outputPath = stem + numbered + extension;
		}
		FILE* file = fopen(outputPath.c_str(), "wb");
		if (!file) return;
		std::vector<png_byte> pixels((size_t)glWidth * glHeight * 4);
		std::vector<png_bytep> rows(glHeight);
		glPixelStorei(GL_PACK_ALIGNMENT, 1);
		glReadPixels(0, 0, glWidth, glHeight, GL_RGBA, GL_UNSIGNED_BYTE, &pixels[0]);
		glPixelStorei(GL_PACK_ALIGNMENT, 4);
		png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
		png_infop info = png ? png_create_info_struct(png) : NULL;
		if (!png || !info || setjmp(png_jmpbuf(png))) {
			if (png) png_destroy_write_struct(&png, info ? &info : NULL);
			fclose(file);
			return;
		}
		png_init_io(png, file);
		png_set_IHDR(png, info, glWidth, glHeight, 8, PNG_COLOR_TYPE_RGBA,
			PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
		png_write_info(png, info);
		const size_t stride = (size_t)glWidth * 4;
		for (int y = 0; y < glHeight; ++y)
			rows[y] = &pixels[(size_t)(glHeight - 1 - y) * stride];
		png_write_image(png, &rows[0]);
		png_write_end(png, info);
		png_destroy_write_struct(&png, &info);
		fclose(file);
    }

    __inline unsigned int rgbToBgr(unsigned int p) {
        return (p & 0xff00ff00) | ((p >> 16) & 0xff) | ((p << 16) & 0xff0000);
    }

    TextureData loadTexture(const std::string& filename_, bool textureFolder)
	{
		TextureData out;

		std::string filename = filename_;
		if (textureFolder) {
			// Assets belong beside the executable in a portable game folder.
			// Do not depend on Visual Studio's (often unrelated) working folder.
			char executablePath[MAX_PATH] = {0};
			DWORD length = GetModuleFileNameA(NULL, executablePath, MAX_PATH);
			std::string executableDirectory(executablePath, length);
			std::string::size_type slash = executableDirectory.find_last_of("\\/");
			if (slash != std::string::npos)
				executableDirectory.erase(slash + 1);
			else
				executableDirectory.clear();
			filename = executableDirectory + "data/images/" + filename_;
		}
		std::ifstream source(filename.c_str(), std::ios::binary);
		if (!source && textureFolder) {
			// Retain the historical source-tree lookup for developer builds.
			filename = "data/images/" + filename_;
			source.clear();
			source.open(filename.c_str(), std::ios::binary);
		}

		if (source) {
			png_structp pngPtr = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);

			if (!pngPtr)
				return out;

			png_infop infoPtr = png_create_info_struct(pngPtr);

			if (!infoPtr) {
				png_destroy_read_struct(&pngPtr, NULL, NULL);
				return out;
			}

			// Hack to get around the broken libpng for windows
			png_set_read_fn(pngPtr,(voidp)&source, png_funcReadFile);

			png_read_info(pngPtr, infoPtr);

			// Always ask libpng for RGBA.  Beta's paletted sun/moon PNGs use a
			// tRNS alpha channel; reading them as raw rows corrupts their stride
			// and turns the transparent area into an opaque square.
			const int colorType = png_get_color_type(pngPtr, infoPtr);
			const int bitDepth = png_get_bit_depth(pngPtr, infoPtr);
			if (bitDepth == 16) png_set_strip_16(pngPtr);
			if (colorType == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(pngPtr);
			if (colorType == PNG_COLOR_TYPE_GRAY && bitDepth < 8) png_set_expand_gray_1_2_4_to_8(pngPtr);
			if (png_get_valid(pngPtr, infoPtr, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(pngPtr);
			if (colorType == PNG_COLOR_TYPE_GRAY || colorType == PNG_COLOR_TYPE_GRAY_ALPHA) png_set_gray_to_rgb(pngPtr);
			if (!(colorType & PNG_COLOR_MASK_ALPHA) && !png_get_valid(pngPtr, infoPtr, PNG_INFO_tRNS))
				png_set_add_alpha(pngPtr, 0xff, PNG_FILLER_AFTER);
			png_read_update_info(pngPtr, infoPtr);

			// Set up the texdata properties
			out.w = png_get_image_width(pngPtr, infoPtr);
			out.h = png_get_image_height(pngPtr, infoPtr);

			png_bytep* rowPtrs = new png_bytep[out.h];
			out.data = new unsigned char[4 * out.w * out.h];
			out.memoryHandledExternally = false;

			int rowStrideBytes = 4 * out.w;
			for (int i = 0; i < out.h; i++) {
				rowPtrs[i] = (png_bytep)&out.data[i*rowStrideBytes];
			}
			png_read_image(pngPtr, rowPtrs);

			// Teardown and return
			png_destroy_read_struct(&pngPtr, &infoPtr,(png_infopp)0);
			delete[] (png_bytep)rowPtrs;
			source.close();

			return out;
		}
		else
		{
			LOGI("Couldn't find file: %s\n", filename.c_str());
			return out;
		}
    }

    std::string getDateString(int s) {
        std::stringstream ss;
		ss << s << " s (UTC)";
		return ss.str();
	}

	virtual int checkLicense() {
		static int _z = 0;//20;
		_z--;
		if (_z < 0) return 0;
		//if (_z < 0) return 107;
		return -2;
	}

	virtual int getScreenWidth();
	virtual int getScreenHeight();

	virtual float getPixelsPerMillimeter();

	virtual bool supportsTouchscreen();
	virtual bool hasBuyButtonWhenInvalidLicense();
	virtual void showKeyboard();
	virtual void openUrl(const std::string& url);

private:
};

#endif /*APPPLATFORM_WIN32_H__*/
