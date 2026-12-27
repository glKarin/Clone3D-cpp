// main.cpp - PS Vita entry point for Clone 3D port.
#include "display.h"
#include "engine.h"
#include "input.h"
#include "net_sdl.h"
#include "platform_sdl.h"

#include <SDL.h>

#include <cstdint>

c3d::Game* g_game = nullptr;

namespace {

void onKeyDown(int code) {
    if (g_game) g_game->platformKey(code, true);
}

void onKeyUp(int code) {
    if (g_game) g_game->platformKey(code, false);
}

input::Context currentContext() {
    if (g_game && g_game->isGameplay()) return input::Context::Gameplay;
    return input::Context::Menu;
}

}  // namespace

constexpr int TARGET_FPS = 16; // 16FPS
constexpr double FRAME_DELAY_SECOND = 1.0 / (double)TARGET_FPS;

int SDL_main(int argc, char *argv[]) {

    platform::init();
    platform::log("Clone 3D PS Vita port starting");

    display::load();
    if (!display::init()) {
        platform::log("display::init failed");
        platform::shutdown();
        return 1;
    }

    c3d::Game game;
    g_game = &game;
    if (!platform::hasGameData() || !game.init()) {
        platform::log("game data missing or game.init failed (dataDir=%s)", platform::dataDir().c_str());
        c3d::Surface errScreen(c3d::kScreenW, c3d::kScreenH);
        errScreen.clear(0xFF0A100Au);
        errScreen.setColor(0x00BE3A);
        errScreen.drawRect(24, 24, c3d::kScreenW - 48, c3d::kScreenH - 48);
        errScreen.fillRect(40, 90, c3d::kScreenW - 80, 2);
        errScreen.setColor(0xFF4040);
        errScreen.fillRect((c3d::kScreenW - 120) / 2, 54, 120, 18);
        errScreen.setColor(0x00FF00);
        errScreen.fillRect(60, 130, c3d::kScreenW - 120, 10);
        errScreen.fillRect(60, 160, c3d::kScreenW - 180, 10);
        errScreen.fillRect(60, 190, c3d::kScreenW - 140, 10);
        for (int f = 0; f < 300; ++f) {
            display::present(errScreen);
            auto mod = SDL_GetModState();
            if (f > 20 && (mod & KMOD_CTRL) && (mod & KMOD_ALT) && (SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_P])) break;
        }
        display::shutdown();
        platform::shutdown();
        return 1;
    }

    input::init(onKeyDown, onKeyUp, currentContext);

    c3d::Surface screen(c3d::kScreenW, c3d::kScreenH);
    uint64_t prevUs = SDL_GetPerformanceCounter();
    int quitFrames = 0;
    Uint64 frameStart;
    double frameTime;
    double freq = (double)SDL_GetPerformanceFrequency();

    while (!game.quit) {
        frameStart = SDL_GetPerformanceCounter();

        if (input::quitComboHeld()) {
            if (++quitFrames >= 20) break;
        } else {
            quitFrames = 0;
        }

        input::poll();
        int touchX = 0, touchY = 0, touchDy = 0;
        if (input::consumeMenuTouch(touchX, touchY, touchDy)) {
            game.platformTouch(touchX, touchY, touchDy);
        }
        game.setLookAxes(input::rightStickX(), input::rightStickY());

        const uint64_t nowUs = SDL_GetPerformanceCounter();
        int64_t dtUs = static_cast<int64_t>(nowUs - prevUs);
        prevUs = nowUs;
        if (dtUs < 0) dtUs = 0;
        if (dtUs > 100000) dtUs = 100000;

        game.tick(dtUs);
        game.render(screen);
        display::present(screen);
        platform::pumpAudio();

        frameTime = (SDL_GetPerformanceCounter() - frameStart) / freq;

        if (frameTime < FRAME_DELAY_SECOND) {
            Uint32 delay = (Uint32)((FRAME_DELAY_SECOND - frameTime) * 1000.0);
            SDL_Delay(delay);
        }
    }

    input::releaseAll();
    net::shutdown();
    game.shutdown();
    g_game = nullptr;
    display::shutdown();
    platform::shutdown();
    return 0;
}
