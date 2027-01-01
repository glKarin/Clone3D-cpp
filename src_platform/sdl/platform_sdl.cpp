// platform_sdl.cpp - Storage paths, logging, and native SceAudio 48kHz stereo mixer.
#include "platform_sys.h"
#include "assets.h"
#include "jar_unpack.h"
#include "midi_synth.h"
#include "ch.h"

#include <SDL.h>

#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cassert>
#include <filesystem>


namespace platform {
namespace {

constexpr const char* kBaseDir = "data/Clone3D";
constexpr const char* kSaveDir = "data/Clone3D/saves";
constexpr const char* kPortLog = "data/Clone3D/port.log";
constexpr const char* kAudioLog = "data/Clone3D/audio.log";

constexpr int kAudioBlockFrames = 1024;
constexpr int kMaxVoices = 8;
constexpr int kAudioPriorityBoost = 0x10000080;
constexpr int kAudioPriorityDefault = 0x10000100;
constexpr int kAudioStackSize = 0x10000;

struct Voice {
    int slot = -1;
    const int16_t* pcm = nullptr;
    size_t sampleCount = 0;  // total int16 elements (frames * 2)
    size_t pos = 0;
    int loopsRemaining = 0;
    bool active = false;
};

std::string g_dataDir;
std::string g_saveDir = kSaveDir;

int g_audioPort = -1;
SDL_AudioDeviceID g_audioDevice;
std::atomic<bool> g_audioRunning{false};
std::atomic<int> g_audioVol{100};
Voice g_voices[kMaxVoices];
alignas(64) int16_t g_mixBuf[2][kAudioBlockFrames * 2];

bool fileExists(const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::fclose(f);
    return true;
}

void writeLogV(const char* path, const char* fmt, va_list ap) {
    FILE* f = std::fopen(path, "a");
    if (!f) return;
    std::vfprintf(f, fmt, ap);
    std::fputc('\n', f);
    std::fclose(f);
}

void audioThreadEntry(void *userdata, Uint8 *stream, int len) {
    static int bufIdx = 0;
    static int32_t accum[kAudioBlockFrames * 2];
    constexpr int kAudioBlockFrames2 = kAudioBlockFrames * 2;
    constexpr int kAudioBlockFrames4 = kAudioBlockFrames2 * 2;

    if (g_audioRunning.load()) {
        std::memset(accum, 0, sizeof(accum));
        const int vol = g_audioVol.load();

        for (int v = 0; v < kMaxVoices; ++v) {
            Voice& voice = g_voices[v];
            if (!voice.active || !voice.pcm || voice.sampleCount < 2) continue;

            for (int i = 0; i < kAudioBlockFrames2; i += 2) {
                if (voice.pos + 1 >= voice.sampleCount) {
                    if (voice.loopsRemaining > 1) {
                        --voice.loopsRemaining;
                        voice.pos = 0;
                    } else if (voice.loopsRemaining < 0) {
                        voice.pos = 0;
                    } else {
                        voice.active = false;
                        break;
                    }
                }
                accum[i + 0] += (static_cast<int32_t>(voice.pcm[voice.pos + 0]) * vol) / 100;
                accum[i + 1] += (static_cast<int32_t>(voice.pcm[voice.pos + 1]) * vol) / 100;
                voice.pos += 2;
            }
        }
        c3d::MidiSynth::instance().mixStereo48k(accum, kAudioBlockFrames, vol);

        int16_t* out = g_mixBuf[bufIdx];
        for (int i = 0; i < kAudioBlockFrames2; ++i) {
            out[i] = static_cast<int16_t>(std::clamp<int32_t>(accum[i], -32768, 32767));
        }

		if(len == kAudioBlockFrames4)
		{
			memcpy(stream, out, kAudioBlockFrames4);
		}
		else if(len > kAudioBlockFrames4)
		{
			memcpy(stream, out, kAudioBlockFrames4);
			memset(stream + kAudioBlockFrames4, 0, len - kAudioBlockFrames4);
		}
		else
		{
			assert(len == kAudioBlockFrames4);
			//TODO: cycle round
		}

        bufIdx ^= 1;
    }
}

}  // namespace

void log(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
#if REDIRECT_STDOUT || defined(_DIII4A)
    vprintf(fmt, ap);
    putchar('\n');
#endif
    writeLogV(kPortLog, fmt, ap);
    va_end(ap);
}

void audioLog(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    writeLogV(kAudioLog, fmt, ap);
    va_end(ap);
}

const std::string& dataDir() { return g_dataDir; }
const std::string& saveDir() { return g_saveDir; }
bool hasGameData() {
    return fileExists(g_dataDir + "/fnt.png") || fileExists(g_dataDir + "/lvl1.png");
}

bool init() {
    SDL_Init(SDL_INIT_AUDIO | SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_TIMER);

    std::filesystem::create_directories("data"/*, 0777*/);
    std::filesystem::create_directories(kBaseDir/*, 0777*/);
    std::filesystem::create_directories(kSaveDir/*, 0777*/);
    std::filesystem::create_directories("data/Clone3D/data"/*, 0777*/);

    // Auto-extract clone3d.jar (or *.jar) from data/Clone3D/ if data is not unpacked yet.
    if (!fileExists("data/Clone3D/data/fnt.png") && !fileExists("data/fnt.png")) {
        tryUnpackJarToData(kBaseDir, "data/Clone3D/data");
    }

    // Prefer extracted JAR data on memory card, fall back to bundled data.
    const char* candidates[] = {"data/Clone3D/data", "data/Clone3D", "data"};
    g_dataDir = "data";
    for (const char* dir : candidates) {
        if (fileExists(std::string(dir) + "/fnt.png") || fileExists(std::string(dir) + "/lvl1.png")) {
            g_dataDir = dir;
            break;
        }
    }

    c3d::AssetPaths::dataDir = g_dataDir;
    c3d::AssetPaths::saveDir = g_saveDir;
    c3d::MidiSynth::instance().init();

    log("platform: dataDir=%s saveDir=%s", g_dataDir.c_str(), g_saveDir.c_str());

    SDL_AudioSpec desired{};
    SDL_AudioSpec obtained{};

	desired.freq = 48000;
    desired.format = AUDIO_S16SYS;
	desired.samples = 1024;
	desired.channels = 2;
	desired.callback = audioThreadEntry;

    g_audioDevice = SDL_OpenAudioDevice(NULL, SDL_FALSE, &desired, &obtained, 0);
    if (g_audioDevice == 0)
    {
        audioLog("audio: init failed");
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return true;
    }
	if(desired.freq != obtained.freq || desired.format != obtained.format || desired.samples != obtained.samples || desired.channels != obtained.channels)
    {
        audioLog("SDL audio specific dismatch: acquire: freq=%d, format=%x, samples=%d, channels=%d, obtained: freq=%d, format=%x, samples=%d, channels=%d", 
				desired.freq, desired.format, desired.samples, desired.channels,
				obtained.freq, obtained.format, obtained.samples, obtained.channels
				);
		SDL_CloseAudioDevice(g_audioDevice);
		g_audioDevice = 0;
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return true;
    }

    SDL_PauseAudioDevice(g_audioDevice, 0);
    g_audioRunning.store(true);
    return true;
}

void audioPlay(int slot, const int16_t* pcm48kStereo, size_t sampleCount, int loopCount) {
    if (g_audioDevice == 0 || !g_audioRunning.load() || !pcm48kStereo || sampleCount < 2) return;
    int target = -1;
    for (int i = 0; i < kMaxVoices; ++i) {
        if (g_voices[i].active && g_voices[i].slot == slot) {
            target = i;
            break;
        }
        if (!g_voices[i].active && target < 0) {
            target = i;
        }
    }
    if (target < 0) target = 0;
    g_voices[target] = Voice{slot, pcm48kStereo, sampleCount, 0, loopCount, true};
}

void audioStop(int slot) {
    if (g_audioDevice == 0) return;
    for (int i = 0; i < kMaxVoices; ++i) {
        if (g_voices[i].slot == slot) g_voices[i].active = false;
    }
}

void audioStopAll() {
    if (g_audioDevice == 0) return;
    for (int i = 0; i < kMaxVoices; ++i) {
        g_voices[i].active = false;
    }
}

void audioSetVolume(int level0to100) {
    g_audioVol.store(std::clamp(level0to100, 0, 100));
}

void audioLock() {
    if (g_audioDevice != 0) {
	    SDL_LockAudioDevice(g_audioDevice);
    }
}

void audioUnlock() {
    if (g_audioDevice != 0) {
	    SDL_UnlockAudioDevice(g_audioDevice);
    }
}

void pumpAudio() {
    // Mixing runs asynchronously in audioThreadEntry.
}

void shutdown() {
    g_audioRunning.store(false);
    if (g_audioDevice != 0) {
		SDL_CloseAudioDevice(g_audioDevice);
		g_audioDevice = 0;
    }
    log("platform: shutdown");
    SDL_Quit();
}

}  // namespace platform
