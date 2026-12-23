// Karakuri sin ventana: pasos fijos, teclas, imágenes y la lista de sprites.
#include "karakuri.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void timing(void) {
    // Un segundo da los mismos pasos a cualquier velocidad de dibujo.
    static const int speeds[] = { 30, 60, 144, 240, 1000 };
    static KkTiming t;
    for (size_t i = 0; i < sizeof speeds / sizeof *speeds; i++) {
        kk_timing_start(&t, 120);
        int steps = 0;
        for (int f = 0; f < speeds[i]; f++) steps += kk_timing_advance(&t, 1.0 / speeds[i]);
        assert(steps == 120);
        assert(kk_timing_blend(&t) >= 0.0 && kk_timing_blend(&t) <= 1.0);
    }
    // Una parada larga no acumula pasos.
    kk_timing_start(&t, 120);
    assert(kk_timing_advance(&t, 5.0) == KK_MAX_STEPS);
    assert(kk_timing_advance(&t, 0.0) == 0);

    kk_timing_start(&t, 120);
    assert(kk_timing_summary(&t).fps == 0.0);
    for (int i = 0; i < 2000; i++) kk_timing_advance(&t, i % 50 == 0 ? 0.020 : 0.005);
    KkSummary s = kk_timing_summary(&t);
    assert(fabs(s.average_ms - 5.3) < 0.1 && fabs(s.slow_ms - 20.0) < 0.01 && fabs(s.worst_ms - 20.0) < 0.01);
}

static void input(void) {
    KkInput in = { 0 };
    kk_input_key(&in, "Left", true);
    assert(kk_input_find(&in, "left")->down && kk_input_find(&in, "LEFT")->pressed);
    kk_input_seen(&in);
    assert(kk_input_find(&in, "Left")->down && !kk_input_find(&in, "Left")->pressed);
    // Pulsada y soltada entre dos pasos: se ve una vez.
    kk_input_key(&in, "Space", true);
    kk_input_key(&in, "Space", false);
    const struct KkKey *space = kk_input_find(&in, "Space");
    assert(!space->down && space->pressed && space->released);
    kk_input_seen(&in);
    assert(!kk_input_find(&in, "Space") && kk_input_find(&in, "Left"));
    // Más teclas de las que caben: no se escribe fuera.
    for (int i = 0; i < KK_KEYS + 10; i++) {
        char name[16];
        snprintf(name, sizeof name, "K%d", i);
        kk_input_key(&in, name, true);
    }
}

static void drawing(void) {
    KkImages images = { 0 };
    char error[256] = { 0 };
    assert(!kk_images_load(&images, "/nonexistent.png", true, error, sizeof error) && strstr(error, "could not open"));
    uint8_t *pixels = calloc(8 * 4, 4);
    memset(pixels, 200, 4);
    pixels[3] = 128;
    uint32_t a = kk_images_add(&images, pixels, 8, 4, false, error, sizeof error);
    uint32_t b = kk_images_add(&images, calloc(4, 4), 2, 2, true, error, sizeof error);
    assert(a == 1 && b == 2);
    assert(images.images[1].pixels[0] == 100 && images.images[1].pixels[3] == 128);   // multiplicado por el alfa
    uint32_t piece = kk_images_cut(&images, a, 4, 0, 4, 4, error, sizeof error);
    assert(piece == 3 && images.sprites[piece].x == 4);
    assert(!kk_images_cut(&images, a, 5, 0, 4, 4, error, sizeof error));
    assert(!kk_images_cut(&images, 0, 0, 0, 1, 1, error, sizeof error));
    assert(!kk_images_cut(&images, 99, 0, 0, 1, 1, error, sizeof error));

    KkBatch batch = { 0 };
    kk_batch_begin(&batch);
    for (int i = 0; i < 1000; i++) {   // la imagen y su trozo van juntos
        assert(kk_batch_add(&batch, &images, i % 2 ? a : piece, (float)i, 0, 8, 4, 0, 0xFF0000, 0.5f));
    }
    assert(batch.count == 1000 && batch.run_count == 1);
    assert(batch.instances[0].color[0] == 128 && batch.instances[0].color[1] == 0 && batch.instances[0].color[3] == 128);
    assert(kk_batch_add(&batch, &images, b, 0, 0, 2, 2, 0, 0xFFFFFF, 1) && batch.run_count == 2);
    assert(batch.runs[1].first == 1000 && batch.runs[1].count == 1);
    // Lo que no se ve o no es un número no se manda.
    kk_batch_add(&batch, &images, b, 0, 0, 2, 2, 0, 0xFFFFFF, 0);
    kk_batch_add(&batch, &images, b, NAN, 0, 2, 2, 0, 0xFFFFFF, 1);
    assert(batch.count == 1001);
    assert(!kk_batch_add(&batch, &images, 99, 0, 0, 1, 1, 0, 0, 1));
    // La cámara: su punto queda en el origen, y el zoom agranda.
    batch.camera_x = 10;
    batch.zoom = 2;
    batch.origin_x = 400;
    kk_batch_add(&batch, &images, b, 15, 0, 2, 2, 0, 0xFFFFFF, 1);
    assert(batch.instances[1001].x == 410 && batch.instances[1001].half_width == 2);
    kk_batch_free(&batch);
    kk_images_free(&images);
}

int main(void) {
    timing();
    input();
    drawing();
    printf("karakuri core_test: ok\n");
    return 0;
}
