// display_sdl.cpp - Native SceDisplay double-buffered presentation for Clone 3D.
#include "display.h"
#include "platform_sdl.h"

#include <SDL.h>

#include <algorithm>
#include <assert.h>
#include <cstdio>
#include <cstring>
#include <vector>
#include <filesystem>
#include <iso646.h>

extern void Image_SavePNG(const char *path, const uint8_t *data, int width, int height);
extern void Image_SaveTGA(const char *path, const uint8_t *data, int width, int height);

SDL_Window *g_window = nullptr;
SDL_Renderer *g_renderer = nullptr;
SDL_Texture *g_texture = nullptr;

#include "simplex.h"

enum c3dDebugType {
    DT_TEXT = 1,
    DT_COLOR = 2,
};

struct c3dDebugText {
    int type;
    int x;
    int y;
    int align;
    char text[1024];
};
struct c3dDebugColor {
    int type;
    uint8_t r, g, b, a;
};
static_assert(std::is_pod<c3dDebugText>(), "");
static_assert(std::is_pod<c3dDebugColor>(), "");

static std::vector<uint8_t> g_debugData;
static SDL_Color g_debugColor;
static std::string g_debugText;

template<class T>
inline T * R_AllocDebugItem(c3dDebugType type) {
    auto offset = g_debugData.size();
    g_debugData.resize(offset + sizeof(T));
    auto ptr = (T *)(g_debugData.data() + offset);
    ptr->type = type;
    return ptr;
}

void R_AddDebugText(const char* text, int x, int y, int align) {
    if (!text || !text[0])
        return;
    auto ptr = R_AllocDebugItem<c3dDebugText>(DT_TEXT);
    ptr->x = x;
    ptr->y = y;
    ptr->align = align;
    strncpy(ptr->text, text, sizeof(ptr->text));
}

void R_SetDebugColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    auto ptr = R_AllocDebugItem<c3dDebugColor>(DT_COLOR);
    ptr->r = r;
    ptr->g = g;
    ptr->b = b;
    ptr->a = a;
}

void R_AppendDebugText(const char* text) {
    if (!text || !text[0])
        return;
    g_debugText.append(text);
}

template<class T>
inline const T * R_GetDebugItem(int &index) {
    if (index == g_debugData.size())
        return nullptr;
    auto ptr = (T *)(&g_debugData[index]);
    index += sizeof(T);
    return ptr;
}

inline int R_GetDebugType(int index) {
    if (index == g_debugData.size())
        return -1;
    auto ptr = (int *)(&g_debugData[index]);
    return *ptr;
}

void R_DrawDebugText(const c3dDebugText *text) {
    SDL_Point origin{text->x, text->y};
    RB_DrawText(text->text, &origin, 1.0f, &g_debugColor, text->align);
}

void R_DrawDebugColor(const c3dDebugColor *color) {
    g_debugColor.r = color->r;
    g_debugColor.g = color->g;
    g_debugColor.b = color->b;
    g_debugColor.a = color->a;
}

static void R_RenderDebug() {
    if (!g_debugData.empty()) {
        g_debugColor.r = g_debugColor.g = g_debugColor.b = g_debugColor.a = 255;

        int i = 0;
        int type;
        while ((type = R_GetDebugType(i)) != -1) {
            switch (type) {
                case c3dDebugType::DT_TEXT: {
                    auto text = R_GetDebugItem<c3dDebugText>(i);
                    R_DrawDebugText(text);
                }
                    break;
                case c3dDebugType::DT_COLOR: {
                    auto color = R_GetDebugItem<c3dDebugColor>(i);
                    R_DrawDebugColor(color);
                }
                    break;
                default:
                    assert(0);
                    break;
            }
        }
        g_debugData.clear();
    }

    if (g_debugText.length() > 0) {
        SDL_Point origin{0, 0};
        SDL_Color color{255, 255, 255, 255};
        RB_DrawText(g_debugText.c_str(), &origin, 1.0f, &color, ALIGN_LEFT);
        g_debugText.clear();
    }
}

namespace display {
namespace {

constexpr int kVitaW = 960;
constexpr int kVitaH = 544;
constexpr const char* kConfigPath = "data/Clone3D/display.cfg";

const int kFpsChoices[] = {0, 30, 60, -1};
constexpr int kFpsCount = static_cast<int>(sizeof(kFpsChoices) / sizeof(kFpsChoices[0]));
int g_fpsIdx = 0;
Settings g_settings;

uint32_t* g_fbPtr[2] = {nullptr, nullptr};
int g_backIdx = 0;
std::vector<int> g_srcXMap;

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

bool init() {
    g_window = SDL_CreateWindow("Clone3D", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, kVitaW, kVitaH, SDL_WINDOW_SHOWN);
    g_renderer = SDL_CreateRenderer(g_window, -1, 0);
    g_texture = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, kVitaW, kVitaH);

    // CDRAM allocations must be aligned to 256 KB (0x40000).
    constexpr int rawBytes = static_cast<int>(kVitaW) * static_cast<int>(kVitaH) * 4u;
    constexpr int alignedBytes = (rawBytes + 0x3FFFFu) & ~0x3FFFFu;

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
    SDL_DestroyWindow(g_window);
    g_window = nullptr;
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

    assert(texPitch == kVitaW * 4); // using memcpy
    SDL_memcpy(pixels, dstFb, kVitaH * texPitch);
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

}  // namespace display
