#ifndef _C3D_CONSTANTS_H
#define _C3D_CONSTANTS_H

namespace c3d {
// gWorld::commandMode
enum c3dSquadCommand_t {
	SC_1 = 0,
	SC_2 = 1,
	SC_3 = 2,
};

#define C3D_CHAR_KEYCODE(x) ((int)((char)(#x[0])))
#define C3D_CHAR_KEYCODE2(x) ((int)(x))
#define ENUM_c3dCharKeyCode(name, x) KEY_##name = C3D_CHAR_KEYCODE(x)
enum c3dKeyCode_t {
	KEY_UP = -1,
	KEY_DOWN = -2,
	KEY_LEFT = -3,
	KEY_RIGHT = -4,
	KEY_FIRE = -5,
	KEY_SOFT_LEFT = -6,
	KEY_SOFT_RIGHT = -7,
	KEY_NUM0 = 48,
	KEY_NUM1 = 49,
	KEY_NUM2 = 50,
	KEY_NUM3 = 51,
	KEY_NUM4 = 52,
	KEY_NUM5 = 53,
	KEY_NUM6 = 54,
	KEY_NUM7 = 55,
	KEY_NUM8 = 56,
	KEY_NUM9 = 57,
	KEY_START = 42, // *
	KEY_POUND = 35, // #
	//ENUM_c3dCharKeyCode(A, a),
};

enum c3dAction_t {
	GAME_UP = 1,
	GAME_LEFT = 2,
	GAME_RIGHT = 5,
	GAME_DOWN = 6,
	GAME_FIRE = 8,
	GAME_A = 9,
	GAME_B = 10,
	GAME_C = 11,
	GAME_D = 12,
};

// gWorld::uiScreenId
enum c3dUIScreenId_t {
	UI_SOUND_CONFIRM = 0, // Sound confirmation (v.J)
	UI_MAIN_MENU = 1, // Main Menu (v.v)
	UI_GAME_MENU = 2, // In-game Pause Menu (v.r)
	UI_OPTION = 3, // Gameplay Options (v.y)
	UI_LEVEL = 4, // Select Level (v.K)
	UI_DIFFICULTY = 5, // Difficulty Select (v.s)
	UI_HELP = 14, // Help (v.u)
	UI_ABOUT = 15, // About / Credits + cheat input (v.p)
	UI_RESTART = 19, // Restart prompt (v.B)
	UI_MULTIPLAYER = 20, // // Multiplayer (v.w)

	UI_TERM_MENU = 25, // Terminal Root (v.x)
	UI_TERM_CAMERA_LIST = 26, // Security Cameras list (v.I)
	UI_TERM_CAMERA_CONTROL = 27, // Single Camera / Door control (v.a(int))
	UI_GAME_END = 29, // Game Won / End (v.e)
	UI_TERM_MINIGAME = 30, // Bonus Minigame submenu (v.z)
};

enum c3dUIAction_t {
	UA_OPEN_MAINMENU = 0,
	UA_SELECT_DIFFICULTY = 1,
	UA_OPEN_OPTION = 2,
	UA_OPEN_ABOUT = 5,
	UA_SELECT_LEVEL = 7,
	UA_CONTINUE_GAME = 9,
	UA_BACK = 10,
	UA_EXIT = 11,
	UA_OPEN_MPGAMEMENU = 21,
	UA_SERVER_CREATE = 22,
	UA_CLIENT_CONNECT = 23,
	UA_PLAY_MINIGAME = 29,
	UA_END_GAME = 31,
};

enum c3dWeapon_t {
	WP_NONE = 0,
	WP_PISTOL = 1,
	WP_SHOTGUN = 2,
	WP_MACHINEGUN = 3,
	WP_ROCKETLAUNCHER = 4,
	WP_NUM_WEAPONS = 5,
};

constexpr int C3D_LEVEL_FIRST = 1;
constexpr int C3D_LEVEL_END = 12;

constexpr int C3D_FIND_TERMINAL_MAX_DIST = 700;
};

#endif
