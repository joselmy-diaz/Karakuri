// Pasos fijos: la lógica avanza siempre lo mismo (1/120 s, por ejemplo) y el
// dibujo va a lo que dé la pantalla. Así un juego corre igual a 60 y a 240 Hz.

#include "karakuri.h"

#include <stdlib.h>
#include <string.h>

void kk_timing_start(KkTiming *timing, double steps_per_second) {
    memset(timing, 0, sizeof *timing);
    timing->step = 1.0 / steps_per_second;
    const char *fixed = getenv("KARAKURI_FRAME_TIME");
    double seconds = fixed ? strtod(fixed, NULL) : 0.0;
    if (seconds > 0.0 && seconds <= 1.0) timing->fixed_frame = seconds;
}

int kk_timing_advance(KkTiming *timing, double dt) {
    timing->frames++;
    if (dt > 0.0) {
        timing->times[timing->time_next] = (float)(dt * 1000.0);
        timing->time_next = (timing->time_next + 1) % KK_TIMES;
        if (timing->time_count < KK_TIMES) timing->time_count++;
    }
    timing->pending += timing->fixed_frame > 0.0 ? timing->fixed_frame : dt;
    // El margen: diez veces 0.1 no llega a 1 por el redondeo.
    int steps = (int)(timing->pending / timing->step + 1e-6);
    if (steps > KK_MAX_STEPS) {
        // La ventana estuvo parada o el juego no da más de sí: se pierde ese
        // tiempo (va más lento) en vez de acumular pasos que no se alcanzan.
        steps = KK_MAX_STEPS;
        timing->pending = 0.0;
    } else {
        timing->pending -= steps * timing->step;
        if (timing->pending < 0.0) timing->pending = 0.0;
    }
    timing->steps += (uint64_t)steps;
    return steps;
}

double kk_timing_blend(const KkTiming *timing) {
    double blend = timing->pending / timing->step;
    return blend < 1.0 ? blend : 1.0;
}

static int compare_times(const void *a, const void *b) {
    float x = *(const float *)a, y = *(const float *)b;
    return (x > y) - (x < y);
}

KkSummary kk_timing_summary(const KkTiming *timing) {
    KkSummary summary = { 0 };
    uint32_t count = timing->time_count;
    if (!count) return summary;
    float sorted[KK_TIMES];
    memcpy(sorted, timing->times, count * sizeof *sorted);
    qsort(sorted, count, sizeof *sorted, compare_times);
    double total = 0.0;
    for (uint32_t i = 0; i < count; i++) total += sorted[i];
    summary.average_ms = total / count;
    summary.fps = total > 0.0 ? 1000.0 * count / total : 0.0;
    summary.slow_ms = sorted[(uint32_t)((count - 1) * 0.99)];
    summary.worst_ms = sorted[count - 1];
    return summary;
}
