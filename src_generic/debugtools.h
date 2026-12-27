#ifndef CLONE3D_CPP_DEBUGTOOLS_H
#define CLONE3D_CPP_DEBUGTOOLS_H

#include <cstdint>

enum c3dDebugTextAlign {
    ALIGN_LEFT = 0,
    ALIGN_CENTER = 1,
    ALIGN_RIGHT = 2,
};

typedef void (*c3dSetColor_f)(uint8_t r, uint8_t g, uint8_t b, uint8_t a);
typedef void (*c3dDrawLine_f)(int32_t x1, int32_t y1, int32_t x2, int32_t y2);

struct c3dDebugDrawFunc_t {
    c3dSetColor_f setColor;
    c3dDrawLine_f drawLine;
};

void R_SetDebugDrawFunc(const c3dDebugDrawFunc_t *func);
void R_RenderDebug();
void R_AddDebugText(const char* text, int x, int y, int align);
void R_SetDebugColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a);
void R_AppendDebugText(const char* text);

#endif //CLONE3D_CPP_DEBUGTOOLS_H
