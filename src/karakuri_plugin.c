// Plugin `karakuri`: juegos 2D en una ventana de Trama.
//
//   !# import "karakuri"
//   var ship = karakuri.image("ship.png");
//   var x = 100;
//   karakuri.window(null, {
//       width: 800, height: 600,
//       update: dt => { if (karakuri.down("Right")) { x += 300 * dt; } },
//       draw: () => { karakuri.sprite(ship, x, 300); }
//   });
//
// La ventana la abre trama.window con una capa (trama_layer.h): el juego se
// pinta debajo y la vista (el marcador, los menús) encima. `update` va a
// pasos fijos (`rate` por segundo) y `draw`, una vez por frame.

#define _GNU_SOURCE   // dladdr
#include "karakuri.h"

#include "DataCore.h"
#include "VMInstruction.h"
#include "kintsugi_plugin_api.h"
#include "kintsugi_vm_api.h"
#include "plugin_autoload.h"
#include "trama_host.h"

#include <dlfcn.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

KFN_PLUGIN_NAME("karakuri");
KFN_PLUGIN_VERSION("0.1.0");
KFN_PLUGIN_DESC("2D games in a Trama window: sprites on the GPU, fixed-step logic and keyboard");

enum { DEFAULT_RATE = 120, MAX_SPRITES = 1000000 };

// Cómo se ajusta el mundo del juego (world) a la ventana.
typedef enum {
    FIT_CONTAIN,   // entero y centrado; sobra fondo por dos lados
    FIT_EXPAND,    // llena la ventana: el mundo crece por el lado que sobra
    FIT_NONE,      // una unidad del juego, una de la ventana
} Fit;

// La ventana abierta. Es de un hilo: cada VM tiene la suya.
typedef struct {
    struct VM *vm;
    KValue     update, draw;     // prestadas: viven en las opciones
    uint32_t   background;
    bool       open, drawing;
    KkPainter *painter;          // NULL sin GPU (pruebas con SDL_VIDEODRIVER=dummy)
    KkBatch    batch;
    KkInput    input;
    KkTiming   timing;
    int        width, height;            // la ventana
    Fit        fit;
    float      world_width, world_height;   // lo que pidió el juego (0: la ventana)
    float      view_width, view_height;     // lo que se ve, en unidades del juego
    float      scale, left, top;            // del juego a la ventana
    uint32_t   sprites, draw_calls;   // del último frame (se leen también al cerrar)
} Game;

static _Thread_local Game game;
// Las imágenes se cargan antes de abrir la ventana y valen para las siguientes.
static _Thread_local KkImages images;

// ---------------------------------------------------------------- argumentos

static bool outside_daemon(KContext *ctx, const char *function) {
    KvmInfo info;
    kvm_info(kctx_vm(ctx), &info);
    if (!info.in_daemon) return true;
    LOG_ERROR("karakuri.%s is not available to scripts installed in the daemon", function);
    return false;
}

static double number_or(KValue value, double fallback) {
    return kv_is_number(value) ? kv_to_number(value) : fallback;
}

static KValue number_value(double x) {
    return x == floor(x) && fabs(x) < 9007199254740992.0 ? kv_int((int64_t)x) : kv_double(x);
}

static void put(KValue dict, const char *key, double value) { dc_dict_put(dict, key, number_value(value)); }

// Un color: 0xRRGGBB como número o "#rrggbb".
static bool read_color(KValue value, uint32_t *rgb) {
    if (kv_is_number(value)) {
        double n = kv_to_number(value);
        if (!(n >= 0.0 && n <= 16777215.0)) return false;
        *rgb = (uint32_t)n;
        return true;
    }
    if (!dc_is_string(value)) return false;
    const char *text = dc_string_chars(value);
    if (text[0] != '#' || strlen(text) != 7 || strspn(text + 1, "0123456789abcdefABCDEF") != 6) return false;
    *rgb = (uint32_t)strtoul(text + 1, NULL, 16);
    return true;
}

static KValue option(KValue options, const char *name) {
    return dc_is_dict(options) ? dc_dict_get(options, name) : KV_NULL;
}

static bool is_smooth(KValue options) {
    KValue smooth = option(options, "smooth");
    return kv_is_null(smooth) || kv_is_true(smooth);
}

// ---------------------------------------------------------------- la capa

static bool layer_open(void *self, TramaGlProc proc, void *host, char *error, size_t error_size) {
    (void)self;
    if (proc) {
        game.painter = kk_painter_open(proc, host, error, error_size);
        return game.painter != NULL;
    }
    // Sin pantalla (pruebas) no hay nada que ver: el juego avanza sin pintar.
    const char *driver = getenv("SDL_VIDEODRIVER");
    if (driver && strcmp(driver, "dummy") == 0) return true;
    snprintf(error, error_size, "❌ karakuri.window: a game needs the GPU (OpenGL 3.3) and a desktop");
    return false;
}

static void call(KValue function, double argument) {
    KValue value = kv_double(argument);
    dc_release(vm_call(game.vm, function, &value, 1));
}

static void fit_world(int width, int height) {
    game.width = width;
    game.height = height;
    game.scale = 1.0f;
    game.left = game.top = 0.0f;
    game.view_width = (float)width;
    game.view_height = (float)height;
    if (game.fit == FIT_NONE || !(game.world_width > 0.0f) || width <= 0 || height <= 0) return;
    game.scale = fminf((float)width / game.world_width, (float)height / game.world_height);
    if (game.fit == FIT_EXPAND) {
        game.view_width = (float)width / game.scale;
        game.view_height = (float)height / game.scale;
        return;
    }
    game.view_width = game.world_width;
    game.view_height = game.world_height;
    game.left = ((float)width - game.world_width * game.scale) * 0.5f;
    game.top = ((float)height - game.world_height * game.scale) * 0.5f;
}

// Sin cámara: la esquina del mundo en la suya.
static void reset_camera(void) {
    game.batch.camera_x = game.batch.camera_y = 0.0f;
    game.batch.zoom = game.scale;
    game.batch.origin_x = game.left;
    game.batch.origin_y = game.top;
}

static void layer_frame(void *self, const TramaLayerFrame *frame) {
    (void)self;
    fit_world(frame->width, frame->height);
    game.input.mouse_x = ((float)frame->mouse_x - game.left) / game.scale;
    game.input.mouse_y = ((float)frame->mouse_y - game.top) / game.scale;
    game.input.mouse_down = frame->mouse_down;
    game.input.mouse_pressed |= frame->mouse_pressed;

    int steps = kk_timing_advance(&game.timing, frame->dt);
    bool updates = vm_is_callable(game.update);
    for (int i = 0; updates && i < steps && !kvm_exit_requested(game.vm, NULL); i++) {
        call(game.update, game.timing.step);
        kk_input_seen(&game.input);
    }
    kk_batch_begin(&game.batch);
    reset_camera();
    if (vm_is_callable(game.draw) && !kvm_exit_requested(game.vm, NULL)) {
        game.drawing = true;
        call(game.draw, kk_timing_blend(&game.timing));
        game.drawing = false;
    }
    game.sprites = game.batch.count;
    game.draw_calls = game.batch.run_count;
    if (!updates) kk_input_seen(&game.input);
}

static void layer_draw(void *self, const TramaLayerFrame *frame) {
    (void)self;
    if (game.painter) kk_painter_draw(game.painter, &images, &game.batch, frame, game.background);
}

static void layer_key(void *self, const char *name, bool down) {
    (void)self;
    kk_input_key(&game.input, name, down);
}

static void layer_close(void *self) {
    (void)self;
    kk_painter_close(game.painter, &images);
    game.painter = NULL;
}

static const TramaLayer LAYER = {
    .size = sizeof(TramaLayer),
    .open = layer_open,
    .frame = layer_frame,
    .draw = layer_draw,
    .key = layer_key,
    .close = layer_close,
};

// ---------------------------------------------------------------- la ventana

// La Trama que usa el programa: sus funciones y su tabla de llamadas. Está
// en el mismo archivo que trama.window, sea cual sea su nombre.
typedef struct {
    Fun window, element;
    const TramaHostApi *api;
} Trama;

static Fun module_function(KValue module, const char *name) {
    KValue function = dc_is_dict(module) ? dc_dict_get(module, name) : KV_NULL;
    return kv_is_null(function) ? NULL : dc_function_get(function);
}

static bool find_trama(struct VM *vm, Trama *trama) {
    plugin_autoload_module("trama");
    KValue module = kvm_root_get(vm, "trama");
    trama->window = module_function(module, "window");
    trama->element = module_function(module, "element");
    dc_release(module);
    Dl_info where;
    if (!trama->window || !trama->element || !dladdr((void *)trama->window, &where)) return false;
    void *library = dlopen(where.dli_fname, RTLD_NOW | RTLD_NOLOAD);
    TramaHostEntry entry = library ? (TramaHostEntry)dlsym(library, TRAMA_HOST_ENTRY) : NULL;
    trama->api = entry ? entry() : NULL;
    if (library) dlclose(library);   // solo la cuenta de más: la VM la tiene abierta
    return trama->api && trama->api->api_version == TRAMA_HOST_API_VERSION && TRAMA_HOST_HAS(trama->api, set_layer);
}

// Sin vista, una vacía.
static KValue empty_view(KContext *ctx, const Trama *trama) {
    KValue args = dc_array_new(3), tag = dc_string_new("column"), attributes = dc_tree_new(), children = dc_array_new(1);
    dc_array_push(args, tag);
    dc_array_push(args, attributes);
    dc_array_push(args, children);
    dc_release(tag);
    dc_release(attributes);
    dc_release(children);
    KValue view = trama->element(ctx, args, KV_NULL);
    dc_release(args);
    return view;
}

KFN_DESC(karakuri_window) {
    return "Opens a game window: window(view, options). The view (a Trama component, or null) is drawn over the game. "
           "Options: update (function(dt), called `rate` times per second: 120), draw (function(blend), once per "
           "frame; blend is 0..1, how close the next update is), background (\"#rrggbb\"), "
           "world ({width, height}: the size of the game in its own units; by default, the one of the window), fit "
           "(\"contain\": the whole world, centered; \"expand\": fills the window, see karakuri.view; \"none\"), vsync (false: as many "
           "frames as possible), max_fps, and the ones of trama.window: title, width, height, theme, fps, menu...";
}
KFN_FUN(karakuri_window) {
    (void)self;
    if (!outside_daemon(ctx, "window")) return KV_NULL;
    KValue view = kfn_arg(args, 0), options = kfn_arg(args, 1);
    if (game.open) {
        LOG_ERROR("karakuri.window: there is already a game window open");
        return KV_FALSE;
    }
    KValue update = option(options, "update"), draw = option(options, "draw");
    if ((!kv_is_null(update) && !vm_is_callable(update)) || (!kv_is_null(draw) && !vm_is_callable(draw))) {
        LOG_ERROR("karakuri.window: update and draw must be functions");
        return KV_FALSE;
    }
    double rate = number_or(option(options, "rate"), DEFAULT_RATE);
    if (!(rate >= 10.0 && rate <= 1000.0)) {
        LOG_ERROR("karakuri.window: rate must be between 10 and 1000 updates per second");
        return KV_FALSE;
    }
    uint32_t background = 0;
    KValue color = option(options, "background");
    if (!kv_is_null(color) && !read_color(color, &background)) {
        LOG_ERROR("karakuri.window: background must be a color like \"#101820\"");
        return KV_FALSE;
    }
    Fit fit = FIT_CONTAIN;
    KValue fit_name = option(options, "fit");
    if (!kv_is_null(fit_name)) {
        const char *name = dc_is_string(fit_name) ? dc_string_chars(fit_name) : "";
        if (strcmp(name, "expand") == 0) fit = FIT_EXPAND;
        else if (strcmp(name, "none") == 0) fit = FIT_NONE;
        else if (strcmp(name, "contain") != 0) {
            LOG_ERROR("karakuri.window: fit must be \"contain\", \"expand\" or \"none\"");
            return KV_FALSE;
        }
    }
    KValue world = option(options, "world");
    KValue sized = kv_is_null(world) ? options : world;
    double world_width = number_or(option(sized, "width"), 0.0), world_height = number_or(option(sized, "height"), 0.0);
    bool has_world = world_width >= 1.0 && world_height >= 1.0;
    if (!kv_is_null(world) && !has_world) {
        LOG_ERROR("karakuri.window: world must be {width, height}");
        return KV_FALSE;
    }
    Trama trama;
    if (!find_trama(kctx_vm(ctx), &trama)) {
        LOG_ERROR("karakuri.window: this Trama cannot show games (it has no set_layer)");
        return KV_FALSE;
    }

    KkBatch batch = game.batch;   // se aprovecha la memoria de la ventana anterior
    game = (Game){ .vm = kctx_vm(ctx), .update = update, .draw = draw, .background = background, .open = true,
                   .batch = batch, .fit = fit };
    if (has_world) {
        game.world_width = (float)world_width;
        game.world_height = (float)world_height;
        fit_world((int)world_width, (int)world_height);   // hasta el primer frame
    }
    kk_timing_start(&game.timing, rate);
    kk_batch_begin(&game.batch);

    KValue own_view = kv_is_null(view) ? empty_view(ctx, &trama) : KV_NULL;
    KValue window_args = dc_array_new(2);
    dc_array_push(window_args, kv_is_null(view) ? own_view : view);
    if (dc_is_dict(options)) dc_array_push(window_args, options);
    trama.api->set_layer(&LAYER);
    KValue result = trama.window(ctx, window_args, KV_NULL);
    trama.api->set_layer(NULL);
    dc_release(window_args);
    dc_release(own_view);
    game.open = false;
    game.update = game.draw = KV_NULL;
    kk_batch_free(&game.batch);
    return result;
}

// ---------------------------------------------------------------- imágenes

static KValue sprite_or_error(uint32_t sprite, const char *function, const char *error) {
    if (sprite) return kv_int(sprite);
    LOG_ERROR("karakuri.%s: %s", function, error);
    return KV_NULL;
}

KFN_DESC(karakuri_image) {
    return "Loads a PNG or JPEG (path relative to the script) and returns its sprite. "
           "{smooth: false} keeps the pixels sharp when it is enlarged (pixel art)";
}
KFN_FUN(karakuri_image) {
    (void)self;
    if (!outside_daemon(ctx, "image")) return KV_NULL;
    const char *path = kfn_text(args, 0);
    if (!path) return sprite_or_error(0, "image", "give the path of a PNG or JPEG");
    char full[PATH_MAX];
    const char *script = kvm_script_path(kctx_vm(ctx)), *slash = script ? strrchr(script, '/') : NULL;
    if (path[0] != '/' && slash) {
        int n = snprintf(full, sizeof full, "%.*s/%s", (int)(slash - script), script, path);
        if (n > 0 && (size_t)n < sizeof full) path = full;
    }
    char error[PATH_MAX + 128] = { 0 };
    return sprite_or_error(kk_images_load(&images, path, is_smooth(kfn_arg(args, 1)), error, sizeof error), "image",
                           error);
}

KFN_DESC(karakuri_pixels) {
    return "A sprite drawn with text: pixels([\".xx.\", \"xxxx\"], {x: \"#ffcc00\"}). Each character is a pixel with "
           "its color; the ones without a color are transparent";
}
KFN_FUN(karakuri_pixels) {
    (void)ctx;
    (void)self;
    KValue rows = kfn_arg(args, 0), palette = kfn_arg(args, 1);
    uint32_t height = dc_is_array(rows) ? dc_array_len(rows) : 0;
    size_t width = 0;
    for (uint32_t y = 0; y < height; y++) {
        KValue row = dc_array_get(rows, y);
        size_t length = dc_is_string(row) ? strlen(dc_string_chars(row)) : 0;
        if (length > width) width = length;
    }
    if (!width || width > 4096 || height > 4096 || !dc_is_dict(palette)) {
        return sprite_or_error(0, "pixels", "give a list of texts and an object with the color of each character");
    }
    uint8_t *pixels = calloc(width * height, 4);
    if (!pixels) return sprite_or_error(0, "pixels", "out of memory");
    for (uint32_t y = 0; y < height; y++) {
        KValue row = dc_array_get(rows, y);
        const char *text = dc_is_string(row) ? dc_string_chars(row) : "";
        for (size_t x = 0; text[x]; x++) {
            char key[2] = { text[x], '\0' };
            KValue color = dc_dict_get(palette, key);
            uint32_t rgb;
            if (kv_is_null(color)) continue;
            if (!read_color(color, &rgb)) {
                free(pixels);
                return sprite_or_error(0, "pixels", "a color must be like \"#ffcc00\"");
            }
            uint8_t *p = pixels + (y * width + x) * 4;
            p[0] = (uint8_t)(rgb >> 16);
            p[1] = (uint8_t)(rgb >> 8);
            p[2] = (uint8_t)rgb;
            p[3] = 255;
        }
    }
    char error[128] = { 0 };
    return sprite_or_error(kk_images_add(&images, pixels, (int)width, (int)height, false, error, sizeof error),
                           "pixels", error);
}

KFN_DESC(karakuri_cut) { return "A piece of a sprite as another sprite: cut(sprite, x, y, width, height), in pixels"; }
KFN_FUN(karakuri_cut) {
    (void)ctx;
    (void)self;
    int at[5];
    for (uint32_t i = 0; i < 5; i++) {
        double n = number_or(kfn_arg(args, i), -1.0);
        at[i] = n >= 0.0 && n <= INT_MAX ? (int)n : 0;
        if (n < 0.0) return sprite_or_error(0, "cut", "use cut(sprite, x, y, width, height)");
    }
    char error[128] = { 0 };
    return sprite_or_error(kk_images_cut(&images, (uint32_t)at[0], at[1], at[2], at[3], at[4], error, sizeof error),
                           "cut", error);
}

KFN_DESC(karakuri_size) { return "The size of a sprite in pixels: {width, height}, or null"; }
KFN_FUN(karakuri_size) {
    (void)ctx;
    (void)self;
    double id = number_or(kfn_arg(args, 0), 0.0);
    if (!(id >= 1.0 && id < images.sprite_count)) return KV_NULL;
    const KkSprite *sprite = &images.sprites[(uint32_t)id];
    KValue size = dc_tree_new();
    put(size, "width", sprite->width);
    put(size, "height", sprite->height);
    return size;
}

// ---------------------------------------------------------------- dibujar

static bool can_draw(const char *function) {
    if (game.drawing) return true;
    LOG_ERROR("karakuri.%s: only inside the draw function of karakuri.window", function);
    return false;
}

static const KkSprite *sprite_arg(KValue value, uint32_t *id, const char *function) {
    double n = number_or(value, 0.0);
    if (n >= 1.0 && n < images.sprite_count) {
        *id = (uint32_t)n;
        return &images.sprites[*id];
    }
    LOG_ERROR("karakuri.%s: the first argument must be a sprite (karakuri.image, pixels or cut)", function);
    return NULL;
}

static uint32_t color_arg(KValue value) {
    uint32_t rgb = 0xFFFFFF;
    read_color(value, &rgb);
    return rgb;
}

KFN_DESC(karakuri_sprite) {
    return "Draws a sprite with its center in x, y: sprite(id, x, y, angle = 0 (radians), scale = 1, opacity = 1, "
           "tint = \"#ffffff\")";
}
KFN_FUN(karakuri_sprite) {
    (void)ctx;
    (void)self;
    uint32_t id;
    const KkSprite *sprite;
    if (!can_draw("sprite") || !(sprite = sprite_arg(kfn_arg(args, 0), &id, "sprite"))) return KV_NULL;
    float scale = (float)number_or(kfn_arg(args, 4), 1.0);
    if (game.batch.count < MAX_SPRITES) {
        kk_batch_add(&game.batch, &images, id, (float)number_or(kfn_arg(args, 1), 0.0),
                     (float)number_or(kfn_arg(args, 2), 0.0), (float)sprite->width * scale,
                     (float)sprite->height * scale, (float)number_or(kfn_arg(args, 3), 0.0),
                     color_arg(kfn_arg(args, 6)), (float)number_or(kfn_arg(args, 5), 1.0));
    }
    return KV_NULL;
}

// Un valor por sprite: una lista, o el mismo número para todos.
typedef struct {
    KValue list;
    double same;
} Column;

static Column column(KValue value, double fallback) {
    return (Column){ .list = dc_is_array(value) ? value : KV_NULL, .same = number_or(value, fallback) };
}

static float column_at(const Column *c, uint32_t i) {
    return (float)(kv_is_null(c->list) ? c->same : number_or(dc_array_get(c->list, i), c->same));
}

KFN_DESC(karakuri_sprites) {
    return "Draws many copies of a sprite in one call: sprites(id, xs, ys, angles = 0, scales = 1, opacities = 1). "
           "xs and ys are lists; the others, a list or one number for all";
}
KFN_FUN(karakuri_sprites) {
    (void)ctx;
    (void)self;
    uint32_t id;
    const KkSprite *sprite;
    if (!can_draw("sprites") || !(sprite = sprite_arg(kfn_arg(args, 0), &id, "sprites"))) return KV_NULL;
    Column columns[5];
    uint32_t count = UINT32_MAX;
    for (uint32_t i = 0; i < 5; i++) {
        columns[i] = column(kfn_arg(args, i + 1), i < 3 ? 0.0 : 1.0);
        if (kv_is_null(columns[i].list)) continue;
        uint32_t length = dc_array_len(columns[i].list);
        if (length < count) count = length;   // la lista más corta manda
    }
    if (kv_is_null(columns[0].list) || kv_is_null(columns[1].list)) {
        LOG_ERROR("karakuri.sprites: xs and ys must be lists of numbers");
        return KV_NULL;
    }
    if (count > MAX_SPRITES - game.batch.count) count = MAX_SPRITES - game.batch.count;
    for (uint32_t i = 0; i < count; i++) {
        float scale = column_at(&columns[3], i);
        if (!kk_batch_add(&game.batch, &images, id, column_at(&columns[0], i), column_at(&columns[1], i),
                          (float)sprite->width * scale, (float)sprite->height * scale, column_at(&columns[2], i),
                          0xFFFFFF, column_at(&columns[4], i))) break;
    }
    return KV_NULL;
}

KFN_DESC(karakuri_rect) {
    return "Draws a rectangle from its top left corner: rect(x, y, width, height, color = \"#ffffff\", opacity = 1)";
}
KFN_FUN(karakuri_rect) {
    (void)ctx;
    (void)self;
    if (!can_draw("rect") || !kk_images_ready(&images) || game.batch.count >= MAX_SPRITES) return KV_NULL;
    float x = (float)number_or(kfn_arg(args, 0), 0.0), y = (float)number_or(kfn_arg(args, 1), 0.0);
    float width = (float)number_or(kfn_arg(args, 2), 0.0), height = (float)number_or(kfn_arg(args, 3), 0.0);
    kk_batch_add(&game.batch, &images, 0, x + width * 0.5f, y + height * 0.5f, width, height, 0.0f,
                 color_arg(kfn_arg(args, 4)), (float)number_or(kfn_arg(args, 5), 1.0));
    return KV_NULL;
}

KFN_DESC(karakuri_circle) {
    return "Draws a circle: circle(x, y, radius, color = \"#ffffff\", opacity = 1)";
}
KFN_FUN(karakuri_circle) {
    (void)ctx;
    (void)self;
    uint32_t circle;
    if (!can_draw("circle") || game.batch.count >= MAX_SPRITES || !(circle = kk_images_circle(&images))) return KV_NULL;
    float size = (float)number_or(kfn_arg(args, 2), 0.0) * 2.0f;
    kk_batch_add(&game.batch, &images, circle, (float)number_or(kfn_arg(args, 0), 0.0),
                 (float)number_or(kfn_arg(args, 1), 0.0), size, size, 0.0f, color_arg(kfn_arg(args, 3)),
                 (float)number_or(kfn_arg(args, 4), 1.0));
    return KV_NULL;
}

KFN_DESC(karakuri_line) {
    return "Draws a line: line(x1, y1, x2, y2, width = 1, color = \"#ffffff\", opacity = 1)";
}
KFN_FUN(karakuri_line) {
    (void)ctx;
    (void)self;
    if (!can_draw("line") || !kk_images_ready(&images) || game.batch.count >= MAX_SPRITES) return KV_NULL;
    float x1 = (float)number_or(kfn_arg(args, 0), 0.0), y1 = (float)number_or(kfn_arg(args, 1), 0.0);
    float x2 = (float)number_or(kfn_arg(args, 2), 0.0), y2 = (float)number_or(kfn_arg(args, 3), 0.0);
    kk_batch_add(&game.batch, &images, 0, (x1 + x2) * 0.5f, (y1 + y2) * 0.5f, hypotf(x2 - x1, y2 - y1),
                 (float)number_or(kfn_arg(args, 4), 1.0), atan2f(y2 - y1, x2 - x1), color_arg(kfn_arg(args, 5)),
                 (float)number_or(kfn_arg(args, 6), 1.0));
    return KV_NULL;
}

KFN_DESC(karakuri_camera) {
    return "What is drawn next is seen from here: camera(x, y, zoom = 1) puts x, y in the center of the window; "
           "camera() goes back to the coordinates of the world";
}
KFN_FUN(karakuri_camera) {
    (void)ctx;
    (void)self;
    if (!can_draw("camera")) return KV_NULL;
    reset_camera();
    if (!kv_is_number(kfn_arg(args, 0))) return KV_NULL;
    KkBatch *batch = &game.batch;
    batch->camera_x = (float)number_or(kfn_arg(args, 0), 0.0);
    batch->camera_y = (float)number_or(kfn_arg(args, 1), 0.0);
    batch->zoom = (float)number_or(kfn_arg(args, 2), 1.0) * game.scale;
    batch->origin_x += game.view_width * game.scale * 0.5f;
    batch->origin_y += game.view_height * game.scale * 0.5f;
    return KV_NULL;
}

KFN_DESC(karakuri_view) {
    return "The part of the world that is seen, in its units: {width, height}. With fit: \"expand\" it changes with "
           "the window";
}
KFN_FUN(karakuri_view) {
    (void)ctx;
    (void)args;
    (void)self;
    KValue view = dc_tree_new();
    put(view, "width", game.view_width);
    put(view, "height", game.view_height);
    return view;
}

// ---------------------------------------------------------------- entrada

static const struct KkKey *key_arg(KValue args) {
    const char *name = kfn_text(args, 0);
    return name ? kk_input_find(&game.input, name) : NULL;
}

KFN_DESC(karakuri_down) { return "true while the key is held: down(\"Left\"), down(\"Space\"), down(\"A\")"; }
KFN_FUN(karakuri_down) {
    (void)ctx;
    (void)self;
    const struct KkKey *key = key_arg(args);
    return kv_bool(key && key->down);
}

KFN_DESC(karakuri_pressed) { return "true in the first update after the key was pressed: pressed(\"Space\")"; }
KFN_FUN(karakuri_pressed) {
    (void)ctx;
    (void)self;
    const struct KkKey *key = key_arg(args);
    return kv_bool(key && key->pressed);
}

KFN_DESC(karakuri_released) { return "true in the first update after the key was released: released(\"Space\")"; }
KFN_FUN(karakuri_released) {
    (void)ctx;
    (void)self;
    const struct KkKey *key = key_arg(args);
    return kv_bool(key && key->released);
}

KFN_DESC(karakuri_mouse) {
    return "The mouse in the coordinates of the world: {x, y, down, pressed} (left button; pressed: in the first update after)";
}
KFN_FUN(karakuri_mouse) {
    (void)ctx;
    (void)args;
    (void)self;
    KValue mouse = dc_tree_new();
    put(mouse, "x", game.input.mouse_x);
    put(mouse, "y", game.input.mouse_y);
    dc_dict_put(mouse, "down", kv_bool(game.input.mouse_down));
    dc_dict_put(mouse, "pressed", kv_bool(game.input.mouse_pressed));
    return mouse;
}

KFN_DESC(karakuri_stats) {
    return "Speed of the game (last 1024 frames): {fps, frame_ms (average), slow_ms (1% of the frames take longer), "
           "worst_ms, frames, updates, sprites, draw_calls, width, height}";
}
KFN_FUN(karakuri_stats) {
    (void)ctx;
    (void)args;
    (void)self;
    KkSummary summary = kk_timing_summary(&game.timing);
    KValue stats = dc_tree_new();
    put(stats, "fps", summary.fps);
    put(stats, "frame_ms", summary.average_ms);
    put(stats, "slow_ms", summary.slow_ms);
    put(stats, "worst_ms", summary.worst_ms);
    put(stats, "frames", (double)game.timing.frames);
    put(stats, "updates", (double)game.timing.steps);
    put(stats, "sprites", game.sprites);
    put(stats, "draw_calls", game.draw_calls);
    put(stats, "width", game.width);
    put(stats, "height", game.height);
    return stats;
}
