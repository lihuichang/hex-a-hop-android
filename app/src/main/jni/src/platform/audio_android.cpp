/*
    Hex-A-Hop - Android audio backend.

    This file replaces the original src/sfx.cpp, which was built on SDL_mixer.
    Sound effects are decoded to 44.1 kHz stereo PCM when the game starts;
    music is streamed from disk with stb_vorbis and mixed by the SDL audio
    callback.  The public API and the semantics of the original sound engine
    (delayed queue, fade in/out, looping music) are preserved.
*/

#include "config.h"
#include "sfx.h"
#include "system-directory.h"

#include <SDL.h>

#include <android/log.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <list>
#include <string>
#include <vector>

/* stb_vorbis is compiled as a separate C translation unit; only the entry
   points used by this file are declared here. */
extern "C"
{
typedef struct stb_vorbis stb_vorbis;
typedef struct
{
	char* alloc_buffer;
	int alloc_buffer_length_in_bytes;
} stb_vorbis_alloc;
typedef struct
{
	unsigned int sample_rate;
	int channels;
	unsigned int setup_memory_required;
	unsigned int setup_temp_memory_required;
	unsigned int temp_memory_required;
	int max_frame_size;
} stb_vorbis_info;

stb_vorbis_info stb_vorbis_get_info(stb_vorbis* f);
stb_vorbis* stb_vorbis_open_filename(const char* filename, int* error, const stb_vorbis_alloc* alloc);
int stb_vorbis_get_frame_short_interleaved(stb_vorbis* f, int num_c, short* buffer, int num_shorts);
int stb_vorbis_seek_start(stb_vorbis* f);
void stb_vorbis_close(stb_vorbis* f);
int stb_vorbis_decode_filename(const char* filename, int* channels, int* sample_rate, short** output);
}

#define SOUND_START_DELAY -0.2
#define MUSIC_VOLUME 0.55
#define EFFECT_VOLUME 0.7

static const int OUT_RATE = 44100;     /* device sample rate */
static const int OUT_SAMPLES = 1024;   /* frames per audio callback */
static const int RING_FRAMES = OUT_RATE * 2; /* decoded music buffer (2 s) */
static const int DECODE_CHUNK = 4096;  /* music frames decoded per refill */
static const int FILL_LIMIT = 4096;    /* frames synthesised per update call */
static const int MAX_CB_FRAMES = 8192;

static const char* const music_names[HHOP_MUSIC_MAX] =
{
	"music-ending",
	"music-game",
};
static const char* const sound_names[HHOP_SOUND_MAX] =
{
	"sound-builder",
	"sound-collapse",
	"sound-crack",
	"sound-death",
	"sound-disintegrate",
	"sound-explode-big",
	"sound-explode-small",
	"sound-floater-enter",
	"sound-floater-move",
	"sound-found-antiice",
	"sound-found-jump",
	"sound-ice",
	"sound-laser",
	"sound-lift-up",
	"sound-lift-down",
	"sound-spinner",
	"sound-step",
	"sound-trampoline",
	"sound-ui-fade",
	"sound-ui-menu",
	"sound-used-antiice",
	"sound-used-jump",
	"sound-win"
};

/* We store delayed sound effects in a queue and play them back when the
   time is right (same trick as the original engine). */
class SoundQueue
{
public:
	SoundQueue(int ty, double ti) : type(ty), time(ti) { }
public:
	int type;
	double time;
};

struct MusicStream
{
	MusicStream() : v(0), channels(0), rate(0), frames(0), pos(0.0) { }

	stb_vorbis* v;
	int channels;
	int rate;
	std::vector<float> pcm; /* interleaved stereo, native rate */
	std::vector<short> tmp; /* scratch buffer for one decoded frame */
	int frames;
	double pos;
};

struct Voice
{
	Voice() : type(-1), variant(0), pos(0) { }

	int type;
	int variant;
	int pos;
};

static struct
{
	SDL_AudioDeviceID dev;
	MusicStream* stream;
	std::vector<std::vector<short> > sound[HHOP_SOUND_MAX];
	std::vector<std::string> music[HHOP_MUSIC_MAX];
	Voice voices[HHOP_EFFECT_CHANNELS];
	std::list<SoundQueue> queue;
	int music_curr;
	int music_next;
	bool disable_music;
	bool disable_effects;
	float gain;
	int fade; /* 0 = steady, 1 = fading in, -1 = fading out */
	volatile bool fade_done;
	bool muted;
	float master; /* ramped towards 0 while muted */
	float ring[RING_FRAMES * 2];
	int ring_write;
	int ring_count;
} g;

static void LockAudio()
{
	if (g.dev)
		SDL_LockAudioDevice(g.dev);
}

static void UnlockAudio()
{
	if (g.dev)
		SDL_UnlockAudioDevice(g.dev);
}

/* ------------------------------------------------------------------ */
/* Audio callback                                                      */
/* ------------------------------------------------------------------ */

/* Soft knee limiter: keeps loud music plus effects from clipping harshly. */
static inline float SoftClip(float x)
{
	const float t = 0.85f;

	if (x > t)
		return t + (1.0f - t) * std::tanh((x - t) / (1.0f - t));
	if (x < -t)
		return -t - (1.0f - t) * std::tanh((-x - t) / (1.0f - t));
	return x;
}

static void AudioCallback(void* /*userdata*/, Uint8* stream, int len)
{
	short* out = (short*)stream;
	int frames = len / (int)(sizeof(short) * 2);
	if (frames > MAX_CB_FRAMES)
		frames = MAX_CB_FRAMES;
	if (frames <= 0)
		return;

	static float mix[MAX_CB_FRAMES * 2];
	for (int i = 0 ; i < frames * 2 ; i++)
		mix[i] = 0.0f;

	/* Muting ramps over 50 ms to avoid clicks. */
	{
		const float step = (float)frames / (0.05f * OUT_RATE);
		float target = g.muted ? 0.0f : 1.0f;

		if (g.master < target)
		{
			g.master += step;
			if (g.master > target)
				g.master = target;
		}
		else if (g.master > target)
		{
			g.master -= step;
			if (g.master < target)
				g.master = target;
		}
	}

	/* Streamed music with fade in/out. */
	float step = 0.0f;
	if (g.fade > 0)
		step = 1.0f / (HHOP_FADE_MUSIC_IN * 0.001f * OUT_RATE);
	else if (g.fade < 0)
		step = 1.0f / (HHOP_FADE_MUSIC_OUT * 0.001f * OUT_RATE);

	int read = (g.ring_write - g.ring_count + RING_FRAMES) % RING_FRAMES;
	for (int i = 0 ; i < frames ; i++)
	{
		if (g.fade > 0)
		{
			g.gain += step;
			if (g.gain >= 1.0f)
			{
				g.gain = 1.0f;
				g.fade = 0;
			}
		}
		else if (g.fade < 0)
		{
			g.gain -= step;
			if (g.gain <= 0.0f)
			{
				g.gain = 0.0f;
				g.fade = 0;
				g.fade_done = true;
			}
		}

		float l = 0.0f, r = 0.0f;
		if (g.ring_count > 0)
		{
			l = g.ring[read * 2];
			r = g.ring[read * 2 + 1];
			read = (read + 1) % RING_FRAMES;
			g.ring_count--;
		}

		mix[i * 2] += l * g.gain * MUSIC_VOLUME;
		mix[i * 2 + 1] += r * g.gain * MUSIC_VOLUME;
	}

	/* Sound effects. */
	for (int c = 0 ; c < HHOP_EFFECT_CHANNELS ; c++)
	{
		Voice& v = g.voices[c];
		if (v.type < 0)
			continue;

		const std::vector<short>& pcm = g.sound[v.type][v.variant];
		int total = (int)pcm.size() / 2;

		for (int i = 0 ; i < frames ; i++)
		{
			int p = v.pos + i;
			if (p >= total)
			{
				v.type = -1;
				break;
			}
			mix[i * 2] += pcm[p * 2] * (EFFECT_VOLUME / 32768.0f);
			mix[i * 2 + 1] += pcm[p * 2 + 1] * (EFFECT_VOLUME / 32768.0f);
		}

		if (v.type >= 0)
			v.pos += frames;
	}

	for (int i = 0 ; i < frames * 2 ; i++)
	{
		float s = SoftClip(mix[i] * g.master) * 32767.0f;
		if (s > 32767.0f)
			s = 32767.0f;
		else if (s < -32768.0f)
			s = -32768.0f;
		out[i] = (short)(s + (s >= 0 ? 0.5f : -0.5f));
	}
}

/* ------------------------------------------------------------------ */
/* Music streaming                                                     */
/* ------------------------------------------------------------------ */

/* Decode up to `want` frames into the stream buffer, returns nonzero if any
   frames were produced. */
static bool DecodeMusicBlock(MusicStream* m, int want)
{
	int got = 0;

	while (got < want)
	{
		int n = stb_vorbis_get_frame_short_interleaved(m->v, m->channels,
		                                               &m->tmp[0], (int)m->tmp.size());
		if (n <= 0)
			break;

		size_t need = (size_t)(m->frames + n) * 2;
		if (m->pcm.size() < need)
			m->pcm.resize(need);

		for (int i = 0 ; i < n ; i++)
		{
			float l, r;
			if (m->channels == 1)
			{
				l = r = m->tmp[i] / 32768.0f;
			}
			else
			{
				l = m->tmp[i * m->channels] / 32768.0f;
				r = m->tmp[i * m->channels + 1] / 32768.0f;
			}
			m->pcm[(m->frames + i) * 2] = l;
			m->pcm[(m->frames + i) * 2 + 1] = r;
		}

		m->frames += n;
		got += n;
	}

	return got > 0;
}

/* Make sure at least `need` frames are available from the current position,
   dropping consumed frames and looping at the end of the file. */
static bool EnsureMusicFrames(MusicStream* m, int need)
{
	if (m->pos + need <= m->frames)
		return true;

	int start = (int)m->pos;
	if (start > 0)
	{
		int remain = m->frames - start;
		if (remain > 0)
			memmove(&m->pcm[0], &m->pcm[start * 2],
			        (size_t)remain * 2 * sizeof(float));
		m->frames = remain;
		m->pos -= start;
	}

	int guard = 0;
	while (m->pos + need > m->frames && guard++ < 64)
	{
		if (!DecodeMusicBlock(m, DECODE_CHUNK))
		{
			if (!stb_vorbis_seek_start(m->v))
				return false;
		}
	}

	return m->pos + need <= m->frames;
}

/* Lock must be held. */
static void CloseMusic()
{
	if (g.stream)
	{
		stb_vorbis_close(g.stream->v);
		delete g.stream;
		g.stream = 0;
	}
	g.ring_write = 0;
	g.ring_count = 0;
	g.gain = 0.0f;
	g.fade = 0;
	g.fade_done = false;
}

/* Lock must be held. */
static bool OpenMusic(const char* path)
{
	int err = 0;

	stb_vorbis* v = stb_vorbis_open_filename(path, &err, 0);
	if (!v)
	{
		fprintf(stderr, "Cannot load music `%s' (error %d)\n", path, err);
		return false;
	}

	stb_vorbis_info info = stb_vorbis_get_info(v);

	MusicStream* m = new MusicStream();
	m->v = v;
	m->channels = info.channels;
	m->rate = (int)info.sample_rate;
	m->tmp.resize((size_t)info.max_frame_size * info.channels + info.channels);

	g.stream = m;
	g.ring_write = 0;
	g.ring_count = 0;
	g.gain = 0.0f;
	g.fade = 1; /* fade in */
	g.fade_done = false;

	__android_log_print(ANDROID_LOG_INFO, "hexahop", "music: %s (%d Hz, %d ch)",
	                    path, m->rate, m->channels);
	return true;
}

/* Lock must be held. */
static void StartMusic(int type)
{
	if (type < 0 || type >= HHOP_MUSIC_MAX)
		return;

	int size = (int)g.music[type].size();
	if (!size)
		return;

	int pick = rand() % size;
	OpenMusic(g.music[type][pick].c_str());
}

/* Convert the decoded music into device rate frames into the ring buffer. */
static void FillMusic()
{
	if (!g.stream)
		return;

	MusicStream* m = g.stream;
	double step = (double)m->rate / (double)OUT_RATE;
	int produced = 0;

	while (g.ring_count < RING_FRAMES && produced < FILL_LIMIT)
	{
		if (!EnsureMusicFrames(m, 2))
			return;

		int i0 = (int)m->pos;
		float f = (float)(m->pos - i0);
		float l = m->pcm[i0 * 2] * (1.0f - f) + m->pcm[(i0 + 1) * 2] * f;
		float r = m->pcm[i0 * 2 + 1] * (1.0f - f) + m->pcm[(i0 + 1) * 2 + 1] * f;

		g.ring[g.ring_write * 2] = l;
		g.ring[g.ring_write * 2 + 1] = r;
		g.ring_write = (g.ring_write + 1) % RING_FRAMES;
		g.ring_count++;
		m->pos += step;
		produced++;
	}
}

/* Lock must be held. */
static void PlayEffect(int type)
{
	if (type < 0 || type >= HHOP_SOUND_MAX)
		return;

	int size = (int)g.sound[type].size();
	if (!size)
		return;

	int variant = rand() % size;
	int total = (int)g.sound[type][variant].size() / 2;
	if (!total)
		return;

	/* Mix_PlayChannel(-1) semantics: use the first free channel. */
	for (int c = 0 ; c < HHOP_EFFECT_CHANNELS ; c++)
	{
		if (g.voices[c].type < 0)
		{
			g.voices[c].type = type;
			g.voices[c].variant = variant;
			g.voices[c].pos = 0;
			return;
		}
	}
}

/* ------------------------------------------------------------------ */
/* Loading                                                             */
/* ------------------------------------------------------------------ */

static void ConvertToOut(const short* src, int frames, int channels, int rate,
                         std::vector<short>& out)
{
	if (frames <= 0 || channels <= 0 || rate <= 0)
		return;

	int outFrames = frames;
	if (rate != OUT_RATE)
		outFrames = (int)((double)frames * OUT_RATE / rate + 0.5);
	if (outFrames <= 0)
		return;

	out.resize((size_t)outFrames * 2);

	double step = (double)rate / (double)OUT_RATE;

	for (int i = 0 ; i < outFrames ; i++)
	{
		double p = i * step;
		int i0 = (int)p;
		if (i0 >= frames)
			i0 = frames - 1;
		int i1 = (i0 + 1 < frames) ? i0 + 1 : i0;
		double f = p - i0;

		for (int c = 0 ; c < 2 ; c++)
		{
			int sc = (channels == 1) ? 0 : (c < channels ? c : channels - 1);
			double s = src[i0 * channels + sc] * (1.0 - f)
			         + src[i1 * channels + sc] * f;
			out[i * 2 + c] = (short)(s + (s >= 0 ? 0.5 : -0.5));
		}
	}
}

static void LoadEffect(const char* path, const char* name, int type)
{
	int channels = 0;
	int rate = 0;
	short* data = 0;

	int frames = stb_vorbis_decode_filename(path, &channels, &rate, &data);
	if (frames <= 0 || !data || channels <= 0)
	{
		fprintf(stderr, "Cannot load effect `%s'\n", name);
		free(data);
		return;
	}

	std::vector<short> pcm;
	ConvertToOut(data, frames, channels, rate, pcm);
	free(data);

	g.sound[type].push_back(std::vector<short>());
	g.sound[type].back().swap(pcm);
}

static void LoadAudioFiles(const char* path)
{
	lisysDir* dir = lisys_dir_open(path);
	if (!dir)
	{
		fprintf(stderr, "Cannot open data directory `%s'\n", path);
		return;
	}

	lisys_dir_set_filter(dir, LISYS_DIR_FILTER_FILES);
	if (!lisys_dir_scan(dir))
	{
		lisys_dir_free(dir);
		return;
	}

	for (int i = 0 ; i < lisys_dir_get_count(dir) ; i++)
	{
		const char* name = lisys_dir_get_name(dir, i);
		char* pth = lisys_dir_get_path(dir, i);
		int len = (int)strlen(name);

		/* Only Ogg Vorbis files (the data directory also holds the licence
		   notes named <file>.ogg.xml). */
		if (pth && len > 4 && strcmp(name + len - 4, ".ogg") == 0)
		{
			for (int j = 0 ; j < HHOP_MUSIC_MAX ; j++)
				if (strstr(name, music_names[j]) == name)
					g.music[j].push_back(std::string(pth));

			for (int j = 0 ; j < HHOP_SOUND_MAX ; j++)
				if (strstr(name, sound_names[j]) == name)
					LoadEffect(pth, name, j);
		}

		free(pth);
	}

	lisys_dir_free(dir);

	int effects = 0;
	int music = 0;
	for (int j = 0 ; j < HHOP_SOUND_MAX ; j++)
		effects += (int)g.sound[j].size();
	for (int j = 0 ; j < HHOP_MUSIC_MAX ; j++)
		music += (int)g.music[j].size();

	__android_log_print(ANDROID_LOG_INFO, "hexahop", "audio: %d effects, %d music tracks",
	                    effects, music);
}

/* ------------------------------------------------------------------ */
/* Public API (see sfx.h)                                              */
/* ------------------------------------------------------------------ */

void InitSound(const char* path)
{
	srand((unsigned)time(0));

	g.dev = 0;
	g.stream = 0;
	g.music_curr = -1;
	g.music_next = -1;
	g.disable_music = false;
	g.disable_effects = false;
	g.gain = 0.0f;
	g.fade = 0;
	g.fade_done = false;
	g.muted = false;
	g.master = 1.0f;
	g.ring_write = 0;
	g.ring_count = 0;

	if (SDL_InitSubSystem(SDL_INIT_AUDIO) < 0)
	{
		fprintf(stderr, "Initializing audio failed: %s\n", SDL_GetError());
		return;
	}

	SDL_AudioSpec want;
	SDL_AudioSpec have;
	SDL_zero(want);
	SDL_zero(have);
	want.freq = OUT_RATE;
	want.format = AUDIO_S16SYS;
	want.channels = 2;
	want.samples = OUT_SAMPLES;
	want.callback = AudioCallback;
	want.userdata = 0;

	g.dev = SDL_OpenAudioDevice(0, 0, &want, &have, 0);
	if (!g.dev)
	{
		fprintf(stderr, "Initializing audio failed: %s\n", SDL_GetError());
		return;
	}

	LoadAudioFiles(path);

	SDL_PauseAudioDevice(g.dev, 0);
}

void FreeSound()
{
	if (!g.dev)
		return;

	LockAudio();
	CloseMusic();
	g.queue.clear();
	UnlockAudio();

	SDL_CloseAudioDevice(g.dev);
	g.dev = 0;

	for (int j = 0 ; j < HHOP_SOUND_MAX ; j++)
		g.sound[j].clear();
	for (int j = 0 ; j < HHOP_MUSIC_MAX ; j++)
		g.music[j].clear();
}

void PauseSound(bool paused)
{
	if (!g.dev)
		return;

	SDL_PauseAudioDevice(g.dev, paused ? 1 : 0);
}

void MuteSound(bool muted)
{
	if (!g.dev || g.muted == muted)
		return;

	LockAudio();
	g.muted = muted;
	UnlockAudio();

	__android_log_print(ANDROID_LOG_INFO, "hexahop", "mute: %d", (int)muted);
}

void PlayMusic(int type)
{
	if (!g.dev || g.disable_music)
		return;

	LockAudio();
	if (g.music_curr != type || g.music_next != type)
	{
		g.music_curr = -2;
		g.music_next = type;
		if (g.stream)
		{
			g.fade = -1;
			g.fade_done = false;
		}
	}
	UnlockAudio();
}

void PlaySound(int type)
{
	if (!g.dev || g.disable_effects)
		return;

	LockAudio();
	PlayEffect(type);
	UnlockAudio();
}

void QueueSound(int type, double time)
{
	if (!g.dev || g.disable_effects)
		return;

	LockAudio();
	g.queue.push_back(SoundQueue(type, time + SOUND_START_DELAY));
	UnlockAudio();
}

void ToggleMusic()
{
	if (!g.dev)
		return;

	LockAudio();
	g.disable_music = !g.disable_music;
	if (g.disable_music)
		CloseMusic();
	UnlockAudio();
}

void ToggleEffects()
{
	if (!g.dev)
		return;

	LockAudio();
	g.disable_effects = !g.disable_effects;
	if (g.disable_effects)
	{
		for (int c = 0 ; c < HHOP_EFFECT_CHANNELS ; c++)
			g.voices[c].type = -1;
		g.queue.clear();
	}
	UnlockAudio();
}

void UndoSound()
{
	if (!g.dev)
		return;

	LockAudio();
	g.queue.clear();
	UnlockAudio();
}

void UpdateSound(double time)
{
	if (!g.dev)
		return;

	LockAudio();

	/* Play the effects whose time has come. */
	while (true)
	{
		std::list<SoundQueue>::iterator i;
		std::list<SoundQueue>::iterator hit = g.queue.end();

		for (i = g.queue.begin() ; i != g.queue.end() ; ++i)
		{
			if (time >= i->time)
			{
				hit = i;
				break;
			}
		}

		if (hit == g.queue.end())
			break;

		int type = hit->type;
		g.queue.erase(hit);

		if (!g.disable_effects)
			PlayEffect(type);
	}

	if (!g.disable_music)
	{
		if (g.fade < 0 && g.fade_done)
			CloseMusic();

		if (!g.stream)
		{
			StartMusic(g.music_next);
			g.music_curr = g.music_next;
		}

		FillMusic();
	}

	UnlockAudio();
}
