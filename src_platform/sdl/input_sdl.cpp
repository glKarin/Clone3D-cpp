// input_sdl.cpp - SceCtrl polling with analog twin-stick FPS layout and menu key-repeat.
#include "input.h"
#include "gfx.h"

#include <SDL.h>

#include <cstdlib>
#include <map>
#include <algorithm>

#include "engine.h"
#include "display.h"
#include "platform_sys.h"
#include "common.h"

#include "constants.h"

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
constexpr int kKeyNum0 = 48;    // '0'
constexpr int kKeyNum1 = 49;    // '1'
constexpr int kKeyNum2 = 50;   // '2'
constexpr int kKeyNum3 = 51;   // '3'
constexpr int kKeyNum4 = 52;   // '4'
constexpr int kKeyNum5 = 53;   // '5'
constexpr int kKeyNum6 = 54;   // '6'
constexpr int kKeyNum7 = 55;   // '7'
constexpr int kKeyNum8 = 56;   // '8'
constexpr int kKeyNum9 = 57;   // '9'
constexpr int kStar = 42; // '*'
constexpr int kPound = 35;     // '#'

constexpr int kKeyForward = kKeyNum2;
constexpr int kKeyBackward = kKeyNum8;
constexpr int kKeyTurnLeft = kKeyNum4;
constexpr int kKeyTurnRight = kKeyNum6;
constexpr int kKeyTurnFire = kKeyNum5;
constexpr int kKeyLookUp = kKeyNum7;
constexpr int kKeyLookDown = kKeyNum9;
constexpr int kKeyStrafeLeft = kKeyNum1;
constexpr int kKeyStrafeRight = kKeyNum3;
constexpr int kKeyActionCommand = kStar;
constexpr int kKeyCycleWeapon = kKeyNum0;
constexpr int kKeyMenuPause = kPound;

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
bool g_grabMouse = false;

std::string g_inputDebugText;

#define COUNT_OF(x) (sizeof(x) / sizeof(x[0]))

struct Binding {
    unsigned source;
    Action action;
    Action menuAction;
};

// Right stick is handled purely as continuous analog head look (rightStickX / rightStickY).
const Binding kPad[] = {
    {SDLK_LEFT, Action::Left, Action::M_Left}, {SDLK_KP_4, Action::Left, Action::M_Num4},
    {SDLK_RIGHT, Action::Right, Action::M_Right}, {SDLK_KP_6, Action::Right, Action::M_Num6},
    {SDLK_w, Action::Up, Action::M_Up}, {SDLK_KP_8, Action::Up, Action::M_Num8},
    {SDLK_s, Action::Down, Action::M_Down}, {SDLK_KP_2, Action::Down, Action::M_Num2},
    {SDLK_a, Action::StrafeLeft, Action::M_Left}, {SDLK_KP_1, Action::StrafeLeft, Action::Count},
    {SDLK_d, Action::StrafeRight, Action::M_Right}, {SDLK_KP_3, Action::StrafeRight, Action::Count},
    {SDLK_UP, Action::Up, Action::M_Up},
    {SDLK_DOWN, Action::Down, Action::M_Down},
    {SDLK_RETURN, Action::Fire, Action::M_Ok},
    {SDLK_KP_ENTER, Action::Fire, Action::M_LeftSoft},
    {SDLK_KP_5, Action::Fire, Action::M_Num5},
    {SDLK_TAB, Action::CycleWeapon, Action::M_Num0}, {SDLK_KP_0, Action::CycleWeapon, Action::M_Num0},
    {SDLK_z, Action::AltLeft, Action::M_Num4},
    {SDLK_c, Action::AltRight, Action::M_Num6},
    {SDLK_q, Action::LookDown, Action::M_Num7}, {SDLK_KP_7, Action::LookDown, Action::M_Num7},
    {SDLK_e, Action::LookUp, Action::M_Num9}, {SDLK_KP_9, Action::LookUp, Action::M_Num9},
    {SDLK_BACKQUOTE, Action::Command, Action::M_Star}, {SDLK_KP_MULTIPLY, Action::Command, Action::M_Star},
    {SDLK_PAUSE, Action::Pause, Action::M_Pound}, {SDLK_ESCAPE, Action::Pause, Action::M_RightSoft},
    {SDLK_BACKSPACE, Action::Back, Action::M_Pound},

    {SDLK_LEFTBRACKET, Action::PrevWeapon, Action::Count},
    {SDLK_RIGHTBRACKET, Action::NextWeapon, Action::Count},
    {SDLK_1, Action::Weapon1, Action::Count},
    {SDLK_2, Action::Weapon2, Action::Count},
    {SDLK_3, Action::Weapon3, Action::Count},
    {SDLK_4, Action::Weapon4, Action::Count},
    {SDLK_r, Action::WeaponReload, Action::Count},
    {SDLK_5, Action::Command1, Action::Count},
    {SDLK_6, Action::Command2, Action::Count},
    {SDLK_7, Action::Command3, Action::Count},
};
constexpr int KPadSize = int(sizeof(kPad) / sizeof(kPad[0]));

const Binding mPad[] = {
    {SDL_BUTTON_LEFT, Action::Fire, Action::M_Ok},
    {SDL_BUTTON_RIGHT, Action::Command, Action::M_RightSoft},
    {SDL_BUTTON_MIDDLE, Action::CycleWeapon, Action::Count},
};
constexpr int MPadSize = int(COUNT_OF(mPad));

struct c3dKeyState_t {
    bool held;
    Uint64 nextRepeatAt;
};

bool isDirection(Action a) {
    return a == Action::Left || a == Action::Right ||
           a == Action::StrafeLeft || a == Action::StrafeRight ||
           a == Action::Up || a == Action::Down
           || a == Action::LookUp || a == Action::LookDown
    ;
}

int translate(Action a, Context ctx) {
    if (ctx == Context::Gameplay) {
        switch (a) {
            case Action::Left: case Action::AltLeft: return kLeft;
            case Action::Right: case Action::AltRight: return kRight;
            case Action::Up: return kUp;
            case Action::Down: return kDown;
            case Action::StrafeLeft: return kKeyStrafeLeft;
            case Action::StrafeRight: return kKeyStrafeRight;
            case Action::LookUp: return kKeyLookUp;
            case Action::LookDown: return kKeyLookDown;
            case Action::Fire: return kFire;
            case Action::CycleWeapon: return kKeyCycleWeapon;
            case Action::Command: return kKeyActionCommand;
            case Action::Pause: return kKeyMenuPause;
            case Action::Back: return kSoftRight;

            case Action::PrevWeapon: return C3D_CHAR_KEYCODE([);
            case Action::Weapon1: return C3D_CHAR_KEYCODE(!);
            case Action::Weapon2: return C3D_CHAR_KEYCODE(@);
            case Action::Weapon3: return C3D_CHAR_KEYCODE(%);
            case Action::Weapon4: return C3D_CHAR_KEYCODE($);
            case Action::WeaponReload: return C3D_CHAR_KEYCODE(r);
            case Action::Command1: return C3D_CHAR_KEYCODE(^);
            case Action::Command2: return C3D_CHAR_KEYCODE(&);
            case Action::Command3: return C3D_CHAR_KEYCODE2('(');
            default: return 0;
        }
    }
	else if (ctx == Context::MiniGameplay) {
        switch (a) {
			case Action::Left: case Action::AltLeft: case Action::StrafeLeft: return kLeft;
			case Action::Right: case Action::AltRight: case Action::StrafeRight: return kRight;
            case Action::Up: return kUp;
            case Action::Down: return kDown;
            case Action::Fire: return kFire;
            case Action::Pause: return kKeyMenuPause;
            case Action::Back: return kSoftRight;
            default: return 0;
        }
    }
    switch (a) {
        case Action::M_Left: return kLeft;
        case Action::M_Right: return kRight;
        case Action::M_Up: return kUp;
        case Action::M_Down: return kDown;
        case Action::M_Ok: return kFire;
        case Action::M_Num0: return kKeyNum0;
        case Action::M_Num1: return kKeyNum1;
        case Action::M_Num2: return kKeyNum2;
        case Action::M_Num3: return kKeyNum3;
        case Action::M_Num4: return kKeyNum4;
        case Action::M_Num5: return kKeyNum5;
        case Action::M_Num6: return kKeyNum6;
        case Action::M_Num7: return kKeyNum7;
        case Action::M_Num8: return kKeyNum8;
        case Action::M_Num9: return kKeyNum9;
        case Action::M_Star: return kStar;
        case Action::M_Pound: return kPound;
        case Action::M_LeftSoft: return kSoftLeft;
        case Action::M_RightSoft: return kSoftRight;
        default: return 0;
    }
}

std::map<unsigned, int> g_emitted;
int g_refs[512] = {};

inline bool Com_InGame() {
    return g_context ? g_context() == Context::Gameplay : false;
}

inline bool Com_InMenu() {
    return g_context ? g_context() == Context::Menu : true;
}

inline bool Com_InMiniGame() {
    return g_context ? g_context() == Context::MiniGameplay : false;
}

void IN_AddDebugText(const char* text, ...) {
    static char buf[1024];

    va_list args;
    va_start(args, text);
    vsnprintf(buf, sizeof(buf), text, args);
    va_end(args);

    g_inputDebugText.append(buf);
    g_inputDebugText.append("\n");
}

void IN_AppendDebugTextToGlobal() {
    if (!g_inputDebugText.empty()) {
        R_AppendDebugText(g_inputDebugText.c_str());
        g_inputDebugText.clear();
    }
}

#ifdef _DEBUG
#define IN_ADD_DEBUG_TEXT IN_AddDebugText
#define IN_APPEND_DEBUG_TEXT IN_AppendDebugTextToGlobal
#else
#define IN_ADD_DEBUG_TEXT(...)
#define IN_APPEND_DEBUG_TEXT()
#endif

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

inline int8_t normalizeStick(int d) {
#if 1
    return (int8_t)std::clamp<int>(d * 100 / 127, -INT8_MAX, INT8_MAX);
    //return (int8_t)std::clamp<int>(d, -INT8_MAX, INT8_MAX);
#else
    const int sign = (d < 0) ? -1 : 1;
    int mag = int(std::abs(d) * 100.0f / 127.0f);
    return (int8_t)std::clamp<int>(sign * mag, INT8_MIN, INT8_MAX);
#endif
}

inline void IN_SetGrabMouse(bool grab)
{
    if (g_grabMouse != grab)
    {
        g_grabMouse = grab;
        SDL_SetRelativeMouseMode(grab ? SDL_TRUE : SDL_FALSE);
    }
}

inline void IN_GrabMouse()
{
    IN_SetGrabMouse(Com_InGame() || Com_InMiniGame());
}

c3dKeyState_t keyState[KPadSize] = {};
Uint64 now;
int g_windowWidth = 1;
int g_windowHeight = 1;

constexpr unsigned long long kFirstRepeatUs = 400000;
constexpr unsigned long long kRepeatUs = 150000;

inline bool IN_UpdateKeyRepeat(int i)
{
    bool repeat = false;
    if (keyState[i].nextRepeatAt == 0) {
        keyState[i].nextRepeatAt = now + kFirstRepeatUs;
    } else if (now >= keyState[i].nextRepeatAt) {
        keyState[i].nextRepeatAt = now + kRepeatUs;
        repeat = true;
    }
    return repeat;
}

void click_single(Action action) {
    Context ctx = g_context ? g_context() : Context::Menu;
    int code = translate(action, ctx);
    if (g_down) {
        g_down(code);
    }
    if (g_up) {
        g_up(code);
    }
}

inline void IN_MapToGameScreenCoord(int *win_x, int *win_y)
{
    *win_x = (*win_x * c3d::kScreenW) / g_windowWidth;
    *win_y = (*win_y * c3d::kScreenH) / g_windowHeight;
}

inline void IN_HandleKey(const SDL_Event *e)
{
    bool down;
    bool repeat;

    for (int i = 0; i < KPadSize; ++i) {
        unsigned src = kPad[i].source;
        if (src == (unsigned)e->key.keysym.sym) {
            down = e->key.type == SDL_KEYDOWN;
            IN_ADD_DEBUG_TEXT("Key %s: %d", down ? "down" : "up", src);

            if (down) {
                repeat = IN_UpdateKeyRepeat(i);
                press(src, Com_InGame() || Com_InMiniGame() ? kPad[i].action : kPad[i].menuAction, repeat);
            } else {
                keyState[i].nextRepeatAt = 0;
                release(src);
            }
            keyState[i].held = down;
            break;
        }
    }
}

inline void IN_HandleMouse(const SDL_Event *e) {
    bool down = e->button.type == SDL_MOUSEBUTTONDOWN;
    bool repeat;

    if (Com_InMenu() && e->button.button == SDL_BUTTON_LEFT && down)
    {
        int rx = e->button.x;
        int ry = e->button.y;
        IN_MapToGameScreenCoord(&rx, &ry);
        IN_ADD_DEBUG_TEXT("Mouse left click: %d %d -> %d %d", e->button.x, e->button.y, rx, ry);
        g_tapX = rx;
        g_tapY = ry;
        g_pendingTap = true;
        return;
    }

    for (int i = 0; i < MPadSize; ++i) {
        unsigned src = mPad[i].source;
        if (src == e->button.button) {
            IN_ADD_DEBUG_TEXT("Mouse %s: %d", down ? "down" : "up", src);

            if (down) {
                repeat = IN_UpdateKeyRepeat(i);
                press(src, Com_InGame() || Com_InMiniGame() ? mPad[i].action : mPad[i].menuAction, repeat);
            } else {
                keyState[i].nextRepeatAt = 0;
                release(src);
            }
            keyState[i].held = down;
            break;
        }
    }
}

inline void IN_HandleMouseWheel(const SDL_Event *e) {
    Sint32 dy = (e->wheel.direction == SDL_MOUSEWHEEL_FLIPPED) ? -e->wheel.y : e->wheel.y;
    if (dy != 0)
    {
        IN_ADD_DEBUG_TEXT("Wheel: %d", dy);
        if (Com_InGame())
        {
            click_single(dy > 0 ? Action::PrevWeapon : Action::NextWeapon);
        }
        else
        {
            click_single(dy > 0 ? Action::M_Up : Action::M_Down);
        }
    }
}

inline void IN_InputMenuKeys(const std::initializer_list<Action> &actions)
{
    for (auto action : actions)
    {
        click_single(action);
    }
}

inline void G_InputCheat(const char *name, const std::initializer_list<Action> &actions)
{
    if (!Com_InMenu()) // TODO: check game in about menu
    {
        platform::log("Game not in about menu");
        return;
    }
    IN_InputMenuKeys(actions);
    click_single(Action::M_Ok);
    platform::log("Game cheat '%s' enabled", name);
}

// #2225 + enter
void G_Cheat_AllLevels()
{
    G_InputCheat("All levels", {Action::M_Pound, Action::M_Num2, Action::M_Num2, Action::M_Num2, Action::M_Num5});
}

// #8885 + enter
void G_Cheat_GodMode()
{
    G_InputCheat("God mode", {Action::M_Pound, Action::M_Num8, Action::M_Num8, Action::M_Num8, Action::M_Num5});
}

// #7775 + enter
void G_Cheat_DebugText()
{
    G_InputCheat("Debug text", {Action::M_Pound, Action::M_Num7, Action::M_Num7, Action::M_Num7, Action::M_Num5});
}

bool g_allowCheats = false;

void G_CheckCheats()
{
    auto mod = SDL_GetModState();
    if ((mod & KMOD_CTRL)/* && (mod & KMOD_SHIFT)*/ && (mod & KMOD_ALT))
    {
        const Uint8 *keyStates = SDL_GetKeyboardState(nullptr);

        if (keyStates[SDL_SCANCODE_C])
        {
            g_allowCheats = !g_allowCheats;
            if (g_allowCheats)
            {
                platform::log("Game cheats enabled(Please open `About` menu first)");
                platform::log("  1. God mod: Ctrl + Alt + G");
                platform::log("  2. All levels: Ctrl + Alt + L");
                platform::log("  3. Debug text: Ctrl + Alt + D");
            }
            else
                platform::log("Game cheats disabled");
        }
        else if (g_allowCheats)
        {
            if (keyStates[SDL_SCANCODE_G]) // Ctrl + Alt + G = god mode
                G_Cheat_GodMode();
            else if (keyStates[SDL_SCANCODE_L]) // Ctrl + Alt + L = all levels
                G_Cheat_AllLevels();
            else if (keyStates[SDL_SCANCODE_D]) // Ctrl + Alt + D = debug text
                G_Cheat_DebugText();
        }
    }
}
#if 1
#define G_CHECKCHEATS G_CheckCheats()
#else
#define G_CHECKCHEATS
#endif

}  // namespace

void init(void (*keyDown)(int), void (*keyUp)(int), Context (*context)()) {
    g_down = keyDown;
    g_up = keyUp;
    g_context = context;
    g_rStickX = 0;
    g_rStickY = 0;
    display::R_GetWindowSize(&g_windowWidth, &g_windowHeight);
}

void releaseAll() {
    IN_SetGrabMouse(false);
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

void poll() {
    now = SDL_GetPerformanceCounter();

    IN_GrabMouse();

    g_rStickX = 0;
    g_rStickY = 0;

    Sint32 x = 0;
    Sint32 y = 0;

    SDL_Event e;
    while (SDL_PollEvent(&e)) {

        switch (e.type) {
            case SDL_KEYDOWN:
            case SDL_KEYUP:
                IN_HandleKey(&e);
                break;

            case SDL_MOUSEBUTTONDOWN:
            case SDL_MOUSEBUTTONUP:
                IN_HandleMouse(&e);
                break;

            case SDL_MOUSEWHEEL:
                IN_HandleMouseWheel(&e);
                break;

            case SDL_MOUSEMOTION:
                if (Com_InGame() && g_grabMouse)
                {
                    IN_ADD_DEBUG_TEXT("Motion: %d %d", e.motion.xrel, e.motion.yrel);
                    // const int rx = (x * c3d::kScreenW) / 1920;
                    // const int ry = (y * c3d::kScreenH) / 1088;
                    x += e.motion.xrel;
                    y += e.motion.yrel;
                }
                break;

            case SDL_WINDOWEVENT:
                if (e.window.event == SDL_WINDOWEVENT_MOVED)
                {
                    c3d::g_windowPosX.SetInteger(e.window.data1);
                    c3d::g_windowPosY.SetInteger(e.window.data2);
                }
#if !defined(_DIII4A)
                else if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED)
                {
                    display::R_Resize(e.window.data1, e.window.data2);
					display::R_GetWindowSize(&g_windowWidth, &g_windowHeight);
                }
#endif
                break;

            case SDL_QUIT:
                g_game->quit = true;
                break;

            default:
                break;
        }
    }

    g_rStickX = normalizeStick(x);
    g_rStickY = normalizeStick(y);

    G_CHECKCHEATS;

    IN_APPEND_DEBUG_TEXT();

#if 0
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
#endif
}

bool consumeMenuTouch(int& outX, int& outY, int& outSwipeDy) {
    if (std::abs(g_touchSwipeDy) >= 18) {
        outX = g_touchStartX;
        outY = g_touchLastY;
        outSwipeDy = g_touchSwipeDy;
        g_touchSwipeDy = 0;
        return true;
    }
    return false;
}

bool consumeMenuClick(int& outX, int& outY) {
    if (g_pendingTap) {
        outX = g_tapX;
        outY = g_tapY;
        g_pendingTap = false;
        return true;
    }
    return false;
}

}  // namespace input
