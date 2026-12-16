/*
    Hex-A-Hop - Android platform layer (SDL 2)

    This file replaces the original src/gfx.cpp, which relied on the SDL 1.2
    video API.  The game logic keeps drawing into the 640x480 software surface
    "screen"; the surface is uploaded to a streaming texture every frame and
    scaled to the device screen (letterboxed) by the renderer's logical size.
*/

#include "config.h"
#include "i18n.h"
#include "state.h"
#include "sfx.h"
#include "text.h"
#include "video.h"

#include <SDL.h>
#include <SDL_system.h>
#include <jni.h>

#include <cmath>
#include <mutex>
#include <utility>
#include <vector>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

StateMakerBase* StateMakerBase::first = 0;
State* StateMakerBase::current = 0;

int mouse_buttons = 0;
int mousex = 10, mousey = 10;
int noMouse = 0;
int quitting = 0;

double stylusx = 0, stylusy = 0;
int stylusok = 0;
float styluspressure = 0;

SDL_Surface * screen = 0;
String base_path;

bool fullscreen = false;

static SDL_Window* g_window = 0;
static SDL_Renderer* g_renderer = 0;
static SDL_Texture* g_texture = 0;
static bool g_paused = false;

static int touchFingers = 0;
static bool touchMulti = false;
static bool touchHeld = false;

/* ------------------------------------------------------------------ */
/* On-screen controls, drawn in the letterbox bars                     */
/* ------------------------------------------------------------------ */

enum
{
	CTL_UP, CTL_UPRIGHT, CTL_DOWNRIGHT, CTL_DOWN, CTL_DOWNLEFT, CTL_UPLEFT,
	CTL_MENU, CTL_UNDO,
	CTL_COUNT
};

struct ControlLayout
{
	bool visible;
	int ow, oh;
	float viewX, viewY, viewW, viewH;
	float padX, padY, padR, knobR;
	float menuX, menuY, menuR;
	float undoX, undoY;
};

static volatile int ctlPressed = -1;
static std::mutex ctlMutex;
static std::vector<std::pair<int, bool> > ctlQueue;

static ControlLayout ComputeLayout(int ow, int oh)
{
	ControlLayout l;
	memset(&l, 0, sizeof(l));

	if (ow <= 0 || oh <= 0)
		return l;

	float scale = std::min((float)ow / SCREEN_W, (float)oh / SCREEN_H);
	float vw = SCREEN_W * scale;
	float vh = SCREEN_H * scale;

	l.ow = ow;
	l.oh = oh;
	l.viewW = vw;
	l.viewH = vh;
	l.viewX = (ow - vw) * 0.5f;
	l.viewY = (oh - vh) * 0.5f;

	float left = l.viewX;
	float right = ow - (l.viewX + vw);
	if (left < 110.0f || right < 110.0f)
		return l; /* No room for touch controls. */

	l.visible = true;

	l.padX = left * 0.5f;
	l.padY = l.viewY + vh * 0.5f;
	l.padR = std::min(left * 0.34f, vh * 0.20f);
	l.knobR = std::min(l.padR * 0.46f, left * 0.16f);

	l.menuR = std::min(right * 0.22f, vh * 0.10f);
	l.menuX = l.viewX + vw + right * 0.5f;
	l.menuY = l.viewY + vh * 0.32f;
	l.undoX = l.menuX;
	l.undoY = l.viewY + vh * 0.62f;

	return l;
}

static void ControlCenter(const ControlLayout& l, int i, float* x, float* y)
{
	const float s3 = 0.86602540f;

	switch (i)
	{
		case CTL_UP:        *x = l.padX;             *y = l.padY - l.padR; break;
		case CTL_UPRIGHT:   *x = l.padX + s3 * l.padR; *y = l.padY - l.padR * 0.5f; break;
		case CTL_DOWNRIGHT: *x = l.padX + s3 * l.padR; *y = l.padY + l.padR * 0.5f; break;
		case CTL_DOWN:      *x = l.padX;             *y = l.padY + l.padR; break;
		case CTL_DOWNLEFT:  *x = l.padX - s3 * l.padR; *y = l.padY + l.padR * 0.5f; break;
		case CTL_UPLEFT:    *x = l.padX - s3 * l.padR; *y = l.padY - l.padR * 0.5f; break;
		case CTL_MENU:      *x = l.menuX;            *y = l.menuY; break;
		default:            *x = l.undoX;            *y = l.undoY; break;
	}
}

static int HitControl(const ControlLayout& l, float x, float y)
{
	if (!l.visible)
		return -1;

	for (int i = 0 ; i < CTL_COUNT ; i++)
	{
		float cx, cy;
		ControlCenter(l, i, &cx, &cy);
		float r = (i >= CTL_MENU) ? l.menuR : l.knobR;
		float dx = x - cx;
		float dy = y - cy;
		if (dx * dx + dy * dy <= r * r * 1.4f)
			return i;
	}

	return -1;
}

static int ControlKey(int button)
{
	switch (button)
	{
		case CTL_UP:        return 'w';
		case CTL_UPRIGHT:   return 'e';
		case CTL_DOWNRIGHT: return 'd';
		case CTL_DOWN:      return 's';
		case CTL_DOWNLEFT:  return 'a';
		case CTL_UPLEFT:    return 'q';
		case CTL_MENU:      return SDLK_ESCAPE;
		case CTL_UNDO:      return 'u';
		default:            return 0;
	}
}

static void QueueControl(int button, bool down)
{
	std::lock_guard<std::mutex> lock(ctlMutex);
	ctlQueue.push_back(std::make_pair(button, down));
}

static void DrawCircle(float cx, float cy, float r, SDL_Color c)
{
	const int seg = 24;
	SDL_Vertex v[3 * 24];

	for (int i = 0 ; i < seg ; i++)
	{
		float a0 = (float)i * 6.28318530f / seg;
		float a1 = (float)(i + 1) * 6.28318530f / seg;

		v[i * 3 + 0].position.x = cx;
		v[i * 3 + 0].position.y = cy;
		v[i * 3 + 1].position.x = cx + cosf(a0) * r;
		v[i * 3 + 1].position.y = cy + sinf(a0) * r;
		v[i * 3 + 2].position.x = cx + cosf(a1) * r;
		v[i * 3 + 2].position.y = cy + sinf(a1) * r;

		for (int k = 0 ; k < 3 ; k++)
		{
			v[i * 3 + k].color = c;
			v[i * 3 + k].tex_coord.x = 0.0f;
			v[i * 3 + k].tex_coord.y = 0.0f;
		}
	}

	SDL_RenderGeometry(g_renderer, 0, v, seg * 3, 0, 0);
}

static void DrawTriangle(float x0, float y0, float x1, float y1,
                         float x2, float y2, SDL_Color c)
{
	SDL_Vertex v[3];

	v[0].position.x = x0; v[0].position.y = y0;
	v[1].position.x = x1; v[1].position.y = y1;
	v[2].position.x = x2; v[2].position.y = y2;

	for (int i = 0 ; i < 3 ; i++)
	{
		v[i].color = c;
		v[i].tex_coord.x = 0.0f;
		v[i].tex_coord.y = 0.0f;
	}

	SDL_RenderGeometry(g_renderer, 0, v, 3, 0, 0);
}

static void DrawLine(float x0, float y0, float x1, float y1, float t, SDL_Color c)
{
	float dx = x1 - x0;
	float dy = y1 - y0;
	float len = sqrtf(dx * dx + dy * dy);
	if (len < 0.001f)
		return;

	float nx = -dy / len * t * 0.5f;
	float ny = dx / len * t * 0.5f;

	SDL_Vertex v[6];

	v[0].position.x = x0 + nx; v[0].position.y = y0 + ny;
	v[1].position.x = x1 + nx; v[1].position.y = y1 + ny;
	v[2].position.x = x1 - nx; v[2].position.y = y1 - ny;

	v[3].position.x = x0 + nx; v[3].position.y = y0 + ny;
	v[4].position.x = x1 - nx; v[4].position.y = y1 - ny;
	v[5].position.x = x0 - nx; v[5].position.y = y0 - ny;

	for (int i = 0 ; i < 6 ; i++)
	{
		v[i].color = c;
		v[i].tex_coord.x = 0.0f;
		v[i].tex_coord.y = 0.0f;
	}

	SDL_RenderGeometry(g_renderer, 0, v, 6, 0, 0);
}

static void DrawControls()
{
	if (!g_renderer)
		return;

	int ow = 0, oh = 0;
	if (SDL_GetRendererOutputSize(g_renderer, &ow, &oh) != 0)
		return;

	ControlLayout l = ComputeLayout(ow, oh);
	if (!l.visible)
		return;

	SDL_RenderSetLogicalSize(g_renderer, 0, 0);
	SDL_SetRenderDrawBlendMode(g_renderer, SDL_BLENDMODE_BLEND);

	const SDL_Color base = { 18, 24, 30, 150 };
	const SDL_Color high = { 60, 130, 150, 220 };
	const SDL_Color ink = { 200, 225, 235, 220 };

	int pressed = ctlPressed;

	for (int i = 0 ; i < CTL_COUNT ; i++)
	{
		if (i == CTL_UNDO || i == CTL_MENU)
			continue;

		float cx, cy;
		ControlCenter(l, i, &cx, &cy);
		DrawCircle(cx, cy, l.knobR, i == pressed ? high : base);

		float dx = cx - l.padX;
		float dy = cy - l.padY;
		float len = sqrtf(dx * dx + dy * dy);
		if (len < 0.001f)
			continue;
		dx /= len;
		dy /= len;

		float nx = -dy;
		float ny = dx;
		float apexX = cx + dx * l.knobR * 0.55f;
		float apexY = cy + dy * l.knobR * 0.55f;
		float armX = cx - dx * l.knobR * 0.10f;
		float armY = cy - dy * l.knobR * 0.10f;
		float w = l.knobR * 0.36f;
		float thick = l.knobR * 0.20f;
		float tipX[2], tipY[2];

		for (int s = 0 ; s < 2 ; s++)
		{
			float side = s ? 1.0f : -1.0f;
			float ex = armX + nx * w * side;
			float ey = armY + ny * w * side;

			DrawLine(ex, ey, apexX, apexY, thick, ink);

			/* Outermost corner of this stroke's end cap: the prong of the tip. */
			float vx = apexX - ex;
			float vy = apexY - ey;
			float vl = sqrtf(vx * vx + vy * vy);
			if (vl < 0.001f)
			{
				tipX[s] = apexX;
				tipY[s] = apexY;
				continue;
			}
			vx /= vl;
			vy /= vl;
			float px = -vy;
			float py = vx;
			if (px * dx + py * dy < 0.0f)
			{
				px = -px;
				py = -py;
			}
			tipX[s] = apexX + px * thick * 0.5f;
			tipY[s] = apexY + py * thick * 0.5f;
		}

		/* Fill the notch between the two prongs so the tip comes to a point. */
		DrawTriangle(tipX[0], tipY[0], tipX[1], tipY[1], apexX, apexY, ink);
	}

	/* Menu button: three bars. */
	DrawCircle(l.menuX, l.menuY, l.menuR, pressed == CTL_MENU ? high : base);
	{
		float bw = l.menuR * 1.05f;
		float bh = std::max(2.0f, l.menuR * 0.14f);

		SDL_SetRenderDrawColor(g_renderer, ink.r, ink.g, ink.b, ink.a);
		for (int i = -1 ; i <= 1 ; i++)
		{
			SDL_Rect r;
			r.x = (int)(l.menuX - bw * 0.5f);
			r.y = (int)(l.menuY + i * l.menuR * 0.40f - bh * 0.5f);
			r.w = (int)bw;
			r.h = (int)bh;
			SDL_RenderFillRect(g_renderer, &r);
		}
	}

	/* Undo button: two chevrons pointing left. */
	DrawCircle(l.undoX, l.undoY, l.menuR, pressed == CTL_UNDO ? high : base);
	{
		float h = l.menuR * 0.45f;
		float w = l.menuR * 0.34f;

		for (int i = 0 ; i < 2 ; i++)
		{
			float ox = l.undoX + (i == 0 ? -l.menuR * 0.26f : l.menuR * 0.28f);
			DrawTriangle(ox - w, l.undoY,
			             ox + w * 0.6f, l.undoY - h,
			             ox + w * 0.6f, l.undoY + h, ink);
		}
	}

	SDL_SetRenderDrawBlendMode(g_renderer, SDL_BLENDMODE_NONE);
	SDL_RenderSetLogicalSize(g_renderer, SCREEN_W, SCREEN_H);
}

/* Called from the main loop: forwards queued control presses to the game. */
static void ApplyControlEvents()
{
	std::vector<std::pair<int, bool> > events;

	{
		std::lock_guard<std::mutex> lock(ctlMutex);
		events.swap(ctlQueue);
	}

	for (size_t i = 0 ; i < events.size() ; i++)
	{
		if (!StateMakerBase::current)
			continue;

		int key = ControlKey(events[i].first);
		if (!key)
			continue;

		if (events[i].second)
			StateMakerBase::current->KeyPressed(key, 0);
		else
			StateMakerBase::current->KeyReleased(key);
	}
}

extern "C" JNIEXPORT jboolean JNICALL
Java_org_hexahop_HexAHopActivity_nativeControlTouch(JNIEnv*, jclass,
                                                    jint action, jfloat x, jfloat y,
                                                    jint width, jint height)
{
	ControlLayout l = ComputeLayout(width, height);
	if (width <= 0 || height <= 0)
		return JNI_FALSE;

	bool inView = x >= l.viewX && x < l.viewX + l.viewW &&
	              y >= l.viewY && y < l.viewY + l.viewH;

	if (!inView)
	{
		/* Touches in the letterbox bars only ever reach the on-screen
		   controls; everything else there is swallowed. */
		if (action == 0) /* ACTION_DOWN */
		{
			int button = l.visible ? HitControl(l, x, y) : -1;
			ctlPressed = button;
			if (button >= 0)
				QueueControl(button, true);
		}
		else if (action != 2) /* anything but ACTION_MOVE */
		{
			if (ctlPressed >= 0)
			{
				QueueControl(ctlPressed, false);
				ctlPressed = -1;
			}
		}

		return JNI_TRUE;
	}

	/* Inside the game area: only clean up a control that is being released. */
	if (ctlPressed >= 0 && (action == 1 || action == 3 || action == 5 || action == 6))
	{
		QueueControl(ctlPressed, false);
		ctlPressed = -1;
		return JNI_TRUE;
	}

	return JNI_FALSE;
}

void SetWindowCaption(const char* title, const char* /*icon*/)
{
	if (g_window)
		SDL_SetWindowTitle(g_window, title);
}

SDL_Surface* ConvertToScreenFormat(SDL_Surface* src)
{
	if (!src || !screen)
		return 0;

	SDL_Surface* out = SDL_ConvertSurface(src, screen->format, 0);
	if (!out)
		return 0;

	Uint32 key;
	if (SDL_GetColorKey(src, &key) == 0)
		SDL_SetColorKey(out, SDL_TRUE, key);

	SDL_SetSurfaceBlendMode(out, SDL_BLENDMODE_NONE);
	return out;
}

static void InitScreen()
{
	if (g_window)
		return;

	SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");

	g_window = SDL_CreateWindow(PACKAGE_NAME,
	                            SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
	                            SCREEN_W, SCREEN_H,
	                            SDL_WINDOW_SHOWN);
	if (!g_window)
	{
		fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
		return;
	}

	g_renderer = SDL_CreateRenderer(g_window, -1, SDL_RENDERER_ACCELERATED);
	if (!g_renderer)
	{
		fprintf(stderr, "SDL_CreateRenderer failed: %s\n", SDL_GetError());
		return;
	}

	SDL_RenderSetLogicalSize(g_renderer, SCREEN_W, SCREEN_H);

	g_texture = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_ARGB8888,
	                              SDL_TEXTUREACCESS_STREAMING, SCREEN_W, SCREEN_H);
	if (!g_texture)
	{
		fprintf(stderr, "SDL_CreateTexture failed: %s\n", SDL_GetError());
		return;
	}
	SDL_SetTextureBlendMode(g_texture, SDL_BLENDMODE_NONE);

	screen = SDL_CreateRGBSurface(0, SCREEN_W, SCREEN_H, 32,
	                              0x00ff0000, 0x0000ff00, 0x000000ff, 0xff000000);
	if (screen)
		SDL_FillRect(screen, 0, SDL_MapRGB(screen->format, 0, 0, 0));
}

void ToggleFullscreen()
{
	/* The Android window is always fullscreen. */
	if (StateMakerBase::current)
		StateMakerBase::current->ScreenModeChanged();
}

static void PresentScreen()
{
	if (!g_renderer || !g_texture || !screen)
		return;

	SDL_UpdateTexture(g_texture, 0, screen->pixels, screen->pitch);
	SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255);
	SDL_RenderClear(g_renderer);
	SDL_RenderCopy(g_renderer, g_texture, 0, 0);
	DrawControls();
	SDL_RenderPresent(g_renderer);
}

static String GetBasePath()
{
	String path;

	const char* internal = SDL_AndroidGetInternalStoragePath();
	if (internal)
	{
		std::string dir(internal);
		dir += "/data/";
		path = dir.c_str();
	}
	else
		path = "./data/";

	return path;
}

char* LoadSaveDialog(bool /*save*/, bool /*levels*/, const char * /*title*/)
{
	/* No native file dialogs on Android. */
	return 0;
}

static void HandleKey(int key, int mod)
{
	/* The Android back button acts as the Escape key (game menu). */
	if (key == SDLK_AC_BACK)
		key = SDLK_ESCAPE;

	if (StateMakerBase::current->KeyPressed(key, mod))
		return;

	if ((mod & (KMOD_ALT | KMOD_CTRL)) == 0)
		StateMakerBase::GetNew(key);
}

static void GameMouse(int x, int y, int button, bool down)
{
	if (!StateMakerBase::current)
		return;

	int mask = 1 << (button - 1);
	int pressed = 0;
	int released = 0;

	if (down)
	{
		mouse_buttons |= mask;
		pressed = mask;
	}
	else
	{
		mouse_buttons &= ~mask;
		released = mask;
	}

	noMouse = 0;
	StateMakerBase::current->Mouse(x, y, x - mousex, y - mousey,
	                               pressed, released, mouse_buttons);
	mousex = x;
	mousey = y;
}

/* Convert a normalised touch position to the 640x480 game coordinate space.
   SDL's Android backend reports finger positions already normalised to the
   renderer viewport (the letterboxed game area), so a plain scale is enough. */
static void TouchToGame(const SDL_TouchFingerEvent& t, int* outX, int* outY)
{
	*outX = (int)(t.x * SCREEN_W + 0.5f);
	*outY = (int)(t.y * SCREEN_H + 0.5f);

	if (*outX < 0) *outX = 0;
	if (*outY < 0) *outY = 0;
	if (*outX >= SCREEN_W) *outX = SCREEN_W - 1;
	if (*outY >= SCREEN_H) *outY = SCREEN_H - 1;
}

static void HandleFingerDown(const SDL_TouchFingerEvent& t)
{
	int x = 0, y = 0;
	TouchToGame(t, &x, &y);

	touchFingers++;
	if (touchFingers > 1)
	{
		touchMulti = true;
		return;
	}

	touchMulti = false;
	touchHeld = false;

	/* Press immediately and keep the button down while the finger stays on
	   the screen.  The original game moves the girl towards the cursor while
	   the left button is held, so dragging works like a virtual stick. */
	GameMouse(x, y, 1, true);
	touchHeld = true;
}

static void HandleFingerMotion(const SDL_TouchFingerEvent& t)
{
	int x = 0, y = 0;
	TouchToGame(t, &x, &y);

	if (touchFingers > 1)
	{
		touchMulti = true;
		return;
	}

	if (!touchHeld)
		return;

	GameMouse(x, y, 1, false);
}

static void HandleFingerUp(const SDL_TouchFingerEvent& t)
{
	int x = 0, y = 0;
	TouchToGame(t, &x, &y);

	if (touchFingers > 0)
		touchFingers--;

	if (touchMulti)
	{
		if (touchFingers == 0)
		{
			if (touchHeld)
			{
				GameMouse(x, y, 1, false);
				touchHeld = false;
			}

			/* Two finger tap opens the in-game menu (Escape). */
			if (StateMakerBase::current)
				StateMakerBase::current->KeyPressed(SDLK_ESCAPE, 0);
			touchMulti = false;
		}
		return;
	}

	if (touchHeld)
	{
		GameMouse(x, y, 1, false);
		touchHeld = false;
	}
}

static void HandleEvent(SDL_Event& e)
{
	switch (e.type)
	{
		case SDL_QUIT:
		case SDL_APP_TERMINATING:
			quitting = 1;
			break;

		case SDL_APP_WILLENTERBACKGROUND:
			g_paused = true;
			PauseSound(true);
			break;

		case SDL_APP_DIDENTERFOREGROUND:
			g_paused = false;
			PauseSound(false);
			break;

		case SDL_FINGERDOWN:
			HandleFingerDown(e.tfinger);
			break;

		case SDL_FINGERMOTION:
			HandleFingerMotion(e.tfinger);
			break;

		case SDL_FINGERUP:
			HandleFingerUp(e.tfinger);
			break;

		case SDL_MOUSEMOTION:
			noMouse = 0;
			StateMakerBase::current->Mouse(e.motion.x, e.motion.y,
			                               e.motion.x - mousex, e.motion.y - mousey,
			                               0, 0, mouse_buttons);
			mousex = e.motion.x;
			mousey = e.motion.y;
			break;

		case SDL_MOUSEBUTTONDOWN:
			noMouse = 0;
			mouse_buttons |= 1 << (e.button.button - 1);
			StateMakerBase::current->Mouse(e.button.x, e.button.y,
			                               e.button.x - mousex, e.button.y - mousey,
			                               1 << (e.button.button - 1), 0, mouse_buttons);
			mousex = e.button.x;
			mousey = e.button.y;
			break;

		case SDL_MOUSEBUTTONUP:
			noMouse = 0;
			mouse_buttons &= ~(1 << (e.button.button - 1));
			StateMakerBase::current->Mouse(e.button.x, e.button.y,
			                               e.button.x - mousex, e.button.y - mousey,
			                               0, 1 << (e.button.button - 1), mouse_buttons);
			mousex = e.button.x;
			mousey = e.button.y;
			break;

		case SDL_KEYUP:
		{
			int key = e.key.keysym.sym;
			if (key == SDLK_AC_BACK)
				key = SDLK_ESCAPE;
			if (StateMakerBase::current)
				StateMakerBase::current->KeyReleased(key);
			break;
		}

		case SDL_KEYDOWN:
			HandleKey(e.key.keysym.sym, e.key.keysym.mod);
			break;

		default:
			break;
	}
}

int main(int /*argc*/, char * /*argv*/[])
{
	const char* internal = SDL_AndroidGetInternalStoragePath();
	if (internal)
		setenv("HOME", internal, 1);

	base_path = GetBasePath();

	/* Touch input is handled explicitly (see HandleFingerDown). */
	SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");

	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) < 0)
	{
		fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
		return 1;
	}

	if (!TextInit(base_path))
		return 1;

	InitSound(base_path);
	InitScreen();

	StateMakerBase::GetNew();

	Uint32 lastFrame = SDL_GetTicks();

	while (!quitting)
	{
		SDL_Event e;
		while (SDL_PollEvent(&e))
			HandleEvent(e);

		if (quitting)
			break;

		if (g_paused || !StateMakerBase::current)
		{
			SDL_Delay(50);
			lastFrame = SDL_GetTicks();
			continue;
		}

		Uint32 now = SDL_GetTicks();
		double timedelta = (now - lastFrame) / 1000.0;
		lastFrame = now;
		if (timedelta > 0.04)
			timedelta = 0.04;

		UpdateSound(-1.0);
		MuteSound(StateMakerBase::current->MenuOpen());
		ApplyControlEvents();

		StateMakerBase::current->Update(timedelta);

		if (!noMouse)
			StateMakerBase::current->Mouse(mousex, mousey, 0, 0, 0, 0, mouse_buttons);

		StateMakerBase::current->Render();
		PresentScreen();

		Uint32 frameTime = SDL_GetTicks() - now;
		if (frameTime < 16)
			SDL_Delay(16 - frameTime);
	}

	TextFree();
	FreeSound();

	if (g_texture)
		SDL_DestroyTexture(g_texture);
	if (g_renderer)
		SDL_DestroyRenderer(g_renderer);
	if (g_window)
		SDL_DestroyWindow(g_window);
	if (screen)
		SDL_FreeSurface(screen);

	SDL_Quit();
	return 0;
}
