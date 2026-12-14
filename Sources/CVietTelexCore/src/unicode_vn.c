#include "vt_internal.h"

typedef enum {
    V_A = 0,
    V_A_BREVE,
    V_A_CIRC,
    V_E,
    V_E_CIRC,
    V_I,
    V_O,
    V_O_CIRC,
    V_O_HORN,
    V_U,
    V_U_HORN,
    V_Y,
    V_COUNT
} vt_vowel_row_t;

static const uint32_t k_vowel_lower[V_COUNT][6] = {
    [V_A]      = {0x0061, 0x00E1, 0x00E0, 0x1EA3, 0x00E3, 0x1EA1},
    [V_A_BREVE]= {0x0103, 0x1EAF, 0x1EB1, 0x1EB3, 0x1EB5, 0x1EB7},
    [V_A_CIRC] = {0x00E2, 0x1EA5, 0x1EA7, 0x1EA9, 0x1EAB, 0x1EAD},
    [V_E]      = {0x0065, 0x00E9, 0x00E8, 0x1EBB, 0x1EBD, 0x1EB9},
    [V_E_CIRC] = {0x00EA, 0x1EBF, 0x1EC1, 0x1EC3, 0x1EC5, 0x1EC7},
    [V_I]      = {0x0069, 0x00ED, 0x00EC, 0x1EC9, 0x0129, 0x1ECB},
    [V_O]      = {0x006F, 0x00F3, 0x00F2, 0x1ECF, 0x00F5, 0x1ECD},
    [V_O_CIRC] = {0x00F4, 0x1ED1, 0x1ED3, 0x1ED5, 0x1ED7, 0x1ED9},
    [V_O_HORN] = {0x01A1, 0x1EDB, 0x1EDD, 0x1EDF, 0x1EE1, 0x1EE3},
    [V_U]      = {0x0075, 0x00FA, 0x00F9, 0x1EE7, 0x0169, 0x1EE5},
    [V_U_HORN] = {0x01B0, 0x1EE9, 0x1EEB, 0x1EED, 0x1EEF, 0x1EF1},
    [V_Y]      = {0x0079, 0x00FD, 0x1EF3, 0x1EF7, 0x1EF9, 0x1EF5}
};

static const uint32_t k_vowel_upper[V_COUNT][6] = {
    [V_A]      = {0x0041, 0x00C1, 0x00C0, 0x1EA2, 0x00C3, 0x1EA0},
    [V_A_BREVE]= {0x0102, 0x1EAE, 0x1EB0, 0x1EB2, 0x1EB4, 0x1EB6},
    [V_A_CIRC] = {0x00C2, 0x1EA4, 0x1EA6, 0x1EA8, 0x1EAA, 0x1EAC},
    [V_E]      = {0x0045, 0x00C9, 0x00C8, 0x1EBA, 0x1EBC, 0x1EB8},
    [V_E_CIRC] = {0x00CA, 0x1EBE, 0x1EC0, 0x1EC2, 0x1EC4, 0x1EC6},
    [V_I]      = {0x0049, 0x00CD, 0x00CC, 0x1EC8, 0x0128, 0x1ECA},
    [V_O]      = {0x004F, 0x00D3, 0x00D2, 0x1ECE, 0x00D5, 0x1ECC},
    [V_O_CIRC] = {0x00D4, 0x1ED0, 0x1ED2, 0x1ED4, 0x1ED6, 0x1ED8},
    [V_O_HORN] = {0x01A0, 0x1EDA, 0x1EDC, 0x1EDE, 0x1EE0, 0x1EE2},
    [V_U]      = {0x0055, 0x00DA, 0x00D9, 0x1EE6, 0x0168, 0x1EE4},
    [V_U_HORN] = {0x01AF, 0x1EE8, 0x1EEA, 0x1EEC, 0x1EEE, 0x1EF0},
    [V_Y]      = {0x0059, 0x00DD, 0x1EF2, 0x1EF6, 0x1EF8, 0x1EF4}
};

bool vt_is_ascii_vowel(char c) {
    return c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u' || c == 'y';
}

bool vt_is_ascii_alpha(uint32_t cp) {
    return (cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z');
}

char vt_ascii_tolower(uint32_t cp) {
    if (cp >= 'A' && cp <= 'Z') {
        return (char)(cp - 'A' + 'a');
    }
    if (cp <= 0x7F) {
        return (char)cp;
    }
    return 0;
}

bool vt_ascii_isupper(uint32_t cp) {
    return (cp >= 'A' && cp <= 'Z');
}

static int vowel_row_for_slot(const vt_slot_t *slot) {
    switch (slot->base) {
        case 'a':
            if (slot->mod == VT_MOD_BREVE) return V_A_BREVE;
            if (slot->mod == VT_MOD_CIRCUMFLEX) return V_A_CIRC;
            return V_A;
        case 'e':
            if (slot->mod == VT_MOD_CIRCUMFLEX) return V_E_CIRC;
            return V_E;
        case 'i':
            return V_I;
        case 'o':
            if (slot->mod == VT_MOD_CIRCUMFLEX) return V_O_CIRC;
            if (slot->mod == VT_MOD_HORN) return V_O_HORN;
            return V_O;
        case 'u':
            if (slot->mod == VT_MOD_HORN) return V_U_HORN;
            return V_U;
        case 'y':
            return V_Y;
        default:
            return -1;
    }
}

uint32_t vt_slot_to_codepoint(const vt_slot_t *slot, vt_tone_t tone) {
    if (slot->base == 'd' && slot->mod == VT_MOD_STROKE) {
        return slot->upper ? 0x0110u : 0x0111u;
    }
    int row = vowel_row_for_slot(slot);
    if (row >= 0) {
        int t = (int)tone;
        if (t < 0 || t > 5) t = 0;
        return slot->upper ? k_vowel_upper[row][t] : k_vowel_lower[row][t];
    }
    if (slot->base >= 'a' && slot->base <= 'z') {
        return slot->upper ? (uint32_t)(slot->base - 'a' + 'A') : (uint32_t)slot->base;
    }
    return (uint32_t)(unsigned char)slot->base;
}

size_t vt_utf32_to_utf8(const uint32_t *cp, size_t len, char *out, size_t out_cap) {
    if (!out || out_cap == 0) return 0;
    size_t pos = 0;
    for (size_t i = 0; i < len; ++i) {
        uint32_t c = cp[i];
        if (c <= 0x7Fu) {
            if (pos + 1 >= out_cap) break;
            out[pos++] = (char)c;
        } else if (c <= 0x7FFu) {
            if (pos + 2 >= out_cap) break;
            out[pos++] = (char)(0xC0u | (c >> 6));
            out[pos++] = (char)(0x80u | (c & 0x3Fu));
        } else if (c <= 0xFFFFu) {
            if (pos + 3 >= out_cap) break;
            out[pos++] = (char)(0xE0u | (c >> 12));
            out[pos++] = (char)(0x80u | ((c >> 6) & 0x3Fu));
            out[pos++] = (char)(0x80u | (c & 0x3Fu));
        } else if (c <= 0x10FFFFu) {
            if (pos + 4 >= out_cap) break;
            out[pos++] = (char)(0xF0u | (c >> 18));
            out[pos++] = (char)(0x80u | ((c >> 12) & 0x3Fu));
            out[pos++] = (char)(0x80u | ((c >> 6) & 0x3Fu));
            out[pos++] = (char)(0x80u | (c & 0x3Fu));
        }
    }
    out[pos] = '\0';
    return pos;
}
