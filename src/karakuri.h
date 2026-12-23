#ifndef KARAKURI_H
#define KARAKURI_H

// Karakuri por dentro. Cada parte solo conoce la suya:
//   images.c  imágenes en memoria y los trozos que se dibujan (sprites)
//   batch.c   junta los sprites de un frame y los pinta con OpenGL
//   input.c   teclas pulsadas
//   timing.c  pasos fijos y tiempos de los frames
//   karakuri_plugin.c  las funciones del script y la capa de Trama

#include "trama_layer.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// ---------------------------------------------------------------- imágenes

typedef struct {
    uint8_t *pixels;       // RGBA, con el color ya multiplicado por el alfa
    int      width, height;
    bool     smooth;       // false: píxeles nítidos al ampliar
    unsigned texture;      // la de OpenGL en la ventana abierta (0: sin subir)
} KkImage;

/** Un trozo de una imagen: lo que se dibuja. El 0 es un blanco liso. */
typedef struct {
    uint32_t image;
    int      x, y, width, height;
} KkSprite;

typedef struct {
    KkImage  *images;
    uint32_t  image_count;
    KkSprite *sprites;
    uint32_t  sprite_count;
    uint32_t  circle;      // sprite del círculo (0: sin crear)
} KkImages;

/** Deja listo el sprite 0 (el blanco de los rectángulos). false sin memoria. */
bool kk_images_ready(KkImages *images);
/** Las tres dan el id del sprite, o 0 (con el motivo). */
uint32_t kk_images_load(KkImages *images, const char *path, bool smooth, char *error, size_t error_size);
/** Se queda `pixels` (malloc), RGBA sin multiplicar. */
uint32_t kk_images_add(KkImages *images, uint8_t *pixels, int width, int height, bool smooth, char *error,
                       size_t error_size);
/** El círculo blanco de karakuri.circle (se crea la primera vez), o 0. */
uint32_t kk_images_circle(KkImages *images);
uint32_t kk_images_cut(KkImages *images, uint32_t sprite, int x, int y, int width, int height, char *error,
                       size_t error_size);
void kk_images_free(KkImages *images);

// ---------------------------------------------------------------- dibujo

// Un sprite en la GPU (32 bytes).
typedef struct {
    float    x, y;                     // centro, en unidades de la ventana
    float    half_width, half_height;
    float    angle;                    // radianes
    uint16_t left, top, right, bottom; // en la imagen, en píxeles
    uint8_t  color[4];                 // RGBA, multiplicado por el alfa
} KkInstance;

typedef struct {
    uint32_t image, first, count;
} KkRun;       // sprites seguidos de la misma imagen: una llamada de dibujo

typedef struct {
    KkInstance *instances;
    uint32_t    count, capacity;
    KkRun      *runs;
    uint32_t    run_count, run_capacity;
    float       camera_x, camera_y, zoom;   // el punto del mundo en `origin`
    float       origin_x, origin_y;         // unidades de la ventana
} KkBatch;

void kk_batch_begin(KkBatch *batch);
bool kk_batch_add(KkBatch *batch, const KkImages *images, uint32_t sprite, float x, float y, float width,
                  float height, float angle, uint32_t rgb, float opacity);
void kk_batch_free(KkBatch *batch);

typedef struct KkPainter KkPainter;
KkPainter *kk_painter_open(TramaGlProc proc, void *host, char *error, size_t error_size);
void kk_painter_draw(KkPainter *painter, KkImages *images, const KkBatch *batch, const TramaLayerFrame *frame,
                     uint32_t background);
void kk_painter_close(KkPainter *painter, KkImages *images);

// ---------------------------------------------------------------- entrada

enum { KK_KEYS = 64, KK_KEY_NAME = 32 };

typedef struct {
    struct KkKey {
        char name[KK_KEY_NAME];        // vacío: libre
        bool down, pressed, released;
    } keys[KK_KEYS];
    float mouse_x, mouse_y;            // en unidades del juego
    bool mouse_down, mouse_pressed;
} KkInput;

void kk_input_key(KkInput *input, const char *name, bool down);
const struct KkKey *kk_input_find(const KkInput *input, const char *name);
/** Olvida lo que se pulsó y soltó: ya lo vio un paso. */
void kk_input_seen(KkInput *input);

// ---------------------------------------------------------------- tiempo

enum { KK_TIMES = 1024, KK_MAX_STEPS = 8 };

typedef struct {
    double   step;          // segundos de cada paso
    double   pending;       // tiempo que aún no se ha simulado
    double   fixed_frame;   // KARAKURI_FRAME_TIME: cada frame dura esto (pruebas); 0, lo que dure
    float    times[KK_TIMES];   // ms de los últimos frames
    uint32_t time_count, time_next;
    uint64_t frames, steps;
} KkTiming;

typedef struct {
    double fps, average_ms, slow_ms, worst_ms;   // slow: el 1 % de frames más lentos pasa de esto
} KkSummary;

void kk_timing_start(KkTiming *timing, double steps_per_second);
/** Pasos que tocan en un frame que llega `dt` después del anterior. */
int  kk_timing_advance(KkTiming *timing, double dt);
/** Cuánto se ha avanzado hacia el paso siguiente: 0 (acaba de pasar uno) a 1. */
double kk_timing_blend(const KkTiming *timing);
KkSummary kk_timing_summary(const KkTiming *timing);

#endif
