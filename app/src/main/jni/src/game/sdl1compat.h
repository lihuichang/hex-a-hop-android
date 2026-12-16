/* Compatibility helpers for code originally written against SDL 1.2. */

#ifndef __HHOP_SDL1COMPAT_H__
#define __HHOP_SDL1COMPAT_H__

#include <SDL.h>
#include <map>

/* SDL 1.2 constant used by the original code when setting colour keys. */
#ifndef SDL_SRCCOLORKEY
#define SDL_SRCCOLORKEY SDL_TRUE
#endif

/* SDL 1.2 keypad key names. */
#define SDLK_KP0 SDLK_KP_0
#define SDLK_KP1 SDLK_KP_1
#define SDLK_KP2 SDLK_KP_2
#define SDLK_KP3 SDLK_KP_3
#define SDLK_KP4 SDLK_KP_4
#define SDLK_KP5 SDLK_KP_5
#define SDLK_KP6 SDLK_KP_6
#define SDLK_KP7 SDLK_KP_7
#define SDLK_KP8 SDLK_KP_8
#define SDLK_KP9 SDLK_KP_9

/* SDL 1.2 window caption API (no window handle available in the original code). */
void SetWindowCaption(const char* title, const char* icon);
#define SDL_WM_SetCaption SetWindowCaption

/* Replaces SDL_DisplayFormat(): convert to the screen pixel format while
   keeping the colour key of the source surface. */
SDL_Surface* ConvertToScreenFormat(SDL_Surface* src);

/* SDL 1.2 kept keyboard state in an array indexed by key symbol.  SDL 2 key
   symbols do not fit in an array, so a sparse table is used instead.  Values:
   0 = up, 2 = pressed this frame, 1 = held. */
class KeyState
{
public:
	int operator[](int key) const
	{
		std::map<int, int>::const_iterator i = values.find(key);
		return i == values.end() ? 0 : i->second;
	}
	void Set(int key, int value)
	{
		if (value)
			values[key] = value;
		else
			values.erase(key);
	}
	void Clear() { values.clear(); }
	void Age()
	{
		std::map<int, int>::iterator i;
		for (i = values.begin(); i != values.end(); ++i)
			if (i->second)
				i->second = 1;
	}
private:
	std::map<int, int> values;
};

#endif
