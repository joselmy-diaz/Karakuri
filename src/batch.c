// Un frame es una lista de sprites que se sube de una vez; los seguidos de
// la misma imagen se pintan con una sola llamada (instancias): miles de
// sprites cuestan casi lo mismo que uno.

#include "karakuri.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

// ---------------------------------------------------------------- la lista

void kk_batch_begin(KkBatch *batch) {
    batch->count = 0;
    batch->run_count = 0;
    batch->camera_x = batch->camera_y = batch->origin_x = batch->origin_y = 0.0f;
    batch->zoom = 1.0f;
}

// Hace sitio para uno más, doblando.
static bool grow(void **items, uint32_t *capacity, uint32_t count, size_t size) {
    if (count < *capacity) return true;
    uint32_t wanted = *capacity ? *capacity * 2 : 256;
    void *grown = realloc(*items, wanted * size);
    if (!grown) return false;
    *items = grown;
    *capacity = wanted;
    return true;
}

static uint8_t channel(float value) {
    return value <= 0.0f ? 0 : value >= 255.0f ? 255 : (uint8_t)(value + 0.5f);
}

bool kk_batch_add(KkBatch *batch, const KkImages *images, uint32_t sprite, float x, float y, float width,
                  float height, float angle, uint32_t rgb, float opacity) {
    if (sprite >= images->sprite_count) return false;
    if (!(opacity > 0.0f) || !isfinite(x + y + width + height + angle)) return true;   // no se ve
    if (opacity > 1.0f) opacity = 1.0f;
    const KkSprite *from = &images->sprites[sprite];
    KkRun *run = batch->run_count ? &batch->runs[batch->run_count - 1] : NULL;
    if (!run || run->image != from->image) {
        if (!grow((void **)&batch->runs, &batch->run_capacity, batch->run_count, sizeof *batch->runs)) return false;
        run = &batch->runs[batch->run_count++];
        *run = (KkRun){ .image = from->image, .first = batch->count };
    }
    if (!grow((void **)&batch->instances, &batch->capacity, batch->count, sizeof *batch->instances)) return false;
    batch->instances[batch->count++] = (KkInstance){
        .x = (x - batch->camera_x) * batch->zoom + batch->origin_x,
        .y = (y - batch->camera_y) * batch->zoom + batch->origin_y,
        .half_width = width * 0.5f * batch->zoom,
        .half_height = height * 0.5f * batch->zoom,
        .angle = angle,
        .left = (uint16_t)from->x,
        .top = (uint16_t)from->y,
        .right = (uint16_t)(from->x + from->width),
        .bottom = (uint16_t)(from->y + from->height),
        .color = { channel((float)(rgb >> 16 & 255) * opacity), channel((float)(rgb >> 8 & 255) * opacity),
                   channel((float)(rgb & 255) * opacity), channel(255.0f * opacity) },
    };
    run->count++;
    return true;
}

void kk_batch_free(KkBatch *batch) {
    free(batch->instances);
    free(batch->runs);
    *batch = (KkBatch){ 0 };
}

// ---------------------------------------------------------------- OpenGL

enum {
    GL_TRIANGLE_STRIP = 0x0005, GL_BLEND = 0x0BE2, GL_ONE = 1, GL_ONE_MINUS_SRC_ALPHA = 0x0303,
    GL_TEXTURE_2D = 0x0DE1, GL_TEXTURE0 = 0x84C0, GL_RGBA = 0x1908, GL_RGBA8 = 0x8058, GL_UNSIGNED_BYTE = 0x1401,
    GL_UNSIGNED_SHORT = 0x1403, GL_FLOAT = 0x1406, GL_TEXTURE_MIN_FILTER = 0x2801, GL_TEXTURE_MAG_FILTER = 0x2800,
    GL_TEXTURE_WRAP_S = 0x2802, GL_TEXTURE_WRAP_T = 0x2803, GL_NEAREST = 0x2600, GL_LINEAR = 0x2601,
    GL_CLAMP_TO_EDGE = 0x812F, GL_VERTEX_SHADER = 0x8B31, GL_FRAGMENT_SHADER = 0x8B30, GL_LINK_STATUS = 0x8B82,
    GL_ARRAY_BUFFER = 0x8892, GL_STREAM_DRAW = 0x88E0, GL_COLOR_BUFFER_BIT = 0x4000,
};

#define GL_FUNCTIONS(X) \
    X(void, ActiveTexture, (unsigned)) \
    X(void, AttachShader, (unsigned, unsigned)) \
    X(void, BindBuffer, (unsigned, unsigned)) \
    X(void, BindTexture, (unsigned, unsigned)) \
    X(void, BindVertexArray, (unsigned)) \
    X(void, BlendFunc, (unsigned, unsigned)) \
    X(void, BufferData, (unsigned, ptrdiff_t, const void *, unsigned)) \
    X(void, Clear, (unsigned)) \
    X(void, ClearColor, (float, float, float, float)) \
    X(void, CompileShader, (unsigned)) \
    X(unsigned, CreateProgram, (void)) \
    X(unsigned, CreateShader, (unsigned)) \
    X(void, DeleteBuffers, (int, const unsigned *)) \
    X(void, DeleteProgram, (unsigned)) \
    X(void, DeleteShader, (unsigned)) \
    X(void, DeleteTextures, (int, const unsigned *)) \
    X(void, DeleteVertexArrays, (int, const unsigned *)) \
    X(void, DrawArraysInstanced, (unsigned, int, int, int)) \
    X(void, Enable, (unsigned)) \
    X(void, EnableVertexAttribArray, (unsigned)) \
    X(void, GenBuffers, (int, unsigned *)) \
    X(void, GenTextures, (int, unsigned *)) \
    X(void, GenVertexArrays, (int, unsigned *)) \
    X(int, GetUniformLocation, (unsigned, const char *)) \
    X(void, GetProgramiv, (unsigned, unsigned, int *)) \
    X(void, LinkProgram, (unsigned)) \
    X(void, ShaderSource, (unsigned, int, const char *const *, const int *)) \
    X(void, TexImage2D, (unsigned, int, int, int, int, int, unsigned, unsigned, const void *)) \
    X(void, TexParameteri, (unsigned, unsigned, int)) \
    X(void, Uniform2f, (int, float, float)) \
    X(void, UseProgram, (unsigned)) \
    X(void, VertexAttribDivisor, (unsigned, unsigned)) \
    X(void, VertexAttribPointer, (unsigned, int, unsigned, unsigned char, int, const void *))

struct KkPainter {
#define X(result, name, arguments) result (*name) arguments;
    GL_FUNCTIONS(X)
#undef X
    unsigned program, vertex_array, buffer;
    int      window_size, image_size;
};

static const char VERTEX_SHADER[] =
    "#version 330 core\n"
    "layout(location = 0) in vec4 place;\n"      // centro y media anchura y altura
    "layout(location = 1) in float angle;\n"
    "layout(location = 2) in vec4 region;\n"     // en píxeles de la imagen
    "layout(location = 3) in vec4 tint;\n"
    "uniform vec2 window_size;\n"
    "uniform vec2 image_size;\n"
    "out vec2 at;\n"
    "out vec4 color;\n"
    "void main() {\n"
    "    vec2 corner = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1));\n"
    "    vec2 offset = (corner * 2.0 - 1.0) * place.zw;\n"
    "    float c = cos(angle), s = sin(angle);\n"
    "    vec2 position = place.xy + vec2(offset.x * c - offset.y * s, offset.x * s + offset.y * c);\n"
    "    vec2 clip = position / window_size * 2.0 - 1.0;\n"
    "    gl_Position = vec4(clip.x, -clip.y, 0.0, 1.0);\n"
    "    at = mix(region.xy, region.zw, corner) / image_size;\n"
    "    color = tint;\n"
    "}\n";
static const char FRAGMENT_SHADER[] =
    "#version 330 core\n"
    "in vec2 at;\n"
    "in vec4 color;\n"
    "uniform sampler2D image;\n"
    "out vec4 result;\n"
    "void main() { result = texture(image, at) * color; }\n";

static unsigned compile(KkPainter *gl, unsigned kind, const char *source) {
    unsigned shader = gl->CreateShader(kind);
    gl->ShaderSource(shader, 1, &source, NULL);
    gl->CompileShader(shader);
    return shader;
}

KkPainter *kk_painter_open(TramaGlProc proc, void *host, char *error, size_t error_size) {
    KkPainter *gl = calloc(1, sizeof *gl);
    if (!gl) {
        snprintf(error, error_size, "out of memory");
        return NULL;
    }
#define X(result, name, arguments) \
    gl->name = (result (*) arguments)proc(host, "gl" #name); \
    if (!gl->name) { \
        snprintf(error, error_size, "OpenGL has no gl" #name); \
        free(gl); \
        return NULL; \
    }
    GL_FUNCTIONS(X)
#undef X
    unsigned vertex = compile(gl, GL_VERTEX_SHADER, VERTEX_SHADER);
    unsigned fragment = compile(gl, GL_FRAGMENT_SHADER, FRAGMENT_SHADER);
    gl->program = gl->CreateProgram();
    gl->AttachShader(gl->program, vertex);
    gl->AttachShader(gl->program, fragment);
    gl->LinkProgram(gl->program);
    gl->DeleteShader(vertex);
    gl->DeleteShader(fragment);
    int linked = 0;
    gl->GetProgramiv(gl->program, GL_LINK_STATUS, &linked);
    if (!linked) {
        snprintf(error, error_size, "OpenGL could not build the sprite shader");
        gl->DeleteProgram(gl->program);
        free(gl);
        return NULL;
    }
    gl->window_size = gl->GetUniformLocation(gl->program, "window_size");
    gl->image_size = gl->GetUniformLocation(gl->program, "image_size");
    gl->GenVertexArrays(1, &gl->vertex_array);
    gl->GenBuffers(1, &gl->buffer);
    gl->BindVertexArray(gl->vertex_array);
    for (unsigned i = 0; i < 4; i++) {
        gl->EnableVertexAttribArray(i);
        gl->VertexAttribDivisor(i, 1);   // un valor por sprite, no por esquina
    }
    gl->BindVertexArray(0);
    return gl;
}

static void bind_image(KkPainter *gl, KkImage *image) {
    if (image->texture) {
        gl->BindTexture(GL_TEXTURE_2D, image->texture);
        return;
    }
    gl->GenTextures(1, &image->texture);
    gl->BindTexture(GL_TEXTURE_2D, image->texture);
    int filter = image->smooth ? GL_LINEAR : GL_NEAREST;
    gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl->TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, image->width, image->height, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                   image->pixels);
}

// Los atributos a partir del sprite `first` (OpenGL 3.3 no tiene baseInstance).
static void point_at(KkPainter *gl, uint32_t first) {
    size_t base = (size_t)first * sizeof(KkInstance);
#define AT(field) (const void *)(base + offsetof(KkInstance, field))
    gl->VertexAttribPointer(0, 4, GL_FLOAT, 0, sizeof(KkInstance), AT(x));
    gl->VertexAttribPointer(1, 1, GL_FLOAT, 0, sizeof(KkInstance), AT(angle));
    gl->VertexAttribPointer(2, 4, GL_UNSIGNED_SHORT, 0, sizeof(KkInstance), AT(left));
    gl->VertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, 1, sizeof(KkInstance), AT(color));
#undef AT
}

void kk_painter_draw(KkPainter *gl, KkImages *images, const KkBatch *batch, const TramaLayerFrame *frame,
                     uint32_t background) {
    gl->ClearColor((float)(background >> 16 & 255) / 255.0f, (float)(background >> 8 & 255) / 255.0f,
                   (float)(background & 255) / 255.0f, 1.0f);
    gl->Clear(GL_COLOR_BUFFER_BIT);
    if (!batch->count) return;
    gl->Enable(GL_BLEND);
    gl->BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    gl->UseProgram(gl->program);
    gl->Uniform2f(gl->window_size, (float)frame->width, (float)frame->height);
    gl->BindVertexArray(gl->vertex_array);
    gl->BindBuffer(GL_ARRAY_BUFFER, gl->buffer);
    // Un búfer nuevo cada vez: así no se espera a que la GPU suelte el anterior.
    gl->BufferData(GL_ARRAY_BUFFER, (ptrdiff_t)(batch->count * sizeof(KkInstance)), batch->instances,
                   GL_STREAM_DRAW);
    gl->ActiveTexture(GL_TEXTURE0);
    for (uint32_t i = 0; i < batch->run_count; i++) {
        const KkRun *run = &batch->runs[i];
        KkImage *image = &images->images[run->image];
        bind_image(gl, image);
        gl->Uniform2f(gl->image_size, (float)image->width, (float)image->height);
        point_at(gl, run->first);
        gl->DrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (int)run->count);
    }
}

void kk_painter_close(KkPainter *gl, KkImages *images) {
    if (!gl) return;
    for (uint32_t i = 0; i < images->image_count; i++) {
        if (images->images[i].texture) gl->DeleteTextures(1, &images->images[i].texture);
        images->images[i].texture = 0;
    }
    gl->DeleteBuffers(1, &gl->buffer);
    gl->DeleteVertexArrays(1, &gl->vertex_array);
    gl->DeleteProgram(gl->program);
    free(gl);
}
