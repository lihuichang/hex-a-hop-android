/*
    Hex-A-Hop - text rendering with stb_truetype

    Replaces the original src/text.cpp, which depended on SDL_ttf (FreeType).
    The public interface is unchanged: white 16px bold text is drawn directly
    into the ARGB8888 software surface "screen".
*/

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <cstdarg>
#include <string>
#include <vector>
#include <map>

#include "text.h"
#include "video.h"

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

static const float FONT_PIXEL_HEIGHT = 18.0f;
static const int BOLD_SHIFT = 1;

static std::vector<unsigned char> fontData;
static stbtt_fontinfo fontInfo;
static float fontScale = 0.0f;
static int fontAscent = 0;
static int fontLineHeight = 0;

struct Glyph
{
	int width;
	int height;
	int xoff;
	int yoff;
	float advance;
	std::vector<unsigned char> bitmap;
};

static std::map<int, Glyph*> glyphCache;

static Glyph* GetGlyph(int codepoint)
{
	std::map<int, Glyph*>::iterator it = glyphCache.find(codepoint);
	if (it != glyphCache.end())
		return it->second;

	Glyph* g = new Glyph;
	g->width = 0;
	g->height = 0;
	g->xoff = 0;
	g->yoff = 0;

	int advance = 0, lsb = 0;
	stbtt_GetCodepointHMetrics(&fontInfo, codepoint, &advance, &lsb);
	g->advance = advance * fontScale;

	unsigned char* bitmap = stbtt_GetCodepointBitmap(&fontInfo, 0, fontScale, codepoint,
	                                                 &g->width, &g->height,
	                                                 &g->xoff, &g->yoff);
	if (bitmap)
	{
		g->bitmap.assign(bitmap, bitmap + g->width * g->height);
		stbtt_FreeBitmap(bitmap, 0);
	}

	glyphCache[codepoint] = g;
	return g;
}

static void BlendGlyph(int x, int y, const Glyph* g)
{
	if (!screen || !g || g->width <= 0 || g->height <= 0)
		return;

	int x0 = x < 0 ? 0 : x;
	int y0 = y < 0 ? 0 : y;
	int x1 = x + g->width;
	int y1 = y + g->height;
	if (x1 > screen->w) x1 = screen->w;
	if (y1 > screen->h) y1 = screen->h;
	if (x0 >= x1 || y0 >= y1)
		return;

	int bpp = screen->format->BytesPerPixel;
	if (bpp != 4)
		return;

	for (int yy = y0; yy < y1; yy++)
	{
		Uint8* dst = (Uint8*)screen->pixels + yy * screen->pitch + x0 * bpp;
		const unsigned char* src = &g->bitmap[(yy - y) * g->width + (x0 - x)];

		for (int xx = x0; xx < x1; xx++, dst += bpp, src++)
		{
			unsigned alpha = *src;
			if (!alpha)
				continue;
			if (alpha == 255)
			{
				dst[0] = 255;
				dst[1] = 255;
				dst[2] = 255;
				dst[3] = 255;
				continue;
			}
			unsigned inv = 255 - alpha;
			dst[0] = (Uint8)((dst[0] * inv + 255 * alpha) / 255);
			dst[1] = (Uint8)((dst[1] * inv + 255 * alpha) / 255);
			dst[2] = (Uint8)((dst[2] * inv + 255 * alpha) / 255);
			dst[3] = 255;
		}
	}
}

/* Next UTF-8 code point; *pos is advanced. */
static int NextCodepoint(const std::string& text, size_t& pos)
{
	if (pos >= text.size())
		return -1;

	unsigned char c = (unsigned char)text[pos];
	int cp = c;
	int extra = 0;

	if (c < 0x80)
		extra = 0;
	else if ((c & 0xe0) == 0xc0)
		cp = c & 0x1f, extra = 1;
	else if ((c & 0xf0) == 0xe0)
		cp = c & 0x0f, extra = 2;
	else if ((c & 0xf8) == 0xf0)
		cp = c & 0x07, extra = 3;
	else
	{
		pos++;
		return '?';
	}

	pos++;
	for (int i = 0; i < extra; i++)
	{
		if (pos >= text.size())
			break;
		unsigned char cc = (unsigned char)text[pos];
		if ((cc & 0xc0) != 0x80)
			break;
		cp = (cp << 6) | (cc & 0x3f);
		pos++;
	}

	return cp;
}

static void DrawString(int x, int y, const std::string& text)
{
	size_t pos = 0;
	float penX = (float)x;
	int baseline = y + fontAscent;

	while (true)
	{
		int cp = NextCodepoint(text, pos);
		if (cp < 0)
			break;

		if (cp == '\r')
			continue;

		if (cp == '\n')
		{
			penX = (float)x;
			baseline += fontLineHeight;
			continue;
		}

		Glyph* g = GetGlyph(cp);
		int gx = (int)floorf(penX + 0.5f) + g->xoff;
		int gy = baseline + g->yoff;

		BlendGlyph(gx, gy, g);
		if (BOLD_SHIFT)
			BlendGlyph(gx + BOLD_SHIFT, gy, g);

		penX += g->advance;
	}
}

/*****************************************************************************/

bool TextInit(const char* base)
{
	std::string dir(base);
	/* The Chinese font also covers latin, so it is preferred. */
	const char* names[] = { "font_cn.ttf", "font.ttf" };

	std::string name;
	FILE* f = 0;

	for (int i = 0 ; i < 2 && !f ; i++)
	{
		name = dir + "/" + names[i];
		f = fopen(name.c_str(), "rb");
		if (!f)
		{
			name = dir + names[i];
			f = fopen(name.c_str(), "rb");
		}
	}

	if (!f)
	{
		fprintf(stderr, "Cannot load font `%s'.\n", name.c_str());
		return false;
	}

	fseek(f, 0, SEEK_END);
	long size = ftell(f);
	fseek(f, 0, SEEK_SET);

	fontData.resize(size > 0 ? (size_t)size : 0);
	if (size > 0 && fread(&fontData[0], 1, (size_t)size, f) != (size_t)size)
	{
		fclose(f);
		fprintf(stderr, "Cannot read font `%s'.\n", name.c_str());
		return false;
	}
	fclose(f);

	if (!stbtt_InitFont(&fontInfo, &fontData[0], stbtt_GetFontOffsetForIndex(&fontData[0], 0)))
	{
		fprintf(stderr, "Cannot parse font `%s'.\n", name.c_str());
		return false;
	}

	fontScale = stbtt_ScaleForPixelHeight(&fontInfo, FONT_PIXEL_HEIGHT);

	int ascent = 0, descent = 0, lineGap = 0;
	stbtt_GetFontVMetrics(&fontInfo, &ascent, &descent, &lineGap);

	fontAscent = (int)ceilf(ascent * fontScale);
	fontLineHeight = (int)ceilf((ascent - descent + lineGap) * fontScale);

	return true;
}

void TextFree()
{
	std::map<int, Glyph*>::iterator it;
	for (it = glyphCache.begin(); it != glyphCache.end(); ++it)
		delete it->second;
	glyphCache.clear();
	fontData.clear();
}

int TextWidth(const std::string &text_utf8)
{
	size_t pos = 0;
	float width = 0.0f;

	while (true)
	{
		int cp = NextCodepoint(text_utf8, pos);
		if (cp < 0)
			break;
		if (cp == '\n' || cp == '\r')
			continue;
		width += GetGlyph(cp)->advance;
	}

	return (int)floorf(width + 0.5f);
}

/**
 * \brief Splits a string into one or more lines.
 *
 * The string is altered by the algorithm and must thus be writable.
 *
 * \param str UTF8 string.
 * \param width Maximum line width.
 * \param split True if should interpret double spaces as line breaks.
 * \return Array of lines.
 */
static std::vector<std::string> TextWrapString(char* str, int width, bool split)
{
	int val;
	char tmp;
	char* start;
	char* end;
	char* word;
	std::vector<std::string> lines;

	if (*str == '\0')
		return lines;
	word = NULL;
	start = str;
	end = start + 1;
	while (*end != '\0')
	{
		tmp = *end;
		*end = '\0';

		if (tmp == '\n')
		{
			// Normal newline.
			lines.push_back(std::string(start));
			start = end;
			word = NULL;
		}
		else if (split && tmp == ' ' && end[1] == ' ')
		{
			// Double space break.
			lines.push_back(std::string(start));
			start = end;
			word = NULL;
			*end = tmp;
			end += 2;
			continue;
		}
		else
		{
			// Character wrap.
			if (tmp == ' ')
				word = end;
			val = TextWidth(std::string(start));
			if (val > width)
			{
				if (word != NULL)
				{
					*end = tmp;
					end = word;
					tmp = *end;
					*end = '\0';
				}
				lines.push_back(std::string(start));
				start = end;
				word = NULL;
			}
		}

		*end = tmp;
		end++;
	}
	lines.push_back(std::string(start));

	return lines;
}

int TextHeight(const std::string &text_utf8, int width)
{
	char* tmp = strdup(text_utf8.c_str());

	std::vector<std::string> lines = TextWrapString(tmp, width, false);
	int height = (int)lines.size() * fontLineHeight;

	free(tmp);
	return height;
}

void Print(int x, int y, const char * string, ...)
{
	va_list marker;
	va_start(marker, string);

	char tmp[1000];
	vsnprintf(tmp, sizeof(tmp), string, marker);
	va_end(marker);

	DrawString(x, y, std::string(tmp));
}

void PrintR(int x, int y, const char * string, ...)
{
	va_list marker;
	va_start(marker, string);

	char tmp[1000];
	vsnprintf(tmp, sizeof(tmp), string, marker);
	va_end(marker);

	std::string text(tmp);
	DrawString(x - TextWidth(text), y, text);
}

/** \brief Prints a string aligned around x
 *
 *  "  " in the string is interpreted as linebreak when split is true.
 */
void Print_Aligned(bool split, int x, int y, int width, const char * string, int align)
{
	char tmp[5000];
	ConvertToUTF8(std::string(string), tmp, sizeof(tmp) / sizeof(char));

	std::vector<std::string> lines = TextWrapString(tmp, width, split);
	std::vector<std::string>::iterator iter;

	for (iter = lines.begin(); iter != lines.end(); ++iter)
	{
		int w = TextWidth(*iter);
		int off;
		switch (align)
		{
			case 0: off = 0; break;
			case 2: off = -w; break;
			default: off = -w / 2; break;
		}
		DrawString(x + off, y, *iter);
		y += fontLineHeight;
	}
}

void PrintC(bool split, int x, int y, const char * string, ...)
{
	va_list marker;
	va_start(marker, string);

	char tmp[1000];
	vsnprintf(tmp, sizeof(tmp), string, marker);
	va_end(marker);

	Print_Aligned(split, x, y, 2 * (x < SCREEN_W - x ? x : SCREEN_W - x), tmp, 1);
}

void ConvertToUTF8(const std::string &text_locally_encoded, char *text_utf8, size_t text_utf8_length)
{
	if (text_utf8_length == 0)
		return;
	strncpy(text_utf8, text_locally_encoded.c_str(), text_utf8_length - 1);
	text_utf8[text_utf8_length - 1] = '\0';
}
