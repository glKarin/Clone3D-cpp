#ifndef CLONE3D_CPP_SETTINGS_H
#define CLONE3D_CPP_SETTINGS_H

#include "cvar.h"

namespace c3d
{
    extern Cvar g_windowPosX;
    extern Cvar g_windowPosY;
    extern Cvar g_windowWidth;
    extern Cvar g_windowHeight;

    void Com_Init(int argc, char* argv[]);
    void Com_Shutdown();
};


#endif //CLONE3D_CPP_SETTINGS_H