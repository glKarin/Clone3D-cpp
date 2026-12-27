// ch.h - Compatibility alias to c3d::gfx and platform logging for Clone 3D PS Vita port.
#pragma once

#include "gfx.h"
#include "platform_sdl.h"

#include <SDL.h>

#if defined(WIN32) || defined(_WIN32)
#include <windows.h>
#else
#include <unistd.h>
#endif

#ifdef _DEBUG
#define REDIRECT_STDOUT 1
#endif

namespace ch {
using c3d::kScreenW;
using c3d::kScreenH;
using c3d::Surface;
using c3d::Image;
using c3d::Font;

inline void audioLog(const char* fmt, ...) {
    (void)fmt;
}

inline void Sys_cd(const char *path) {
#if defined(WIN32) || defined(_WIN32)
    SetCurrentDirectory(path);
#else
    chdir(path);
#endif
}

inline void Sys_cdApp() {
    char *base = SDL_GetBasePath();
    Sys_cd(base);
    SDL_free(base);
}
}  // namespace ch
