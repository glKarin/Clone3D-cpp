// platform_sdl.cpp - PS Vita storage paths, logging, and native SceAudio 48kHz stereo mixer.
#include "platform_sdl.h"
#include "assets.h"
#include "jar_unpack.h"
#include "midi_synth.h"

#include <SDL.h>

#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>

#include "ch.h"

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
#if 0
SceUID g_audioSema = -1;
SceUID g_audioThread = -1;
#endif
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

int audioThreadEntry(int, void*) {
#if 0
    int bufIdx = 0;
    int32_t accum[kAudioBlockFrames * 2];

    while (g_audioRunning.load()) {
        std::memset(accum, 0, sizeof(accum));
        const int vol = g_audioVol.load();

        if (g_audioSema >= 0) {
            sceKernelWaitSema(g_audioSema, 1, nullptr);
            for (int v = 0; v < kMaxVoices; ++v) {
                Voice& voice = g_voices[v];
                if (!voice.active || !voice.pcm || voice.sampleCount < 2) continue;

                for (int i = 0; i < kAudioBlockFrames * 2; i += 2) {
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
            sceKernelSignalSema(g_audioSema, 1);
        }

        int16_t* out = g_mixBuf[bufIdx];
        for (int i = 0; i < kAudioBlockFrames * 2; ++i) {
            out[i] = static_cast<int16_t>(std::clamp<int32_t>(accum[i], -32768, 32767));
        }

        sceAudioOutOutput(g_audioPort, out);
        bufIdx ^= 1;
    }
#endif
    return 0;
}

}  // namespace

void log(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
#if REDIRECT_STDOUT
    vprintf(fmt, ap);
    printf("\n");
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
#if REDIRECT_STDOUT
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
#endif

    ch::Sys_cdApp();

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

#if 0
    g_audioSema = sceKernelCreateSema("c3d_audio_lock", 0, 1, 1, nullptr);
    g_audioPort = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, kAudioBlockFrames, 48000,
                                      SCE_AUDIO_OUT_MODE_STEREO);
    if (g_audioPort >= 0) {
        int vols[2] = {SCE_AUDIO_VOLUME_0DB, SCE_AUDIO_VOLUME_0DB};
        sceAudioOutSetVolume(g_audioPort,
                             static_cast<SceAudioOutChannelFlag>(SCE_AUDIO_VOLUME_FLAG_L_CH |
                                                                 SCE_AUDIO_VOLUME_FLAG_R_CH),
                             vols);
    }
    if (g_audioPort < 0 || g_audioSema < 0) {
        audioLog("audio: init failed port=0x%08X sema=0x%08X", g_audioPort, g_audioSema);
        return true;
    }

    g_audioRunning.store(true);
    g_audioThread = sceKernelCreateThread("c3d_audio", audioThreadEntry, kAudioPriorityBoost,
                                          kAudioStackSize, 0, 0, nullptr);
    if (g_audioThread < 0) {
        g_audioThread = sceKernelCreateThread("c3d_audio", audioThreadEntry, kAudioPriorityDefault,
                                              kAudioStackSize, 0, 0, nullptr);
    }
    if (g_audioThread >= 0) {
        int rc = sceKernelStartThread(g_audioThread, 0, nullptr);
        if (rc < 0) {
            audioLog("audio: sceKernelStartThread failed (0x%08X)", rc);
            g_audioRunning.store(false);
        } else {
            audioLog("audio: SceAudio mixer started (port=%d, 48000Hz stereo)", g_audioPort);
        }
    } else {
        audioLog("audio: sceKernelCreateThread failed (0x%08X)", g_audioThread);
        g_audioRunning.store(false);
    }
#endif
    return true;
}

void audioPlay(int slot, const int16_t* pcm48kStereo, size_t sampleCount, int loopCount) {
#if 0
    if (g_audioSema < 0 || !g_audioRunning.load() || !pcm48kStereo || sampleCount < 2) return;
    sceKernelWaitSema(g_audioSema, 1, nullptr);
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
    sceKernelSignalSema(g_audioSema, 1);
#endif
}

void audioStop(int slot) {
#if 0
    if (g_audioSema < 0) return;
    sceKernelWaitSema(g_audioSema, 1, nullptr);
    for (int i = 0; i < kMaxVoices; ++i) {
        if (g_voices[i].slot == slot) g_voices[i].active = false;
    }
    sceKernelSignalSema(g_audioSema, 1);
#endif
}

void audioStopAll() {
#if 0
    if (g_audioSema < 0) return;
    sceKernelWaitSema(g_audioSema, 1, nullptr);
    for (int i = 0; i < kMaxVoices; ++i) {
        g_voices[i].active = false;
    }
    sceKernelSignalSema(g_audioSema, 1);
#endif
}

void audioSetVolume(int level0to100) {
    g_audioVol.store(std::clamp(level0to100, 0, 100));
}

void audioLock() {
#if 0
    if (g_audioSema >= 0) {
        sceKernelWaitSema(g_audioSema, 1, nullptr);
    }
#endif
}

void audioUnlock() {
#if 0
    if (g_audioSema >= 0) {
        sceKernelSignalSema(g_audioSema, 1);
    }
#endif
}

void pumpAudio() {
    // Mixing runs asynchronously in audioThreadEntry.
}

void shutdown() {
    g_audioRunning.store(false);
#if 0
    if (g_audioThread >= 0) {
        sceKernelWaitThreadEnd(g_audioThread, nullptr, nullptr);
        sceKernelDeleteThread(g_audioThread);
        g_audioThread = -1;
    }
    if (g_audioPort >= 0) {
        sceAudioOutReleasePort(g_audioPort);
        g_audioPort = -1;
    }
    if (g_audioSema >= 0) {
        sceKernelDeleteSema(g_audioSema);
        g_audioSema = -1;
    }
#endif
    log("platform: shutdown");
    SDL_Quit();
}

}  // namespace platform
