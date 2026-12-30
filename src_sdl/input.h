// input.h - SceCtrl polling and MIDP keypad mapping for Clone 3D PS Vita port.
#pragma once

#include <cstdint>

namespace input {

enum class Context {
    Gameplay,
    Menu,
    MiniGameplay,
};

enum class Action {
    Left,
    Right,
    Up,
    Down,
    StrafeLeft,
    StrafeRight,
    Fire,
    CycleWeapon,
#define NextWeapon CycleWeapon
    AltLeft,
    AltRight,
    Pause,
    Back,
    LookUp,
    LookDown,
    Command,
    PrevWeapon,
    Command1,
    Command2,
    Command3,
    Weapon1,
    Weapon2,
    Weapon3,
    Weapon4,
    WeaponReload,

    M_Left,
    M_Right,
    M_Up,
    M_Down,
    M_Ok,
    M_LeftSoft,
    M_RightSoft,
    M_Num1,
    M_Num2,
    M_Num3,
    M_Num4,
    M_Num5,
    M_Num6,
    M_Num7,
    M_Num8,
    M_Num9,
    M_Num0,
    M_Star,
    M_Pound,

    Count
};

void init(void (*keyDown)(int), void (*keyUp)(int), Context (*context)());
void poll();
void releaseAll();
bool quitComboHeld();  // SELECT + L + R
int8_t rightStickX();  // -100..+100 (look yaw)
int8_t rightStickY();  // -100..+100 (look pitch)
bool consumeMenuTouch(int& outX, int& outY, int& outSwipeDy);
bool consumeMenuClick(int& outX, int& outY);

}  // namespace input
