// Teclas por su nombre (el de SDL: "Left", "Space", "A"), sin distinguir
// mayúsculas. Una pulsación más corta que un paso también se ve: `pressed`
// se queda hasta que un paso la lee.

#include "karakuri.h"

#include <stdio.h>
#include <strings.h>

const struct KkKey *kk_input_find(const KkInput *input, const char *name) {
    for (int i = 0; i < KK_KEYS; i++) {
        if (input->keys[i].name[0] && strcasecmp(input->keys[i].name, name) == 0) return &input->keys[i];
    }
    return NULL;
}

void kk_input_key(KkInput *input, const char *name, bool down) {
    if (!name || !*name) return;
    struct KkKey *key = (struct KkKey *)kk_input_find(input, name);
    for (int i = 0; !key && i < KK_KEYS; i++) {
        if (input->keys[i].name[0]) continue;
        key = &input->keys[i];
        snprintf(key->name, sizeof key->name, "%s", name);
    }
    if (!key) return;   // 64 teclas a la vez
    if (down && !key->down) key->pressed = true;
    if (!down && key->down) key->released = true;
    key->down = down;
}

void kk_input_seen(KkInput *input) {
    input->mouse_pressed = false;
    for (int i = 0; i < KK_KEYS; i++) {
        struct KkKey *key = &input->keys[i];
        key->pressed = key->released = false;
        if (!key->down) key->name[0] = '\0';
    }
}
