#include "viet_telex_core.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t decode_utf8(const char *s, uint32_t *out, size_t max_out) {
    size_t n = 0;
    const unsigned char *p = (const unsigned char *)s;
    while (*p && n < max_out) {
        uint32_t cp = 0;
        if (*p < 0x80u) {
            cp = *p++;
        } else if ((*p & 0xE0u) == 0xC0u) {
            cp = (uint32_t)(*p++ & 0x1Fu) << 6;
            if ((*p & 0xC0u) == 0x80u) cp |= (uint32_t)(*p++ & 0x3Fu);
        } else if ((*p & 0xF0u) == 0xE0u) {
            cp = (uint32_t)(*p++ & 0x0Fu) << 12;
            if ((*p & 0xC0u) == 0x80u) cp |= (uint32_t)(*p++ & 0x3Fu) << 6;
            if ((*p & 0xC0u) == 0x80u) cp |= (uint32_t)(*p++ & 0x3Fu);
        } else {
            cp = (uint32_t)(*p++ & 0x07u) << 18;
            if ((*p & 0xC0u) == 0x80u) cp |= (uint32_t)(*p++ & 0x3Fu) << 12;
            if ((*p & 0xC0u) == 0x80u) cp |= (uint32_t)(*p++ & 0x3Fu) << 6;
            if ((*p & 0xC0u) == 0x80u) cp |= (uint32_t)(*p++ & 0x3Fu);
        }
        out[n++] = cp;
    }
    return n;
}

static void print_utf32(const uint32_t *cp, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        uint32_t c = cp[i];
        if (c <= 0x7Fu) {
            putchar((int)c);
        } else if (c <= 0x7FFu) {
            putchar((int)(0xC0u | (c >> 6)));
            putchar((int)(0x80u | (c & 0x3Fu)));
        } else if (c <= 0xFFFFu) {
            putchar((int)(0xE0u | (c >> 12)));
            putchar((int)(0x80u | ((c >> 6) & 0x3Fu)));
            putchar((int)(0x80u | (c & 0x3Fu)));
        } else {
            putchar((int)(0xF0u | (c >> 18)));
            putchar((int)(0x80u | ((c >> 12) & 0x3Fu)));
            putchar((int)(0x80u | ((c >> 6) & 0x3Fu)));
            putchar((int)(0x80u | (c & 0x3Fu)));
        }
    }
}

int main(int argc, char **argv) {
    vt_config_t cfg;
    vt_engine_get_default_config(&cfg);
    bool trace = false;
    const char *input = NULL;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--smart-w") == 0) {
            cfg.w_mode = VT_W_MODE_SMART;
        } else if (strcmp(argv[i], "--classic-w") == 0) {
            cfg.w_mode = VT_W_MODE_CLASSIC;
        } else if (strcmp(argv[i], "--prefix-w") == 0) {
            cfg.w_mode = VT_W_MODE_PREFIX_ONLY;
        } else if (strcmp(argv[i], "--traditional") == 0) {
            cfg.orthography = VT_ORTHO_TRADITIONAL;
        } else if (strcmp(argv[i], "--no-restore") == 0) {
            cfg.auto_restore_english = false;
        } else if (strcmp(argv[i], "--trace") == 0) {
            trace = true;
        } else {
            input = argv[i];
        }
    }

    if (!input) {
        fprintf(stderr, "Usage: %s [--smart-w|--classic-w|--prefix-w] [--traditional] [--no-restore] [--trace] \"<keys>\"\n", argv[0]);
        return 2;
    }

    vt_engine_t *e = vt_engine_create();
    vt_engine_set_config(e, &cfg);

    uint32_t screen[8192];
    size_t slen = 0;

    for (size_t i = 0; input[i] != '\0'; ++i) {
        unsigned char c = (unsigned char)input[i];
        vt_action_t act = vt_engine_feed_key(e, (uint32_t)c, false);
        if (act == VT_ACTION_PASSTHROUGH) {
            if (slen < 8192) screen[slen++] = (uint32_t)c;
            if (trace) {
                fprintf(stderr, "key '%c' -> PASSTHROUGH\n", c);
            }
        } else if (act == VT_ACTION_REPLACE) {
            uint32_t bs = vt_engine_result_backspaces(e);
            const char *txt = vt_engine_result_text_utf8(e);
            if (trace) {
                fprintf(stderr, "key '%c' -> REPLACE(bs=%u, text=\"%s\")\n", c, bs, txt);
            }
            while (bs > 0 && slen > 0) { slen--; bs--; }
            uint32_t add[256];
            size_t add_len = decode_utf8(txt, add, 256);
            for (size_t j = 0; j < add_len && slen < 8192; ++j) {
                screen[slen++] = add[j];
            }
        } else if (trace) {
            fprintf(stderr, "key '%c' -> CONSUME_ONLY\n", c);
        }
    }

    print_utf32(screen, slen);
    putchar('\n');
    vt_engine_destroy(e);
    return 0;
}
