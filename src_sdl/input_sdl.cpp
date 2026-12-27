// input_sdl.cpp - SceCtrl polling with analog twin-stick FPS layout and menu key-repeat.
#include "input.h"
#include "gfx.h"

#include <SDL.h>

#include <cstdlib>
#include <map>
#include <algorithm>

#include "engine.h"

extern c3d::Game* g_game;

extern void R_AppendDebugText(const char* text);

namespace input {
namespace {

constexpr int kUp = -1;
constexpr int kDown = -2;
constexpr int kLeft = -3;
constexpr int kRight = -4;
constexpr int kFire = -5;
constexpr int kSoftLeft = -6;
constexpr int kSoftRight = -7;
constexpr int kStar = 42;
constexpr int kKeyActionZero = 48;    // '0'
constexpr int kKeyStrafeLeft = 49;    // '1'
constexpr int kKeyStrafeRight = 51;   // '3'
constexpr int kKeyMenuPause = 35;     // '#'
constexpr int kKeyCycleWeapon = 119;  // 'w'

void (*g_down)(int) = nullptr;
void (*g_up)(int) = nullptr;
Context (*g_context)() = nullptr;

int8_t g_rStickX = 0;
int8_t g_rStickY = 0;
bool g_touchDown = false;
bool g_touchMoved = false;
int g_touchStartX = 0;
int g_touchStartY = 0;
int g_touchLastY = 0;
int g_touchSwipeDy = 0;
bool g_pendingTap = false;
int g_tapX = 0;
int g_tapY = 0;

struct Binding {
    unsigned source;
    Action action;
    //MenuAction menuAction;
};

// Right stick is handled purely as continuous analog head look (rightStickX / rightStickY).
const Binding kPad[] = {
    {SDLK_LEFT, Action::Left}, {SDLK_KP_4, Action::Left},
    {SDLK_RIGHT, Action::Right}, {SDLK_KP_6, Action::Right},
    {SDLK_w, Action::Up}, {SDLK_KP_8, Action::Up},
    {SDLK_s, Action::Down}, {SDLK_KP_2, Action::Down},
    {SDLK_a, Action::StrafeLeft}, {SDLK_KP_1, Action::StrafeLeft},
    {SDLK_d, Action::StrafeRight}, {SDLK_KP_3, Action::StrafeRight},
    {SDLK_UP, Action::Up},
    {SDLK_DOWN, Action::Down},
    {SDLK_RETURN, Action::Fire},
    {SDLK_KP_ENTER, Action::Fire},
    {SDLK_KP_5, Action::Fire},
    {SDLK_q, Action::CycleWeapon}, {SDLK_KP_0, Action::CycleWeapon},
    {SDLK_z, Action::AltLeft}, {SDLK_KP_7, Action::AltLeft},
    {SDLK_c, Action::AltRight}, {SDLK_KP_9, Action::AltRight},
    {SDLK_PAUSE, Action::Pause}, {SDLK_ESCAPE, Action::Pause},
    {SDLK_BACKSPACE, Action::Back},
};

const Binding mPad[] = {
    {SDL_BUTTON_LEFT, Action::Fire},
    {SDL_BUTTON_RIGHT, Action::Back},
    {SDL_BUTTON_MIDDLE, Action::Fire},
};

struct c3dKeyState_t {
    bool held;
    Uint64 nextRepeatAt;
};

bool isDirection(Action a) {
    return a == Action::Left || a == Action::Right ||
           a == Action::StrafeLeft || a == Action::StrafeRight ||
           a == Action::Up || a == Action::Down;
}

int translate(Action a, Context ctx) {
    if (ctx == Context::Gameplay) {
        switch (a) {
            case Action::Left: return kLeft;
            case Action::Right: return kRight;
            case Action::Up: return kUp;
            case Action::Down: return kDown;
            case Action::StrafeLeft: return kKeyStrafeLeft;
            case Action::StrafeRight: return kKeyStrafeRight;
            case Action::Fire: return kFire;
            case Action::CycleWeapon: return kKeyCycleWeapon;
            case Action::AltLeft: return kKeyActionZero;
            case Action::AltRight: return kStar;
            case Action::Pause: return kKeyMenuPause;
            case Action::Back: return kSoftRight;
            default: return 0;
        }
    }
    switch (a) {
        case Action::Left:
        case Action::StrafeLeft: return kLeft;
        case Action::Right:
        case Action::StrafeRight: return kRight;
        case Action::Up: return kUp;
        case Action::Down: return kDown;
        case Action::Fire: return kFire;
        case Action::Back:
        case Action::Pause:
        case Action::AltRight: return kSoftRight;
        default: return 0;
    }
}

std::map<unsigned, int> g_emitted;
int g_refs[512] = {};

int refIndex(int code) {
    int i = code + 16;
    return (i >= 0 && i < 512) ? i : 0;
}

void press(unsigned source, Action action, bool isRepeat) {
    Context ctx = g_context ? g_context() : Context::Menu;
    int code = translate(action, ctx);
    if (isRepeat) {
        auto it = g_emitted.find(source);
        if (it != g_emitted.end() && ctx == Context::Menu && isDirection(action) && g_down) {
            g_down(it->second);
        }
        return;
    }
    if (g_emitted.count(source) || code == 0) return;
    g_emitted[source] = code;
    if (++g_refs[refIndex(code)] == 1 && g_down) {
        g_down(code);
    }
}

void release(unsigned source) {
    auto it = g_emitted.find(source);
    if (it == g_emitted.end()) return;
    int code = it->second;
    g_emitted.erase(it);
    if (--g_refs[refIndex(code)] == 0 && g_up) {
        g_up(code);
    }
}

int8_t normalizeStick(unsigned char raw) {
    const int d = static_cast<int>(raw) - 128;
    constexpr int kDeadZone = 22;
    if (d > -kDeadZone && d < kDeadZone) return 0;
    const int sign = (d < 0) ? -1 : 1;
    int mag = (std::abs(d) - kDeadZone) * 100 / (127 - kDeadZone);
    if (mag > 100) mag = 100;
    return static_cast<int8_t>(sign * mag);
}

}  // namespace

void init(void (*keyDown)(int), void (*keyUp)(int), Context (*context)()) {
    g_down = keyDown;
    g_up = keyUp;
    g_context = context;
    g_rStickX = 0;
    g_rStickY = 0;
}

void releaseAll() {
    g_rStickX = 0;
    g_rStickY = 0;
    std::map<unsigned, int> held;
    held.swap(g_emitted);
    for (const auto& kv : held) {
        if (--g_refs[refIndex(kv.second)] == 0 && g_up) {
            g_up(kv.second);
        }
    }
}

//karin: Ctrl+Alt+Q
bool quitComboHeld() {
    auto mod = SDL_GetModState();
    return (mod & KMOD_CTRL) && (mod & KMOD_ALT) && (SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_Q]);
}

int8_t rightStickX() { return g_rStickX; }
int8_t rightStickY() { return g_rStickY; }

static void Event_HandleMouse(const SDL_Event *e) {
    if (e->button.button != SDL_BUTTON_LEFT)
        return;

    // Front touch strictly for menu navigation (ignored during gameplay).
    const Context ctx = g_context ? g_context() : Context::Menu;
    if (ctx == Context::Menu) {
        if (e->type == SDL_MOUSEBUTTONDOWN) {
            const int lx = (e->button.x * c3d::kScreenW) / 1920;
            const int ly = (e->button.y * c3d::kScreenH) / 1088;
            g_pendingTap = true;
            g_tapX = lx;
            g_tapY = ly;
        } else if (g_pendingTap) {
            g_pendingTap = false;
        }
    } else {
        g_pendingTap = false;
    }
}

void poll() {
    static c3dKeyState_t keyState[sizeof(kPad) / sizeof(kPad[0])] = {};
    R_AppendDebugText("ABCEF xyz\n123456");

    constexpr unsigned long long kFirstRepeatUs = 400000;
    constexpr unsigned long long kRepeatUs = 150000;
    const auto now = SDL_GetPerformanceCounter();

    // g_rStickX = normalizeStick(pad.rx);
    // g_rStickY = normalizeStick(pad.ry);

    bool mouseMoved = false;
    Sint32 x = 0;
    Sint32 y = 0;
    bool repeat;
    bool down;

    SDL_Event e;
    while (SDL_PollEvent(&e)) {

        switch (e.type) {
            case SDL_KEYDOWN:
            case SDL_KEYUP:
                for (size_t i = 0; i < sizeof(kPad) / sizeof(kPad[0]); ++i) {
                    unsigned src = kPad[i].source;
                    if (src == e.key.keysym.sym) {
                        down = e.key.type == SDL_KEYDOWN;

                        if (down) {
                            repeat = false;
                            if (keyState[i].nextRepeatAt == 0) {
                                keyState[i].nextRepeatAt = now + kFirstRepeatUs;
                            } else if (now >= keyState[i].nextRepeatAt) {
                                keyState[i].nextRepeatAt = now + kRepeatUs;
                                repeat = true;
                            }
                            press(src, kPad[i].action, repeat);
                        } else {
                            keyState[i].nextRepeatAt = 0;
                            release(src);
                        }
                        keyState[i].held = down;
                        break;
                    }
                }
                break;

            case SDL_MOUSEBUTTONDOWN:
            case SDL_MOUSEBUTTONUP:
                Event_HandleMouse(&e);
                break;

            case SDL_MOUSEMOTION:
                mouseMoved = true;
                x = e.motion.x;
                y = e.motion.y;
                break;

            case SDL_QUIT:
                g_game->quit = true;
                break;

            default:
                break;
        }
    }

    return;
    // Front touch strictly for menu navigation (ignored during gameplay).
    const Context ctx = g_context ? g_context() : Context::Menu;
    if (ctx == Context::Menu) {
        if (mouseMoved) {
            const int lx = (x * c3d::kScreenW) / 1920;
            const int ly = (y * c3d::kScreenH) / 1088;
            if (!g_touchDown) {
                g_touchDown = true;
                g_touchMoved = false;
                g_touchStartX = lx;
                g_touchStartY = ly;
                g_touchLastY = ly;
            } else {
                const int dy = ly - g_touchLastY;
                if (std::abs(dy) >= 18) {
                    g_touchSwipeDy += dy;
                    g_touchLastY = ly;
                    g_touchMoved = true;
                }
            }
        } else if (g_touchDown) {
            g_touchDown = false;
            if (!g_touchMoved) {
                g_pendingTap = true;
                g_tapX = g_touchStartX;
                g_tapY = g_touchStartY;
            }
        }
    } else {
        g_touchDown = false;
        g_pendingTap = false;
        g_touchSwipeDy = 0;
    }
}

bool consumeMenuTouch(int& outX, int& outY, int& outSwipeDy) {
    if (std::abs(g_touchSwipeDy) >= 18) {
        outX = g_touchStartX;
        outY = g_touchLastY;
        outSwipeDy = g_touchSwipeDy;
        g_touchSwipeDy = 0;
        return true;
    }
    if (g_pendingTap) {
        outX = g_tapX;
        outY = g_tapY;
        outSwipeDy = 0;
        g_pendingTap = false;
        return true;
    }
    return false;
}

}  // namespace input
