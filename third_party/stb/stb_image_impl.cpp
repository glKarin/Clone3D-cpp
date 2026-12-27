#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include <cstdint>
#include <vector>

static std::vector<unsigned char> Image_ABGRToRGBA(const uint8_t *data, int width, int height) {
    std::vector<unsigned char> pixels(width * height * 4);
    const uint8_t *src = data;
    auto dst = pixels.data();
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            dst[0] = src[3];
            dst[1] = src[2];
            dst[2] = src[1];
            dst[3] = src[0];
            src += 4;
            dst += 4;
        }
    }
    return pixels;
}

void Image_SavePNG(const char *path, const uint8_t *data, int width, int height) {
    stbi_write_png(path, width, height, 4, data, width * 4);
}

void Image_SaveTGA(const char *path, const uint8_t *data, int width, int height) {
    stbi_write_tga(path, width, height, 4, data);
}