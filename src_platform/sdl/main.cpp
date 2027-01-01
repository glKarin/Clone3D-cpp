// main.cpp - entry point for Clone 3D SDL port.
#include "display.h"
#include "engine.h"
#include "input.h"
#include "net_sys.h"
#include "platform_sys.h"
#include "common.h"
#include "ch.h"

#include <SDL.h>

#include <cstdint>

c3d::Game* g_game = nullptr;
uint64_t g_game_frame = 0;

namespace {

void onKeyDown(int code) {
    if (g_game) g_game->platformKey(code, true);
}

void onKeyUp(int code) {
    if (g_game) g_game->platformKey(code, false);
}

input::Context currentContext() {
    if (g_game) {
		if(g_game->isGameplay()) {
			return input::Context::Gameplay;
		}
		else if(g_game->isMiniGameplay()) {
			return input::Context::MiniGameplay;
		}
	}
    return input::Context::Menu;
}

}  // namespace

#ifdef _DIII4A
#include "../diii4a/sys_android.cpp"
#endif

constexpr int TARGET_FPS = 13; // FPS, 77ms tick
constexpr double FRAME_DELAY_SECOND = 1.0 / (double)TARGET_FPS;

class c3dFixedTick
{
public:
	void Begin() {
		frameStart = SDL_GetPerformanceCounter();
	}

	void End() {
		frameTime = (double)(SDL_GetPerformanceCounter() - frameStart) / freq;

		if (frameTime < FRAME_DELAY_SECOND) {
			auto delay = (Uint32)((FRAME_DELAY_SECOND - frameTime) * 1000.0);
			SDL_Delay(delay);
		}
	}
	static void InitFrequency() {
		freq = (double)SDL_GetPerformanceFrequency();
	}

private:
    Uint64 frameStart = 0;
    double frameTime = 0.0;
    static double freq;
};
double c3dFixedTick::freq = 1000000.0;

class c3dFixedTickGuard
{
public:
	c3dFixedTickGuard() {
		tick.Begin();
	}
	~c3dFixedTickGuard() {
		tick.End();
	}

private:
	c3dFixedTick tick;
};

int SDL_main(int argc, char *argv[]) {
#if REDIRECT_STDOUT || defined(_DIII4A)
#ifdef _DIII4A
	if(redirect_output_to_file)
	{
#endif
	setvbuf(stdout, NULL, _IONBF, 0);
	setvbuf(stderr, NULL, _IONBF, 0);
#ifdef _DIII4A
	}
#endif
#endif

	ch::Sys_cdApp();

	c3d::Com_Init(argc, argv);
    platform::init();
    platform::log("Clone 3D SDL port starting");

	c3dFixedTick::InitFrequency();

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
        	c3dFixedTickGuard tickGuard{};
            display::present(errScreen);
            auto mod = SDL_GetModState();
            if (f > 20 && (mod & KMOD_CTRL) && (mod & KMOD_ALT) && (SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_Q])) break;
        }
        display::shutdown();
        platform::shutdown();
        return 1;
    }

    input::init(onKeyDown, onKeyUp, currentContext);

    c3d::Surface screen(c3d::kScreenW, c3d::kScreenH);
    uint64_t prevUs = SDL_GetPerformanceCounter();
    int quitFrames = 0;
	c3dFixedTick fixedTick{};
#ifdef _DIII4A
	q3e_initialized = true;
#endif

    while (!game.quit) {
#ifdef _DIII4A
		GLimp_CheckGLInitialized();
#endif
		fixedTick.Begin();

        if (input::quitComboHeld()) {
            if (++quitFrames >= 20) break;
        } else {
            quitFrames = 0;
        }

    	g_game_frame++;
#ifdef _DIII4A
		Android_PollInput();
#endif
        input::poll();
        int touchX = 0, touchY = 0, touchDy = 0;
        if (input::consumeMenuTouch(touchX, touchY, touchDy)) {
            game.platformTouch(touchX, touchY, touchDy);
        }
    	if (input::consumeMenuClick(touchX, touchY)) {
    		game.platformClick(touchX, touchY);
    	}
        game.setLookAxes(input::rightStickX(), input::rightStickY());
#ifdef _DIII4A
		Sys_Analog();
#endif

        const uint64_t nowUs = SDL_GetPerformanceCounter();
        int64_t dtUs = static_cast<int64_t>(nowUs - prevUs);
        prevUs = nowUs;
        if (dtUs < 0) dtUs = 0;
        if (dtUs > 100000) dtUs = 100000;

        game.tick(dtUs);
#ifdef _DIII4A
		Sys_SyncState();
#endif
        game.render(screen);
        game.RenderDebugText(screen);
        display::present(screen);
        platform::pumpAudio();

		fixedTick.End();
#ifdef _DIII4A
		if(!Q3E_IsRunning())
			game.quit = true;
#endif
    }

#ifdef _DIII4A
	q3e_initialized = false;
#endif
    input::releaseAll();
    net::shutdown();
    game.shutdown();
    g_game = nullptr;
    display::shutdown();
    platform::shutdown();
	c3d::Com_Shutdown();
    return 0;
}
