#include "Font.h"

//#include "SharedConstants.h"
#include "../Options.h"
#include "../renderer/Textures.h"
#include "../renderer/Tesselator.h"
#include "../../util/Mth.h"
#include <algorithm>
#include <map>
#include <cstring>

namespace
{
	unsigned int nextCodepoint(const std::string& text, size_t& position)
	{
		if (position >= text.length()) return 0xfffd;
		const unsigned char first = static_cast<unsigned char>(text[position++]);
		if (first < 0x80) return first;
		int continuationCount = 0;
		unsigned int codepoint = 0;
		if (first >= 0xc2 && first <= 0xdf) { continuationCount = 1; codepoint = first & 0x1f; }
		else if (first >= 0xe0 && first <= 0xef) { continuationCount = 2; codepoint = first & 0x0f; }
		else if (first >= 0xf0 && first <= 0xf4) { continuationCount = 3; codepoint = first & 0x07; }
		else return 0xfffd;

		const size_t start = position;
		for (int i = 0; i < continuationCount; ++i)
		{
			if (position >= text.length()) { position = start; return 0xfffd; }
			const unsigned char next = static_cast<unsigned char>(text[position]);
			if ((next & 0xc0) != 0x80) { position = start; return 0xfffd; }
			++position;
			codepoint = (codepoint << 6) | (next & 0x3f);
		}
		if ((continuationCount == 2 && codepoint < 0x800) ||
			(continuationCount == 3 && codepoint < 0x10000) ||
			(codepoint >= 0xd800 && codepoint <= 0xdfff) || codepoint > 0x10ffff)
		{ position = start; return 0xfffd; }
		return codepoint;
	}

	size_t colorSequenceLength(const std::string& text, size_t position)
	{
		if (position + 1 < text.length() && static_cast<unsigned char>(text[position]) == 0xa7)
			return std::isxdigit(static_cast<unsigned char>(text[position + 1])) ? 2 : 0;
		if (position + 2 < text.length() &&
			static_cast<unsigned char>(text[position]) == 0xc2 &&
			static_cast<unsigned char>(text[position + 1]) == 0xa7)
			return std::isxdigit(static_cast<unsigned char>(text[position + 2])) ? 3 : 0;
		return 0;
	}

	bool isAsciiPunctuation(unsigned int c)
	{
		return (c >= 0x21 && c <= 0x2f) || (c >= 0x3a && c <= 0x40) ||
			(c >= 0x5b && c <= 0x60) || (c >= 0x7b && c <= 0x7e);
	}

	bool isContextSeparator(unsigned int c)
	{
		return c == ' ' || c == '\t' || isAsciiPunctuation(c);
	}

	bool isCjkText(unsigned int c)
	{
		return (c >= 0x2e80 && c <= 0x2eff) || (c >= 0x2f00 && c <= 0x2fdf) ||
			(c >= 0x3000 && c <= 0x30ff) || (c >= 0x3100 && c <= 0x312f) ||
			(c >= 0x31a0 && c <= 0x31bf) || (c >= 0x3400 && c <= 0x4dbf) ||
			(c >= 0x4e00 && c <= 0x9fff) || (c >= 0xac00 && c <= 0xd7af) ||
			(c >= 0xf900 && c <= 0xfaff);
	}

	bool usesMojangFont(unsigned int c)
	{
		if (isAsciiPunctuation(c)) return true;
		if (c <= 0x20 || (c >= 0x80 && c <= 0xff))
		{
			if (c == 0x00a1 || c == 0x00a7 || c == 0x00ab ||
				(c >= 0x00b6 && c <= 0x00b7) || c == 0x00bb || c == 0x00bf)
				return false;
			return true;
		}
		return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
	}

	unsigned int mojangGlyphIndex(unsigned int c) { return c == 0x00a9 ? 0xff : c; }

	bool asciiPunctuationUsesUnifont(const std::string& text, size_t end, unsigned int previous)
	{
		if (isCjkText(previous)) return true;
		while (end < text.length())
		{
			size_t nextPosition = end;
			const unsigned int next = nextCodepoint(text, nextPosition);
			if (!isContextSeparator(next)) return isCjkText(next);
			end = nextPosition;
		}
		return false;
	}

	std::string unifontPageName(unsigned int codepoint)
	{
		static const char hex[] = "0123456789ABCDEF";
		unsigned int page = codepoint >> 8;
		char digits[5] = {};
		int count = 0;
		do { digits[count++] = hex[page & 0xf]; page >>= 4; } while (page && count < 4);
		if (count < 2) digits[count++] = '0';
		std::string pageName;
		while (count > 0) pageName += digits[--count];
		return std::string("font/unifont/") + pageName + ".png";
	}

	void setFontVertexColor(Tesselator& t, int color, bool darken, bool anaglyph)
	{
		int alpha = (color >> 24) & 0xff;
		if (alpha == 0) alpha = 0xff;
		int r = (color >> 16) & 0xff, g = (color >> 8) & 0xff, b = color & 0xff;
		if (anaglyph)
		{
			const int cr = (r * 30 + g * 59 + b * 11) / 100;
			const int cg = (r * 30 + g * 70) / 100;
			const int cb = (r * 30 + b * 70) / 100;
			r = cr; g = cg; b = cb;
		}
		if (darken) { r /= 4; g /= 4; b /= 4; }
		t.color(r, g, b, alpha);
	}

	int formatCodeColor(char code, int alpha, bool darken)
	{
		static const char hex[] = "0123456789abcdef";
		const char* found = std::strchr(hex, static_cast<char>(std::tolower(static_cast<unsigned char>(code))));
		const int value = found ? static_cast<int>(found - hex) : 15;
		const int br = ((value >> 3) & 1) * 0x55;
		int r = ((value >> 2) & 1) * 0xaa + br;
		int g = ((value >> 1) & 1) * 0xaa + br;
		int b = (value & 1) * 0xaa + br;
		if (value == 6) r += 0x55;
		if (darken) { r /= 4; g /= 4; b /= 4; }
		return (alpha << 24) | (r << 16) | (g << 8) | b;
	}

	struct GlyphBounds { int left, top, right, bottom; };

	GlyphBounds findGlyphBounds(const TextureData* image, unsigned int slot)
	{
		GlyphBounds bounds = { 0, 0, 16, 16 };
		if (!image || !image->data || image->w < 256 || image->h < 256) return bounds;
		int left = 16, top = 16, right = -1, bottom = -1;
		const int cellX = (slot & 15) * 16, cellY = (slot >> 4) * 16;
		for (int py = 0; py < 16; ++py)
			for (int px = 0; px < 16; ++px)
			{
				const size_t pixel = (static_cast<size_t>(cellY + py) * image->w + cellX + px) * 4;
				if (image->data[pixel + 3] == 0) continue;
				left = (std::min)(left, px); top = (std::min)(top, py);
				right = (std::max)(right, px); bottom = (std::max)(bottom, py);
			}
		if (right >= left && bottom >= top)
		{
			bounds.left = (std::max)(0, left - 1); bounds.top = (std::max)(0, top - 1);
			bounds.right = (std::min)(16, right + 2); bounds.bottom = (std::min)(16, bottom + 2);
		}
		else bounds.left = bounds.top = bounds.right = bounds.bottom = 0;
		return bounds;
	}
}

Font::Font( Options* options, const std::string& name, Textures* textures )
:	options(options),
	fontTexture(0),
	fontName(name),
	index(0),
	count(0),
	_textures(textures),
	_x(0), _y(0),
	_cols(16), _rows(16),
	_charOffset(0),
	lineHeight(DefaultLineHeight)
{
	init(options);
}


//Font::Font( Options* options, const std::string& name, Textures* textures, int imgW, int imgH, int x, int y, int cols, int rows, unsigned char charOffset )
//:	options(options),
//	fontTexture(0),
//	fontName(name),
//	index(0),
//	count(0),
//	_textures(textures),
//	_x(x), _y(y),
//	_cols(cols), _rows(rows),
//	_charOffset(charOffset)
//{
//	init(options);
//}

void Font::onGraphicsReset()
{
	init(options);
}

void Font::init( Options* options )
{
	TextureId fontTexture = _textures->loadTexture(fontName);
	const TextureData* tex = _textures->getTemporaryTextureData(fontTexture);

	if (!tex)
		return;

	unsigned char* rawPixels = tex->data;

	const int numChars = _rows * _cols;
	for (int i = 0; i < numChars; i++) {
		int xt = i % _cols;
		int yt = i / _cols;

		int x = 7;
		for (; x >= 0; x--) {
			int xPixel = _x + xt * 8 + x;
			bool emptyColumn = true;
			for (int y = 0; y < 8 && emptyColumn; y++) {
				int yPixel = _y + (yt * 8 + y) * tex->w;
				unsigned char pixelalpha = rawPixels[(xPixel + yPixel) << 2];
				if (pixelalpha > 0) emptyColumn = false;
			}
			if (!emptyColumn) {
				break;
			}
		}

		if (i == ' ') x = 4 - 2;
		charWidths[i] = x + 2;
		fcharWidths[i] = (float) charWidths[i];
	}

#ifdef USE_VBO
	return; // this <1
#endif

#ifndef USE_VBO
	listPos = glGenLists(256 + 32);

	Tesselator& t = Tesselator::instance;
	for (int i = 0; i < 256; i++) {
		glNewList(listPos + i, GL_COMPILE);
		// @attn @huge @note: This is some dangerous code right here / Aron, added ^1
		t.begin();
		buildChar(i);
		t.end(false, -1);

		glTranslatef2((GLfloat)charWidths[i], 0.0f, 0.0f);
		glEndList();
	}

	for (int i = 0; i < 32; i++) {
		int br = ((i >> 3) & 1) * 0x55;
		int r = ((i >> 2) & 1) * 0xaa + br;
		int g = ((i >> 1) & 1) * 0xaa + br;
		int b = ((i >> 0) & 1) * 0xaa + br;
		if (i == 6) {
			r += 0x55;
		}
		bool darken = i >= 16;

		if (options->anaglyph3d) {
			int cr = (r * 30 + g * 59 + b * 11) / 100;
			int cg = (r * 30 + g * 70) / (100);
			int cb = (r * 30 + b * 70) / (100);

			r = cr;
			g = cg;
			b = cb;
		}

		// color = r << 16 | g << 8 | b;
		if (darken) {
			r /= 4;
			g /= 4;
			b /= 4;
		}

		glNewList(listPos + 256 + i, GL_COMPILE);
		glColor3f(r / 255.0f, g / 255.0f, b / 255.0f);
		glEndList();
	}
#endif
}

void Font::drawShadow( const std::string& str, float x, float y, int color )
{
	draw(str, x + 1, y + 1, color, true);
	draw(str, x, y, color);
}
void Font::drawShadow( const char* str, float x, float y, int color )
{
	draw(str, x + 1, y + 1, color, true);
	draw(str, x, y, color);
}

void Font::draw( const std::string& str, float x, float y, int color )
{
	draw(str, x, y, color, false);
}

void Font::draw( const char* str, float x, float y, int color )
{
	draw(str, x, y, color, false);
}

void Font::draw( const char* str, float x, float y, int color, bool darken )
{
#ifdef USE_VBO
	drawSlow(str, x, y, color, darken);
#else
	// The legacy display-list path is used when VBOs are unavailable (ARM32
	// WGL). Keep the C-string overload equivalent to the std::string overload;
	// the old conditional body silently discarded all C-string text.
	if (str)
		draw(std::string(str), x, y, color, darken);
#endif
}

void Font::draw( const std::string& str, float x, float y, int color, bool darken )
{
#if defined(WIN32) && !defined(USE_VBO)
	// The ARM32 WGL compatibility path still uses display lists for ASCII.
	// UTF-8 text must use the Unicode-aware tessellator path instead.
	for (size_t i = 0; i < str.length(); ++i)
		if (static_cast<unsigned char>(str[i]) >= 0x80)
		{
			drawSlow(str, x, y, color, darken);
			return;
		}
#endif
#ifdef USE_VBO
	drawSlow(str, x, y, color, darken);
	return;
#endif

	if (str.empty()) return;

	if (darken) {
		int oldAlpha = color & 0xff000000;
		color = (color & 0xfcfcfc) >> 2;
		color += oldAlpha;
	}

	_textures->loadAndBindTexture(fontName);
	float r = ((color >> 16) & 0xff) / 255.0f;
	float g = ((color >> 8) & 0xff) / 255.0f;
	float b = ((color) & 0xff) / 255.0f;
	float a = ((color >> 24) & 0xff) / 255.0f;
	if (a == 0) a = 1;
	glColor4f2(r, g, b, a);

	static const std::string hex("0123456789abcdef");

	index = 0;
	glPushMatrix2();
	glTranslatef2((GLfloat)x, (GLfloat)y, 0.0f);
	for (unsigned int i = 0; i < str.length(); i++) {
		while (str.length() > i + 1 && str[i] == (char)0xA7) {
			int cc = hex.find((char)tolower(str[i + 1]));
			if (cc < 0 || cc > 15) cc = 15;
			lists[index++] = listPos + 256 + cc + (darken ? 16 : 0);

			if (index == 1024) {
				count = index;
				index = 0;
#ifndef USE_VBO
				glCallLists(count, GL_UNSIGNED_INT, lists);
#endif
				count = 1024;
			}

			i += 2;
		}

		if (i < str.length()) {
			//int ch = SharedConstants.acceptableLetters.indexOf(str.charAt(i));
			char ch = str[i];
			if (ch >= 0) {
				//ib.put(listPos + ch + 32);
				lists[index++] = listPos + ch;
			}
		}

		if (index == 1024) {
			count = index;
			index = 0;
#ifndef USE_VBO
			glCallLists(count, GL_UNSIGNED_INT, lists);
#endif
			count = 1024;
		}
	}
	count = index;
	index = 0;
#ifndef USE_VBO
	glCallLists(count, GL_UNSIGNED_INT, lists);
#endif
	glPopMatrix2();
}

int Font::width( const std::string& str )
{
	int maxLen = 0;
	int len = 0;
	bool hasPreviousGlyph = false;
	bool previousUnicode = false;
	unsigned int previousTextCodepoint = 0;
	for (size_t position = 0; position < str.length();)
	{
		const size_t colorLength = colorSequenceLength(str, position);
		if (colorLength) { position += colorLength; continue; }
		const unsigned int codepoint = nextCodepoint(str, position);
		if (codepoint == '\n')
		{
			maxLen = (std::max)(maxLen, len); len = 0;
			hasPreviousGlyph = false; previousTextCodepoint = 0;
		}
		else if (codepoint != '\r' && codepoint != '\t')
		{
			const bool unicode = !usesMojangFont(codepoint) ||
				(isAsciiPunctuation(codepoint) && asciiPunctuationUsesUnifont(str, position, previousTextCodepoint));
			const int glyphWidth = unicode ?
				(options && (options->guiScale == 1 || options->guiScale == 2) ? 10 : 8) :
				codepointWidth(codepoint);
			len += glyphWidth - (hasPreviousGlyph && unicode != previousUnicode ? 1 : 0);
			hasPreviousGlyph = true; previousUnicode = unicode;
			if (!isContextSeparator(codepoint)) previousTextCodepoint = codepoint;
		}
	}
	return (std::max)(maxLen, len);
}

int Font::codepointWidth(unsigned int codepoint) const
{
	if (usesMojangFont(codepoint) && codepoint <= 0xff)
		return charWidths[mojangGlyphIndex(codepoint)];
	return options && (options->guiScale == 1 || options->guiScale == 2) ? 10 : 8;
}

int Font::lineHeightFor(const std::string& str) const
{
	(void)str;
	return lineHeight;
}

int Font::height( const std::string& str ) {
	int h = 0;
	bool hasLine = false;
	const int textLineHeight = lineHeightFor(str);
	for (size_t position = 0; position < str.length();) {
		const size_t colorLength = colorSequenceLength(str, position);
		if (colorLength) { position += colorLength; continue; }
		const unsigned int codepoint = nextCodepoint(str, position);
		if (codepoint == '\n') hasLine = true;
		else if (codepoint != '\r') {
			if (hasLine) h += textLineHeight;
			hasLine = false;
		}
	}
	return h;
}

std::string Font::sanitize( const std::string& str )
{
	std::string sanitized(str.length() + 1, 0);
	int j = 0;

	for (size_t i = 0; i < str.length();) {
		const size_t colorLength = colorSequenceLength(str, i);
		if (colorLength) { i += colorLength; continue; }
		const size_t start = i;
		nextCodepoint(str, i);
		for (size_t byte = start; byte < i; ++byte) sanitized[j++] = str[byte];
	}
	return sanitized.erase(j);
}

void Font::drawWordWrap( const std::string& str, float x, float y, float w, int col )
{
	std::string line;
	const int textLineHeight = lineHeightFor(str);
	auto emitLine = [&]() {
		if (!line.empty()) drawShadow(line, x, y, col);
		line.clear(); y += textLineHeight;
	};
	for (size_t position = 0; position < str.length();)
	{
		const size_t start = position;
		const size_t colorLength = colorSequenceLength(str, position);
		unsigned int codepoint = 0;
		if (colorLength) position += colorLength;
		else codepoint = nextCodepoint(str, position);
		if (!colorLength && codepoint == '\n') { emitLine(); continue; }
		if (!colorLength && (codepoint == '\r' || codepoint == '\t')) continue;
		const std::string token = str.substr(start, position - start);
		if (!line.empty() && width(line + token) > w)
		{
			const size_t breakAt = line.find_last_of(" \t");
			if (breakAt != std::string::npos && breakAt > 0)
			{
				const std::string remainder = line.substr(breakAt + 1);
				line.erase(breakAt); emitLine(); line = remainder;
			}
			else emitLine();
		}
		line += token;
	}
	if (!line.empty()) drawShadow(line, x, y, col);
}

void Font::drawSlow( const std::string& str, float x, float y, int color, bool darken /*= false*/ ) {
	drawSlow(str.c_str(), x, y, color, darken);
}
void Font::drawSlow( const char* str, float x, float y, int color, bool darken /*= false*/ )
{
	if (!str) return;

	if (darken) {
		int oldAlpha = color & 0xff000000;
		color = (color & 0xfcfcfc) >> 2;
		color += oldAlpha;
	}

#if defined(WIN32)
	{
	const std::string text(str);
	const int alpha = ((color >> 24) & 0xff) ? ((color >> 24) & 0xff) : 0xff;
	const bool anaglyph = options && options->anaglyph3d;
	int currentColor = (alpha << 24) | (color & 0x00ffffff);
	TextureId activeTexture = Textures::InvalidId;
	bool batchOpen = false;
	float xOffset = 0.0f, yOffset = 0.0f;
	bool hasPreviousGlyph = false, previousUnicode = false;
	unsigned int previousTextCodepoint = 0;
	const bool largerUnifont = options && (options->guiScale == 1 || options->guiScale == 2);
	const float cellSize = largerUnifont ? 10.0f : 8.0f;
    Tesselator& t = Tesselator::instance;
	t.addOffset(x, y, 0);

	auto selectTexture = [&](TextureId texture, bool isUnifont) {
		if (texture == Textures::InvalidId) return false;
		if (!batchOpen || activeTexture != texture)
		{
			if (batchOpen) t.draw();
			_textures->bind(texture);
			const GLint filter = isUnifont && largerUnifont ? GL_LINEAR : GL_NEAREST;
			glTexParameteri2(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
			glTexParameteri2(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
			t.begin();
			setFontVertexColor(t, currentColor, false, anaglyph);
			activeTexture = texture;
			batchOpen = true;
		}
		return true;
	};
	auto drawFallback = [&]() {
		const TextureId texture = _textures->loadTexture(fontName);
		if (selectTexture(texture, false))
		{
			buildChar('?', xOffset, yOffset + 0.5f);
			xOffset += fcharWidths[(unsigned char)'?'];
		}
	};

	for (size_t position = 0; position < text.length();)
	{
		const size_t colorLength = colorSequenceLength(text, position);
		if (colorLength)
		{
			currentColor = formatCodeColor(text[position + colorLength - 1], alpha, darken);
			position += colorLength;
			if (batchOpen) setFontVertexColor(t, currentColor, false, anaglyph);
			continue;
		}
		const unsigned int codepoint = nextCodepoint(text, position);
		if (codepoint == '\n')
		{
			xOffset = 0.0f; yOffset += lineHeightFor(text);
			hasPreviousGlyph = false; previousTextCodepoint = 0;
			continue;
		}
		if (codepoint == '\r' || codepoint == '\t') continue;

		const bool unicode = !usesMojangFont(codepoint) ||
			(isAsciiPunctuation(codepoint) &&
			 asciiPunctuationUsesUnifont(text, position, previousTextCodepoint));
		if (hasPreviousGlyph && unicode != previousUnicode) xOffset -= 1.0f;
		if (!unicode && usesMojangFont(codepoint) && codepoint <= 0xff)
		{
			const TextureId texture = _textures->loadTexture(fontName);
			if (!selectTexture(texture, false)) { drawFallback(); continue; }
			const unsigned int glyphIndex = mojangGlyphIndex(codepoint);
			buildChar(static_cast<unsigned char>(glyphIndex), xOffset, yOffset + 0.5f);
			xOffset += fcharWidths[glyphIndex];
			hasPreviousGlyph = true; previousUnicode = unicode;
			if (!isContextSeparator(codepoint)) previousTextCodepoint = codepoint;
			continue;
		}

		const TextureId texture = _textures->loadTexture(unifontPageName(codepoint));
		if (selectTexture(texture, true))
		{
			buildUnicodeChar(codepoint, xOffset, yOffset);
			xOffset += cellSize;
		}
		else drawFallback();
		hasPreviousGlyph = true; previousUnicode = unicode;
		if (!isContextSeparator(codepoint)) previousTextCodepoint = codepoint;
	}
	if (batchOpen) t.draw();
	t.addOffset(-x, -y, 0);
	return;
	}
#endif

	_textures->loadAndBindTexture(fontName);

	Tesselator& t = Tesselator::instance;
	t.begin();
	int alpha = (0xff000000 & color) >> 24;
	if (!alpha) alpha = 0xff;
	t.color((color >> 16) & 0xff, (color >> 8) & 0xff, color & 0xff, alpha);
	
	t.addOffset((float)x, (float)y, 0);
	float xOffset = 0;
	float yOffset = 0;

	while (unsigned char ch = *(str++)) {
		if (ch == '\n') {
			xOffset = 0;
			yOffset += lineHeight;
		} else {
			buildChar(ch, xOffset, yOffset);
			xOffset += fcharWidths[ch];
		}
	}
	t.draw();
	t.addOffset(-(float)x, -(float)y, 0);
}

void Font::buildChar( unsigned char i, float x /*= 0*/, float y /*=0*/ )
{
	Tesselator& t = Tesselator::instance;

	//i -= _charOffset;
	//int ix = (i % _cols) * 8 + _x;
	//int iy = (i / _cols) * 8 + _y;
	float ix = (float)((i & 15) * 8);
	float iy = (float)((i >> 4) * 8);
	float s = 7.99f;

	float uo = (0.0f) / 128.0f;
	float vo = (0.0f) / 128.0f;

	t.vertexUV(x, y + s, 0, ix / 128.0f + uo, (iy + s) / 128.0f + vo);
	t.vertexUV(x + s, y + s, 0, (ix + s) / 128.0f + uo, (iy + s) / 128.0f + vo);
	t.vertexUV(x + s, y, 0, (ix + s) / 128.0f + uo, iy / 128.0f + vo);
	t.vertexUV(x, y, 0, ix / 128.0f + uo, iy / 128.0f + vo);
}

void Font::buildUnicodeChar(unsigned int codepoint, float x, float y)
{
	Tesselator& t = Tesselator::instance;
	const unsigned int slot = codepoint & 0xff;
	const float ix = static_cast<float>((slot & 15) * 16);
	const float iy = static_cast<float>((slot >> 4) * 16);
	const TextureId texture = _textures->loadTexture(unifontPageName(codepoint));
	const TextureData* image = _textures->getTemporaryTextureData(texture);
	static std::map<unsigned int, GlyphBounds> boundsCache;
	std::map<unsigned int, GlyphBounds>::iterator found = boundsCache.find(codepoint);
	if (found == boundsCache.end())
		found = boundsCache.insert(std::make_pair(codepoint, findGlyphBounds(image, slot))).first;
	const GlyphBounds& bounds = found->second;
	const int sourceWidth = bounds.right - bounds.left;
	const int sourceHeight = bounds.bottom - bounds.top;
	if (sourceWidth <= 0 || sourceHeight <= 0) return;
	const bool largerUnifont = options && (options->guiScale == 1 || options->guiScale == 2);
	const float cellSize = largerUnifont ? 10.0f : 8.0f;
	const float scale = (std::min)(0.625f, cellSize /
		static_cast<float>((std::max)(sourceWidth, sourceHeight)));
	const float displayWidth = sourceWidth * scale;
	const float displayHeight = sourceHeight * scale;
	const bool lowerLeftPunctuation = codepoint == 0x002c || codepoint == 0x002e ||
		codepoint == 0x3001 || codepoint == 0x3002 || codepoint == 0xfe10 ||
		codepoint == 0xfe11 || codepoint == 0xfe12 || codepoint == 0xff0c || codepoint == 0xff0e;
	const bool ellipsis = codepoint == 0x2026;
	const float left = lowerLeftPunctuation ? x : x + (cellSize - displayWidth) * 0.5f;
	const float top = (lowerLeftPunctuation || ellipsis)
		? y + cellSize - displayHeight : y + (cellSize - displayHeight) * 0.5f;
	const float u0 = (ix + bounds.left) / 256.0f, v0 = (iy + bounds.top) / 256.0f;
	const float u1 = (ix + bounds.right) / 256.0f, v1 = (iy + bounds.bottom) / 256.0f;
	t.vertexUV(left, top + displayHeight, 0, u0, v1);
	t.vertexUV(left + displayWidth, top + displayHeight, 0, u1, v1);
	t.vertexUV(left + displayWidth, top, 0, u1, v0);
	t.vertexUV(left, top, 0, u0, v0);
}

