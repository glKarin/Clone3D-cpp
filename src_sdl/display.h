// display.h - Native SceDisplay presentation and display settings for PS Vita (960x544).
#pragma once

#include <string>

#include "gfx.h"

namespace display {

enum class Aspect { Original, Auto, R4_3, R16_10, R16_9, R21_9, Count };

struct Settings {
    Aspect aspect = Aspect::Auto;
    int hz = 30;
    int fps = 0;  // 0 = vsync/logic rate
};

Settings& settings();

void load();  // data/Clone3D/display.cfg
void save();

void cycleAspect(int dir);
const char* aspectName();
void cycleFps(int dir);
int logicalWidth();

bool init();
void shutdown();
void present(const c3d::Surface& s);

}  // namespace display

enum c3dDebugTextAlign {
    ALIGN_LEFT = 0,
    ALIGN_CENTER = 1,
    ALIGN_RIGHT = 2,
};
void R_AddDebugText(const char* text, int x, int y, int align);
void R_SetDebugColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a);
void R_AppendDebugText(const char* text);