// Las imágenes viven en memoria aunque no haya ventana (un programa las
// carga al empezar): batch.c las sube a la GPU la primera vez que se dibujan.

#include "karakuri.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_MAX_DIMENSIONS 8192
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#endif
#include "stb_image.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

static uint32_t add_sprite(KkImages *images, KkSprite sprite, char *error, size_t error_size) {
    KkSprite *grown = realloc(images->sprites, (images->sprite_count + 1) * sizeof *grown);
    if (!grown) {
        snprintf(error, error_size, "out of memory");
        return 0;
    }
    images->sprites = grown;
    images->sprites[images->sprite_count] = sprite;
    return images->sprite_count++;
}

// El blanco liso (imagen y sprite 0), con lo primero que se cargue o dibuje.
bool kk_images_ready(KkImages *images) {
    if (images->sprite_count) return true;
    char ignored[8];
    uint8_t *white = malloc(4);
    KkImage *list = realloc(images->images, sizeof *list);
    if (list) images->images = list;
    if (!white || !list) {
        free(white);
        return false;
    }
    memset(white, 255, 4);
    list[0] = (KkImage){ .pixels = white, .width = 1, .height = 1 };
    images->image_count = 1;
    add_sprite(images, (KkSprite){ 0, 0, 0, 1, 1 }, ignored, sizeof ignored);
    if (images->sprite_count) return true;
    free(white);
    images->image_count = 0;
    return false;
}

uint32_t kk_images_add(KkImages *images, uint8_t *pixels, int width, int height, bool smooth, char *error,
                       size_t error_size) {
    KkImage *grown = kk_images_ready(images)
        ? realloc(images->images, (images->image_count + 1) * sizeof *grown) : NULL;
    if (!grown) {
        snprintf(error, error_size, "out of memory");
        free(pixels);
        return 0;
    }
    images->images = grown;
    for (size_t i = 0; i < (size_t)width * (size_t)height; i++) {
        uint8_t *p = pixels + i * 4;
        for (int c = 0; c < 3; c++) p[c] = (uint8_t)((p[c] * p[3] + 127) / 255);
    }
    uint32_t image = images->image_count;
    uint32_t sprite = add_sprite(images, (KkSprite){ image, 0, 0, width, height }, error, error_size);
    if (!sprite) {
        free(pixels);
        return 0;
    }
    images->images[image] = (KkImage){ .pixels = pixels, .width = width, .height = height, .smooth = smooth };
    images->image_count++;
    return sprite;
}

uint32_t kk_images_load(KkImages *images, const char *path, bool smooth, char *error, size_t error_size) {
    int width = 0, height = 0, channels = 0;
    FILE *file = fopen(path, "rb");
    if (!file) {
        snprintf(error, error_size, "could not open %s", path);
        return 0;
    }
    uint8_t *pixels = stbi_load_from_file(file, &width, &height, &channels, 4);
    fclose(file);
    if (!pixels) {
        snprintf(error, error_size, "%s: %s (PNG or JPEG, up to %d pixels per side)", path, stbi_failure_reason(),
                 STBI_MAX_DIMENSIONS);
        return 0;
    }
    return kk_images_add(images, pixels, width, height, smooth, error, error_size);
}

uint32_t kk_images_circle(KkImages *images) {
    enum { SIZE = 64 };
    if (images->circle) return images->circle;
    uint8_t *pixels = malloc(SIZE * SIZE * 4);
    if (!pixels) return 0;
    for (int y = 0; y < SIZE; y++) {
        for (int x = 0; x < SIZE; x++) {
            // El borde se difumina en un píxel: se ve redondo a cualquier tamaño.
            float distance = hypotf((float)x + 0.5f - SIZE / 2, (float)y + 0.5f - SIZE / 2);
            float inside = fminf(fmaxf(SIZE / 2 - distance, 0.0f), 1.0f);
            uint8_t *p = pixels + (y * SIZE + x) * 4;
            p[0] = p[1] = p[2] = 255;
            p[3] = (uint8_t)(inside * 255.0f + 0.5f);
        }
    }
    char ignored[64];
    images->circle = kk_images_add(images, pixels, SIZE, SIZE, true, ignored, sizeof ignored);
    return images->circle;
}

uint32_t kk_images_cut(KkImages *images, uint32_t sprite, int x, int y, int width, int height, char *error,
                       size_t error_size) {
    if (sprite == 0 || sprite >= images->sprite_count) {
        snprintf(error, error_size, "there is no sprite %u", sprite);
        return 0;
    }
    KkSprite from = images->sprites[sprite];
    if (x < 0 || y < 0 || width < 1 || height < 1 || width > from.width || height > from.height ||
        x > from.width - width || y > from.height - height) {
        snprintf(error, error_size, "%d, %d, %dx%d is outside the %dx%d image", x, y, width, height, from.width,
                 from.height);
        return 0;
    }
    return add_sprite(images, (KkSprite){ from.image, from.x + x, from.y + y, width, height }, error, error_size);
}

void kk_images_free(KkImages *images) {
    for (uint32_t i = 0; i < images->image_count; i++) free(images->images[i].pixels);
    free(images->images);
    free(images->sprites);
    *images = (KkImages){ 0 };
}
