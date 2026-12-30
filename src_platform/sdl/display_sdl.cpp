// display_sdl.cpp - Native SceDisplay double-buffered presentation for Clone 3D.
#include "display.h"
#include "platform_sys.h"

#include <SDL.h>

#include <algorithm>
#include <assert.h>
#include <cstdio>
#include <cstring>
#include <vector>
#include <filesystem>

#include "debugtools.h"
#include "settings.h"

extern void Image_SavePNG(const char *path, const uint8_t *data, int width, int height);
extern void Image_SaveTGA(const char *path, const uint8_t *data, int width, int height);

#ifdef _DIII4A
extern int screen_width;
extern int screen_height;
#endif

namespace display {
namespace {

int kVitaW = 960;
int kVitaH = 544;
int kVitaWx4 = kVitaW * 4;
constexpr const char* kConfigPath = "data/Clone3D/display.cfg";

const int kFpsChoices[] = {0, 30, 60, -1};
constexpr int kFpsCount = static_cast<int>(sizeof(kFpsChoices) / sizeof(kFpsChoices[0]));
int g_fpsIdx = 0;
Settings g_settings;

uint32_t* g_fbPtr[2] = {nullptr, nullptr};
int g_backIdx = 0;
std::vector<int> g_srcXMap;

SDL_Window *g_window = nullptr;
SDL_Renderer *g_renderer = nullptr;
SDL_Texture *g_texture = nullptr;

void R_DebugSetColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    SDL_SetRenderDrawColor(g_renderer, r, g, b, a);
}

void R_DebugDrawLine(int32_t x1, int32_t y1, int32_t x2, int32_t y2) {
    SDL_RenderDrawLine(g_renderer, x1, y1, x2, y2);
}

int widthFor(Aspect m) {
    auto ratio = [](int num, int den) { return (c3d::kScreenH * num + den / 2) / den; };
    switch (m) {
        case Aspect::R4_3: return ratio(4, 3);
        case Aspect::R16_10: return ratio(16, 10);
        case Aspect::R16_9: return ratio(16, 9);
        case Aspect::R21_9: return ratio(21, 9);
        case Aspect::Auto:
            return std::clamp(static_cast<int>(static_cast<long long>(c3d::kScreenH) * kVitaW / kVitaH),
                              c3d::kScreenW, ratio(24, 9));
        default: return c3d::kScreenW;
    }
}

void releaseFramebuffers() {
    for (int i = 0; i < 2; ++i) {
        if (g_fbPtr[i]) {
            SDL_free(g_fbPtr[i]);
            g_fbPtr[i] = nullptr;
        }
    }
}

}  // namespace

Settings& settings() { return g_settings; }

void load() {
    FILE* f = std::fopen(kConfigPath, "r");
    if (!f) return;
    int a = -1, hz = -1, fps = -1;
    if (std::fscanf(f, "%d %d %d", &a, &hz, &fps) >= 2) {
        if (a >= 0 && a < static_cast<int>(Aspect::Count)) g_settings.aspect = static_cast<Aspect>(a);
        if (hz >= 10 && hz <= 60) g_settings.hz = hz;
    }
    if (fps >= 0 && fps < kFpsCount) g_fpsIdx = fps;
    g_settings.fps = kFpsChoices[g_fpsIdx];
    std::fclose(f);
}

void save() {
    std::filesystem::create_directories("data/Clone3D"/*, 0777*/);
    FILE* f = std::fopen(kConfigPath, "w");
    if (!f) return;
    std::fprintf(f, "%d %d %d\n", static_cast<int>(g_settings.aspect), g_settings.hz, g_fpsIdx);
    std::fclose(f);
}

void cycleAspect(int dir) {
    int n = static_cast<int>(Aspect::Count);
    g_settings.aspect = static_cast<Aspect>((static_cast<int>(g_settings.aspect) + dir + n) % n);
    save();
}

const char* aspectName() {
    switch (g_settings.aspect) {
        case Aspect::Auto: return "Auto";
        case Aspect::R4_3: return "4:3";
        case Aspect::R16_10: return "16:10";
        case Aspect::R16_9: return "16:9";
        case Aspect::R21_9: return "21:9";
        default: return "Original";
    }
}

void cycleFps(int dir) {
    g_fpsIdx = (g_fpsIdx + dir + kFpsCount) % kFpsCount;
    g_settings.fps = kFpsChoices[g_fpsIdx];
    save();
}

int logicalWidth() { return widthFor(g_settings.aspect); }


void R_GetWindowSize(int *w, int *h)
{
    SDL_GetWindowSize(g_window, w, h);
}

bool init() {
#ifdef _DIII4A
	kVitaW = screen_width;
	kVitaH = screen_height;
#else
    kVitaW = c3d::g_windowWidth.GetInteger();
    kVitaH = c3d::g_windowHeight.GetInteger();
#endif
	kVitaWx4 = kVitaW * 4;
    int x = c3d::g_windowPosX.GetInteger() < 0 ? SDL_WINDOWPOS_UNDEFINED : c3d::g_windowPosX.GetInteger();
    int y = c3d::g_windowPosY.GetInteger() < 0 ? SDL_WINDOWPOS_UNDEFINED : c3d::g_windowPosY.GetInteger();
    g_window = SDL_CreateWindow("Clone3D", x, y, kVitaW, kVitaH, SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    g_renderer = SDL_CreateRenderer(g_window, -1, 0);
    g_texture = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, kVitaW, kVitaH);

    c3dDebugDrawFunc_t debugDrawFunc{&R_DebugSetColor, &R_DebugDrawLine};
    R_SetDebugDrawFunc(&debugDrawFunc);

    // CDRAM allocations must be aligned to 256 KB (0x40000).
    int rawBytes = static_cast<int>(kVitaW) * static_cast<int>(kVitaH) * 4u;
    int alignedBytes = (rawBytes + 0x3FFFFu) & ~0x3FFFFu;

    for (int i = 0; i < 2; ++i) {
        void* base = SDL_malloc(kVitaW * kVitaH * 4);
        if (!base) {
            platform::log("display: SDL_malloc(%d) failed", i);
            releaseFramebuffers();
            return false;
        }
        g_fbPtr[i] = static_cast<uint32_t*>(base);
        std::fill_n(g_fbPtr[i], static_cast<size_t>(kVitaW) * static_cast<size_t>(kVitaH), 0xFF000000u);
    }

    g_settings.fps = kFpsChoices[g_fpsIdx];
    g_backIdx = 0;

    return true;
}

void shutdown() {
    if (g_texture)
    {
        SDL_DestroyTexture(g_texture);
        g_texture = nullptr;
    }
    if (g_renderer)
    {
        SDL_DestroyRenderer(g_renderer);
        g_renderer = nullptr;
    }
    if (g_window)
    {
        SDL_DestroyWindow(g_window);
        g_window = nullptr;
    }
    releaseFramebuffers();
}

void present(const c3d::Surface& s) {
    uint32_t* dstFb = g_fbPtr[g_backIdx];
    if (!dstFb || s.w <= 0 || s.h <= 0 || s.px.empty()) return;

    const float scale = std::min(static_cast<float>(kVitaW) / static_cast<float>(s.w),
                                 static_cast<float>(kVitaH) / static_cast<float>(s.h));
    int dw = std::clamp(static_cast<int>(s.w * scale + 0.5f), 1, kVitaW);
    int dh = std::clamp(static_cast<int>(s.h * scale + 0.5f), 1, kVitaH);
    if (g_settings.aspect == Aspect::Auto && std::abs(kVitaW - dw) <= 2 && std::abs(kVitaH - dh) <= 2) {
        dw = kVitaW;
        dh = kVitaH;
    }
    const int ox = (kVitaW - dw) / 2;
    const int oy = (kVitaH - dh) / 2;

    if (static_cast<int>(g_srcXMap.size()) != dw) {
        g_srcXMap.resize(static_cast<size_t>(dw));
    }
    for (int x = 0; x < dw; ++x) {
        g_srcXMap[static_cast<size_t>(x)] = (x * s.w) / dw;
    }

    // Clear top/bottom letterbox rows if any.
    for (int y = 0; y < oy; ++y) {
        std::fill_n(dstFb + static_cast<size_t>(y) * kVitaW, kVitaW, 0xFF000000u);
    }
    for (int y = oy + dh; y < kVitaH; ++y) {
        std::fill_n(dstFb + static_cast<size_t>(y) * kVitaW, kVitaW, 0xFF000000u);
    }

    for (int y = 0; y < dh; ++y) {
        const int sy = (y * s.h) / dh;
        const uint32_t* srcRow = s.px.data() + static_cast<size_t>(sy) * static_cast<size_t>(s.w);
        uint32_t* dstRow = dstFb + static_cast<size_t>(oy + y) * kVitaW;

        if (ox > 0) std::fill_n(dstRow, ox, 0xFF000000u);
        uint32_t* out = dstRow + ox;
        for (int x = 0; x < dw; ++x) {
            uint32_t c = srcRow[g_srcXMap[static_cast<size_t>(x)]];
            // 0xAARRGGBB -> 0xAABBGGRR (SCE_DISPLAY_PIXELFORMAT_A8B8G8R8)
            out[x] = 0xFF000000u | ((c >> 16) & 0xFFu) | (c & 0x0000FF00u) | ((c & 0xFFu) << 16);
        }
        if (ox + dw < kVitaW) {
            std::fill_n(dstRow + ox + dw, kVitaW - (ox + dw), 0xFF000000u);
        }
    }


    //SDL_SetRenderDrawColor(g_renderer, 255, 0, 0, 255);
    //SDL_RenderClear(g_renderer);

    void *pixels;
    int texPitch;
    if (SDL_LockTexture(g_texture, NULL, &pixels, &texPitch) != 0) {
        platform::log("SDL_LockTexture failed");
        assert(0);
        return;
    }

    if(texPitch == kVitaWx4) // using memcpy directly
        SDL_memcpy(pixels, dstFb, kVitaH * texPitch);
    else // copy per line
    {
        for (int y = 0; y < kVitaH; ++y)
        {
            SDL_memcpy(((char *)pixels) + y * texPitch, ((char *)dstFb) + y * kVitaWx4, kVitaWx4);
        }
    }
    SDL_UnlockTexture(g_texture);

#if 0
    static int iii;
    static char buf[1024];
    std::string filename("test/");
    filename.append(itoa(iii++, buf, 10));
    filename.append(".tga");
    Image_SaveTGA(filename.c_str(), (unsigned char *)dstFb, kVitaW, kVitaH);
#endif

    SDL_RenderCopy(g_renderer, g_texture, NULL, NULL);

    R_RenderDebug();

    SDL_RenderPresent(g_renderer);

    g_backIdx ^= 1;
}

void R_Resize(int newWidth, int newHeight) {
    if (kVitaW == newWidth && kVitaH == newHeight)
        return;
    if (newWidth == 0 || newHeight == 0)
        return;

    int newWidthx4 = newWidth * 4;

    uint32_t* fbPtr[2] = {};

    // CDRAM allocations must be aligned to 256 KB (0x40000).
    int rawBytes = static_cast<int>(newWidth) * static_cast<int>(newHeight) * 4u;
    int alignedBytes = (rawBytes + 0x3FFFFu) & ~0x3FFFFu;

    bool ok = true;
    for (int i = 0; i < 2; ++i) {
        void* base = SDL_malloc(newWidth * newHeight * 4);
        if (!base) {
            platform::log("display: SDL_malloc(%d) failed", i);
            ok = false;
            break;
        }
        fbPtr[i] = static_cast<uint32_t*>(base);
        std::fill_n(fbPtr[i], static_cast<size_t>(newWidth) * static_cast<size_t>(newHeight), 0xFF000000u);
    }

    if (!ok)
    {
        for (int i = 0; i < 2; ++i) {
            if (fbPtr[i]) {
                SDL_free(fbPtr[i]);
            }
        }
        return;
    }

    // release old buffer memory
    for (int i = 0; i < 2; ++i) {
        if (g_fbPtr[i]) {
            SDL_free(g_fbPtr[i]);
            g_fbPtr[i] = fbPtr[i];
        }
    }

    kVitaW = newWidth;
    kVitaH = newHeight;
    kVitaWx4 = newWidthx4;

    // release old texture
    SDL_DestroyTexture(g_texture);
    g_texture = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, kVitaW, kVitaH);

    platform::log("Render texture resize to %dx%d", kVitaW, kVitaH);
}

}  // namespace display
