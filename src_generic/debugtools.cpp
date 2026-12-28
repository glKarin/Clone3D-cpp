#include "debugtools.h"

#include <vector>
#include <assert.h>
#include <cstdint>
#include <string>
#include <type_traits>

#include "simplex.h"

extern uint64_t g_game_frame;

struct c3dColor_t {
	uint8_t r, g, b, a;
};

struct c3dPoint_t {
	int32_t x, y;
};

enum c3dDebugType {
    DT_TEXT = 1,
    DT_COLOR = 2,
};

struct c3dDebugText {
    int type;
    int x;
    int y;
    int align;
    char text[1024];
};
struct c3dDebugColor {
    int type;
    uint8_t r, g, b, a;
};
static_assert(std::is_pod<c3dDebugText>(), "");
static_assert(std::is_pod<c3dDebugColor>(), "");

static std::vector<uint8_t> g_debugData;
static c3dColor_t g_debugColor;
static std::string g_debugText;
static c3dDebugDrawFunc_t g_debugDrawFunc;

static float RB_DrawTextLength(const char *text, float scale, int len)
{
	int i, num, index, charIndex;
	float spacing, textLen = 0.0f;

	if (text && *text) {
		if (!len) {
			len = strlen(text);
		}

		for (i = 0; i < len; i++) {
			charIndex = text[i] - 32;

			if (charIndex < 0 || charIndex > NUM_SIMPLEX_CHARS) {
				continue;
			}

			num = simplex[charIndex][0] * 2;
			spacing = simplex[charIndex][1];
			index = 2;

			while (index - 2 < num) {
				if (simplex[charIndex][index] < 0) {
					index++;
					continue;
				}

				index += 2;

				if (simplex[charIndex][index] < 0) {
					index++;
					continue;
				}
			}

			textLen += spacing * scale;
		}
	}

	return textLen;
}

static void RB_DrawText(const char *text, const c3dPoint_t *origin, float scale, const c3dColor_t *color, const int align)
{
	if (!text || !text[0]) return;

	int i, j, len, num, index, charIndex, line;
	float textLen, spacing;
	c3dPoint_t org = {}, p1 = {}, p2 = {};

	if (color)
		g_debugDrawFunc.setColor(color->r, color->g, color->b, color->a);

	if (text[0] == '\n') {
		line = 1;
	} else {
		line = 0;
	}
	line++; //karin: align top

	len = strlen(text);

	for (i = 0; i < len; i++) {

		if (i == 0 || text[i] == '\n') {
			org.x = origin->x;
			org.y = origin->y + (line * 36.0f * scale);

			if (align != 0) {
				for (j = 1; i+j <= len; j++) {
					if (i+j == len || text[i+j] == '\n') {
						textLen = RB_DrawTextLength(text+i, scale, j);
						break;
					}
				}

				if (align == 2) {
					// right
					org.x += textLen;
				} else if (align == 1) {
					// center
					org.x += (textLen * 0.5f);
				}
			}

			line++;
		}

		charIndex = text[i] - 32;

		if (charIndex < 0 || charIndex > NUM_SIMPLEX_CHARS) {
			continue;
		}

		num = simplex[charIndex][0] * 2;
		spacing = simplex[charIndex][1];
		index = 2;

		while (index - 2 < num) {
			if (simplex[charIndex][index] < 0) {
				index++;
				continue;
			}

			p1.x = org.x + scale * simplex[charIndex][index]/* * -viewAxis[1] + scale * simplex[charIndex][index+1] * viewAxis[2]*/;
			p1.y = org.y - scale * simplex[charIndex][index+1];
			index += 2;

			if (simplex[charIndex][index] < 0) {
				index++;
				continue;
			}

			p2.x = org.x + scale * simplex[charIndex][index]/* * -viewAxis[1] + scale * simplex[charIndex][index+1] * viewAxis[2]*/;
			p2.y = org.y - scale * simplex[charIndex][index+1];

			g_debugDrawFunc.drawLine(p1.x, p1.y, p2.x, p2.y);
		}

		org.x += (spacing * scale);
	}
}

template<class T>
inline T * R_AllocDebugItem(c3dDebugType type) {
    auto offset = g_debugData.size();
    g_debugData.resize(offset + sizeof(T));
    auto ptr = (T *)(g_debugData.data() + offset);
    ptr->type = type;
    return ptr;
}

void R_AddDebugText(const char* text, int x, int y, int align) {
    if (!text || !text[0])
        return;
    auto ptr = R_AllocDebugItem<c3dDebugText>(DT_TEXT);
    ptr->x = x;
    ptr->y = y;
    ptr->align = align;
    strncpy(ptr->text, text, sizeof(ptr->text));
}

void R_SetDebugColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    auto ptr = R_AllocDebugItem<c3dDebugColor>(DT_COLOR);
    ptr->r = r;
    ptr->g = g;
    ptr->b = b;
    ptr->a = a;
}

void R_AppendDebugText(const char* text) {
	static uint64_t lastFrame;
	if (g_game_frame != lastFrame) {
		g_debugText.clear();
		lastFrame = g_game_frame;
	}

    if (!text || !text[0])
        return;
    g_debugText.append(text);
}

template<class T>
inline static const T * R_GetDebugItem(int &index) {
    if (index == g_debugData.size())
        return nullptr;
    auto ptr = (T *)(&g_debugData[index]);
    index += sizeof(T);
    return ptr;
}

inline static int R_GetDebugType(int index) {
    if (index == g_debugData.size())
        return -1;
    auto ptr = (int *)(&g_debugData[index]);
    return *ptr;
}

static void R_DrawDebugText(const c3dDebugText *text) {
	if (g_debugDrawFunc.drawLine) {
		c3dPoint_t origin{text->x, text->y};
		RB_DrawText(text->text, &origin, 1.0f, nullptr, text->align);
	}
}

static void R_DrawDebugColor(const c3dDebugColor *color) {
	if (g_debugDrawFunc.setColor) {
		g_debugColor.r = color->r;
		g_debugColor.g = color->g;
		g_debugColor.b = color->b;
		g_debugColor.a = color->a;
		g_debugDrawFunc.setColor(g_debugColor.r, g_debugColor.g, g_debugColor.b, g_debugColor.a);
	}
}

void R_RenderDebug() {
    if (!g_debugData.empty()) {
        g_debugColor.r = g_debugColor.g = g_debugColor.b = g_debugColor.a = 255;

        int i = 0;
        int type;
        while ((type = R_GetDebugType(i)) != -1) {
            switch (type) {
                case DT_TEXT: {
                    auto text = R_GetDebugItem<c3dDebugText>(i);
                    R_DrawDebugText(text);
                }
                    break;
                case DT_COLOR: {
                    auto color = R_GetDebugItem<c3dDebugColor>(i);
                    R_DrawDebugColor(color);
                }
                    break;
                default:
                    assert(0);
                    break;
            }
        }
        g_debugData.clear();
    }

    if (!g_debugText.empty()) {
        c3dPoint_t origin{0, 0};
        c3dColor_t color{255, 255, 255, 255};
        RB_DrawText(g_debugText.c_str(), &origin, 1.0f, &color, ALIGN_LEFT);
        //g_debugText.clear();
    }
}

void R_SetDebugDrawFunc(const c3dDebugDrawFunc_t *func) {
    g_debugDrawFunc = *func;
}