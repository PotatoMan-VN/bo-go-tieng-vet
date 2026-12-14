#include "vt_internal.h"
#include <string.h>

typedef enum {
    NV_A = 0,
    NV_AW,
    NV_AA,
    NV_E,
    NV_EE,
    NV_I,
    NV_O,
    NV_OO,
    NV_OW,
    NV_U,
    NV_UW,
    NV_Y,
    NV_INVALID
} nuc_v_t;

static nuc_v_t slot_to_nuc_v(const vt_slot_t *s) {
    if (s->literal_locked) return NV_INVALID;
    switch (s->base) {
        case 'a':
            if (s->mod == VT_MOD_BREVE) return NV_AW;
            if (s->mod == VT_MOD_CIRCUMFLEX) return NV_AA;
            return (s->mod == VT_MOD_NONE) ? NV_A : NV_INVALID;
        case 'e':
            if (s->mod == VT_MOD_CIRCUMFLEX) return NV_EE;
            return (s->mod == VT_MOD_NONE) ? NV_E : NV_INVALID;
        case 'i':
            return (s->mod == VT_MOD_NONE) ? NV_I : NV_INVALID;
        case 'o':
            if (s->mod == VT_MOD_CIRCUMFLEX) return NV_OO;
            if (s->mod == VT_MOD_HORN) return NV_OW;
            return (s->mod == VT_MOD_NONE) ? NV_O : NV_INVALID;
        case 'u':
            if (s->mod == VT_MOD_HORN) return NV_UW;
            return (s->mod == VT_MOD_NONE) ? NV_U : NV_INVALID;
        case 'y':
            return (s->mod == VT_MOD_NONE) ? NV_Y : NV_INVALID;
        default:
            return NV_INVALID;
    }
}

static bool is_plain_vowel_slot(const vt_slot_t *s) {
    return !s->literal_locked && vt_is_ascii_vowel(s->base);
}

static bool is_e_i_y_slot(const vt_slot_t *s) {
    return !s->literal_locked && (s->base == 'e' || s->base == 'i' || s->base == 'y');
}

static bool is_e_i_slot(const vt_slot_t *s) {
    return !s->literal_locked && (s->base == 'e' || s->base == 'i');
}

static bool is_foreign_consonant_char(char c) {
    return c == 'f' || c == 'j' || c == 'w' || c == 'z';
}

static bool is_valid_single_initial(char c, bool allow_foreign) {
    switch (c) {
        case 'b': case 'c': case 'd': case 'g': case 'h':
        case 'k': case 'l': case 'm': case 'n': case 'p':
        case 'r': case 's': case 't': case 'v': case 'x':
            return true;
        case 'f': case 'j': case 'w': case 'z':
            return allow_foreign;
        default:
            return false;
    }
}

typedef enum {
    CODA_NONE = 0,
    CODA_C,
    CODA_CH,
    CODA_M,
    CODA_N,
    CODA_NG,
    CODA_NH,
    CODA_P,
    CODA_T,
    CODA_INVALID
} coda_kind_t;

static coda_kind_t classify_coda(const vt_slot_t *slots, size_t start, size_t len) {
    size_t clen = len - start;
    if (clen == 0) return CODA_NONE;
    for (size_t i = start; i < len; ++i) {
        if (slots[i].mod != VT_MOD_NONE || slots[i].literal_locked) {
            return CODA_INVALID;
        }
    }
    if (clen == 1) {
        switch (slots[start].base) {
            case 'c': return CODA_C;
            case 'm': return CODA_M;
            case 'n': return CODA_N;
            case 'p': return CODA_P;
            case 't': return CODA_T;
            default:  return CODA_INVALID;
        }
    }
    if (clen == 2) {
        char a = slots[start].base;
        char b = slots[start + 1].base;
        if (a == 'c' && b == 'h') return CODA_CH;
        if (a == 'n' && b == 'g') return CODA_NG;
        if (a == 'n' && b == 'h') return CODA_NH;
    }
    return CODA_INVALID;
}

static bool is_stop_coda(coda_kind_t c) {
    return c == CODA_C || c == CODA_CH || c == CODA_P || c == CODA_T;
}

static bool is_basic_6_coda(coda_kind_t c) {
    return c == CODA_C || c == CODA_M || c == CODA_N ||
           c == CODA_NG || c == CODA_P || c == CODA_T;
}

static bool is_all_8_coda(coda_kind_t c) {
    return is_basic_6_coda(c) || c == CODA_CH || c == CODA_NH;
}

static bool parse_initial(const vt_slot_t *slots, size_t len,
                          bool allow_foreign_consonants,
                          size_t *out_init_end,
                          bool *out_is_qu,
                          bool *out_is_gi,
                          bool *out_prefix_only,
                          bool *out_invalid) {
    *out_init_end = 0;
    *out_is_qu = false;
    *out_is_gi = false;
    *out_prefix_only = false;
    *out_invalid = false;

    if (len == 0) {
        *out_prefix_only = true;
        return true;
    }

    char c0 = slots[0].base;
    if (slots[0].literal_locked) {
        if (c0 == 'w' && allow_foreign_consonants && slots[0].mod == VT_MOD_NONE) {
            *out_init_end = 1;
            if (len == 1) *out_prefix_only = true;
            return true;
        }
        *out_invalid = true;
        return false;
    }

    /* Starts directly with a vowel (note: 'đ' has mod==VT_MOD_STROKE and base=='d') */
    if (vt_is_ascii_vowel(c0)) {
        if (slots[0].mod != VT_MOD_NONE && c0 == 'u' && slots[0].mod == VT_MOD_HORN) {
            *out_init_end = 0;
            return true;
        }
        if (slots[0].mod != VT_MOD_NONE && (c0 == 'y' || c0 == 'i')) {
            *out_invalid = true;
            return false;
        }
        *out_init_end = 0;
        return true;
    }

    if (c0 == 'd' && slots[0].mod == VT_MOD_STROKE) {
        *out_init_end = 1;
        if (len == 1) *out_prefix_only = true;
        return true;
    }

    if (slots[0].mod != VT_MOD_NONE) {
        *out_invalid = true;
        return false;
    }

    /* Handle 'q' -> must be 'qu' + vowel */
    if (c0 == 'q') {
        if (len == 1) {
            *out_init_end = 1;
            *out_prefix_only = true;
            return true;
        }
        if (slots[1].base != 'u' || slots[1].mod != VT_MOD_NONE || slots[1].literal_locked) {
            *out_invalid = true;
            return false;
        }
        if (len == 2) {
            *out_init_end = 2;
            *out_prefix_only = true;
            return true;
        }
        if (!is_plain_vowel_slot(&slots[2]) || slots[2].base == 'u') {
            *out_invalid = true;
            return false;
        }
        *out_init_end = 2;
        *out_is_qu = true;
        return true;
    }

    /* Handle 3-letter 'ngh' */
    if (len >= 3 && c0 == 'n' && slots[1].base == 'g' && slots[2].base == 'h' &&
        slots[1].mod == VT_MOD_NONE && slots[2].mod == VT_MOD_NONE &&
        !slots[1].literal_locked && !slots[2].literal_locked) {
        if (len == 3) {
            *out_init_end = 3;
            *out_prefix_only = true;
            return true;
        }
        if (!is_e_i_slot(&slots[3])) {
            *out_invalid = true;
            return false;
        }
        *out_init_end = 3;
        return true;
    }

    /* Handle 2-letter initials */
    if (len >= 2 && !slots[1].literal_locked && slots[1].mod == VT_MOD_NONE) {
        char c1 = slots[1].base;
        if ((c0 == 'c' && c1 == 'h') ||
            (c0 == 'k' && c1 == 'h') ||
            (c0 == 'n' && c1 == 'h') ||
            (c0 == 'p' && c1 == 'h') ||
            (c0 == 't' && c1 == 'h') ||
            (c0 == 't' && c1 == 'r')) {
            *out_init_end = 2;
            if (len == 2) *out_prefix_only = true;
            return true;
        }
        if (c0 == 'g' && c1 == 'h') {
            if (len == 2) {
                *out_init_end = 2;
                *out_prefix_only = true;
                return true;
            }
            if (!is_e_i_slot(&slots[2])) {
                *out_invalid = true;
                return false;
            }
            *out_init_end = 2;
            return true;
        }
        if (c0 == 'n' && c1 == 'g') {
            if (len == 2) {
                *out_init_end = 2;
                *out_prefix_only = true;
                return true;
            }
            if (is_e_i_y_slot(&slots[2])) {
                *out_invalid = true;
                return false;
            }
            *out_init_end = 2;
            return true;
        }
        if (c0 == 'g' && c1 == 'i') {
            /* If followed by another non-i/y vowel, 'gi' is initial (già, giếng, giữ).
               Otherwise 'g' is initial and 'i' is the vowel (gì, gìn). */
            if (len >= 3 && is_plain_vowel_slot(&slots[2])) {
                if (slots[2].base == 'i' || slots[2].base == 'y') {
                    *out_invalid = true;
                    return false;
                }
                *out_init_end = 2;
                *out_is_gi = true;
                return true;
            }
            *out_init_end = 1;
            return true;
        }
    }

    /* Handle 1-letter initial */
    if (!is_valid_single_initial(c0, allow_foreign_consonants)) {
        *out_invalid = true;
        return false;
    }

    if (len == 1) {
        *out_init_end = 1;
        *out_prefix_only = true;
        return true;
    }

    /* Check orthographic pairing rules for c, g, k before vowels */
    if (c0 == 'c') {
        if (is_e_i_y_slot(&slots[1])) {
            *out_invalid = true;
            return false;
        }
    } else if (c0 == 'k') {
        if (!is_e_i_y_slot(&slots[1])) {
            *out_invalid = true;
            return false;
        }
    } else if (c0 == 'g') {
        if (is_e_i_y_slot(&slots[1])) {
            /* Note: gi was handled above; ge/gê/gy are invalid */
            *out_invalid = true;
            return false;
        }
    }

    /* If slots[1] is a consonant, it wasn't one of the valid 2-letter clusters above -> invalid! */
    if (!is_plain_vowel_slot(&slots[1])) {
        *out_invalid = true;
        return false;
    }

    if (is_foreign_consonant_char(c0) && !allow_foreign_consonants) {
        *out_invalid = true;
        return false;
    }

    *out_init_end = 1;
    return true;
}

vt_syllable_status_t vt_validate_syllable(const vt_slot_t *slots, size_t len,
                                          vt_tone_t tone,
                                          bool allow_foreign_consonants,
                                          size_t *out_init_end,
                                          size_t *out_nuc_end) {
    size_t init_end = 0;
    bool is_qu = false;
    bool is_gi = false;
    bool prefix_only = false;
    bool invalid = false;

    parse_initial(slots, len, allow_foreign_consonants,
                  &init_end, &is_qu, &is_gi, &prefix_only, &invalid);
    if (out_init_end) *out_init_end = init_end;
    if (out_nuc_end) *out_nuc_end = init_end;

    if (invalid) return VT_SYLLABLE_INVALID;
    if (prefix_only) {
        return (tone == VT_TONE_NONE) ? VT_SYLLABLE_PREFIX_VALID : VT_SYLLABLE_INVALID;
    }

    size_t nuc_end = init_end;
    while (nuc_end < len && is_plain_vowel_slot(&slots[nuc_end])) {
        nuc_end++;
    }
    if (out_nuc_end) *out_nuc_end = nuc_end;

    size_t vcount = nuc_end - init_end;
    if (vcount == 0 || vcount > 3) {
        return VT_SYLLABLE_INVALID;
    }

    nuc_v_t v[3] = {NV_INVALID, NV_INVALID, NV_INVALID};
    for (size_t i = 0; i < vcount; ++i) {
        v[i] = slot_to_nuc_v(&slots[init_end + i]);
        if (v[i] == NV_INVALID) return VT_SYLLABLE_INVALID;
    }

    coda_kind_t coda = classify_coda(slots, nuc_end, len);
    if (coda == CODA_INVALID) {
        return VT_SYLLABLE_INVALID;
    }

    bool has_coda = (coda != CODA_NONE);

    /* Stop codas (c, ch, p, t) forbid huyền, hỏi, ngã mid-word and require sắc/nặng at word end */
    if (is_stop_coda(coda)) {
        if (tone == VT_TONE_GRAVE || tone == VT_TONE_HOOK || tone == VT_TONE_TILDE) {
            return VT_SYLLABLE_INVALID;
        }
    }

    bool valid_rhyme = false;
    bool needs_more = false;

    if (vcount == 1) {
        switch (v[0]) {
            case NV_A:
                valid_rhyme = (coda == CODA_NONE || is_all_8_coda(coda));
                break;
            case NV_AW:
                if (!has_coda) needs_more = true;
                else valid_rhyme = is_basic_6_coda(coda);
                break;
            case NV_AA:
                /* 'â' normally takes basic 6 codas; open 'â' allowed in isolation unless blocked */
                valid_rhyme = (coda == CODA_NONE || is_basic_6_coda(coda));
                break;
            case NV_E:
                valid_rhyme = (coda == CODA_NONE || is_basic_6_coda(coda));
                break;
            case NV_EE:
                if (is_gi && (coda == CODA_C || coda == CODA_NG)) {
                    valid_rhyme = true; /* giêng, giếng */
                } else if (coda == CODA_C) {
                    needs_more = true; /* prefix for ếch, lệch, nghếch */
                } else {
                    valid_rhyme = (coda == CODA_NONE || coda == CODA_CH || coda == CODA_M ||
                                   coda == CODA_N || coda == CODA_NH || coda == CODA_P || coda == CODA_T);
                }
                break;
            case NV_I:
                if (coda == CODA_C) {
                    needs_more = true; /* prefix for ích, thích, lịch */
                } else {
                    valid_rhyme = (coda == CODA_NONE || coda == CODA_CH || coda == CODA_M ||
                                   coda == CODA_N || coda == CODA_NH || coda == CODA_P || coda == CODA_T);
                }
                break;
            case NV_O:
                valid_rhyme = (coda == CODA_NONE || is_basic_6_coda(coda));
                break;
            case NV_OO:
                valid_rhyme = (coda == CODA_NONE || is_basic_6_coda(coda));
                break;
            case NV_OW:
                valid_rhyme = (coda == CODA_NONE || coda == CODA_M || coda == CODA_N ||
                               coda == CODA_P || coda == CODA_T);
                break;
            case NV_U:
                valid_rhyme = (coda == CODA_NONE || is_basic_6_coda(coda));
                break;
            case NV_UW:
                valid_rhyme = (coda == CODA_NONE || is_basic_6_coda(coda));
                break;
            case NV_Y:
                if (!has_coda) {
                    valid_rhyme = true;
                } else if (is_qu && (coda == CODA_NH || coda == CODA_T)) {
                    valid_rhyme = true; /* quýt, quỳnh */
                } else if (is_qu && coda == CODA_N) {
                    needs_more = true; /* prefix while typing quỳnh */
                }
                break;
            default:
                break;
        }
    } else if (vcount == 2) {
        if (v[0] == NV_A) {
            if (v[1] == NV_I || v[1] == NV_O || v[1] == NV_U || v[1] == NV_Y) {
                valid_rhyme = !has_coda;
            }
        } else if (v[0] == NV_AA) {
            if (v[1] == NV_U || v[1] == NV_Y) {
                valid_rhyme = !has_coda;
            }
        } else if (v[0] == NV_E) {
            if (v[1] == NV_O) {
                valid_rhyme = !has_coda;
            }
        } else if (v[0] == NV_EE) {
            if (v[1] == NV_U) {
                valid_rhyme = !has_coda;
            }
        } else if (v[0] == NV_I) {
            if (v[1] == NV_A || v[1] == NV_U) {
                valid_rhyme = !has_coda;
            } else if (v[1] == NV_E) {
                if (!has_coda || is_basic_6_coda(coda)) needs_more = true;
            } else if (v[1] == NV_EE) {
                if (!has_coda) needs_more = true;
                else valid_rhyme = is_basic_6_coda(coda);
            }
        } else if (v[0] == NV_O) {
            if (v[1] == NV_A) {
                valid_rhyme = (coda == CODA_NONE || is_all_8_coda(coda));
            } else if (v[1] == NV_AW) {
                if (!has_coda) needs_more = true;
                else valid_rhyme = is_basic_6_coda(coda);
            } else if (v[1] == NV_E) {
                valid_rhyme = (coda == CODA_NONE || coda == CODA_N || coda == CODA_T || coda == CODA_M);
            } else if (v[1] == NV_I) {
                valid_rhyme = !has_coda;
            } else if (v[1] == NV_O) {
                if (!has_coda || coda == CODA_N) needs_more = true;
                else valid_rhyme = (coda == CODA_C || coda == CODA_NG);
            }
        } else if (v[0] == NV_OO) {
            if (v[1] == NV_I) valid_rhyme = !has_coda;
        } else if (v[0] == NV_OW) {
            if (v[1] == NV_I) valid_rhyme = !has_coda;
        } else if (v[0] == NV_U) {
            if (v[1] == NV_A || v[1] == NV_I) {
                valid_rhyme = !has_coda;
            } else if (v[1] == NV_AA) {
                if (!has_coda) needs_more = true;
                else valid_rhyme = (coda == CODA_N || coda == CODA_NG || coda == CODA_T);
            } else if (v[1] == NV_E) {
                if (!has_coda || coda == CODA_C || coda == CODA_CH || coda == CODA_N ||
                    coda == CODA_NH || coda == CODA_T) {
                    needs_more = true;
                }
            } else if (v[1] == NV_EE) {
                if (coda == CODA_C) needs_more = true;
                else valid_rhyme = (coda == CODA_NONE || coda == CODA_CH || coda == CODA_N ||
                                    coda == CODA_NH || coda == CODA_T);
            } else if (v[1] == NV_O) {
                if (!has_coda || is_basic_6_coda(coda)) {
                    needs_more = true;
                }
            } else if (v[1] == NV_OO) {
                if (!has_coda) needs_more = true;
                else valid_rhyme = is_basic_6_coda(coda);
            } else if (v[1] == NV_OW) {
                bool is_h_or_th = (init_end == 1 && slots[0].base == 'h') ||
                                  (init_end == 2 && slots[0].base == 't' && slots[1].base == 'h');
                if (!has_coda && is_h_or_th) {
                    valid_rhyme = true; /* huơ, thuở */
                } else if (!has_coda) {
                    needs_more = true;
                }
            } else if (v[1] == NV_Y) {
                if (coda == CODA_C) needs_more = true;
                else valid_rhyme = (coda == CODA_NONE || coda == CODA_CH || coda == CODA_N ||
                                    coda == CODA_NH || coda == CODA_P || coda == CODA_T);
            }
        } else if (v[0] == NV_UW) {
            if (v[1] == NV_A || v[1] == NV_I || v[1] == NV_U) {
                valid_rhyme = !has_coda;
            } else if (v[1] == NV_O) {
                if (!has_coda) needs_more = true;
            } else if (v[1] == NV_OW) {
                if (!has_coda) needs_more = true;
                else valid_rhyme = is_basic_6_coda(coda);
            }
        } else if (v[0] == NV_Y) {
            if (init_end == 0 || is_qu) {
                if (v[1] == NV_E) {
                    if (!has_coda || coda == CODA_M || coda == CODA_N || coda == CODA_NG || coda == CODA_T) {
                        needs_more = true;
                    }
                } else if (v[1] == NV_EE) {
                    if (!has_coda) needs_more = true;
                    else if (is_qu) valid_rhyme = (coda == CODA_N || coda == CODA_T);
                    else valid_rhyme = (coda == CODA_M || coda == CODA_N || coda == CODA_NG || coda == CODA_T);
                }
            }
        }
    } else if (vcount == 3) {
        if (!has_coda) {
            if (v[0] == NV_I && v[1] == NV_EE && v[2] == NV_U) valid_rhyme = true;
            else if (v[0] == NV_I && v[1] == NV_E && v[2] == NV_U) needs_more = true;
            else if (v[0] == NV_O && v[1] == NV_A && (v[2] == NV_I || v[2] == NV_Y)) valid_rhyme = true;
            else if (v[0] == NV_O && v[1] == NV_E && v[2] == NV_O) valid_rhyme = true;
            else if (v[0] == NV_U && v[1] == NV_AA && v[2] == NV_Y) valid_rhyme = true;
            else if (v[0] == NV_U && v[1] == NV_OO && v[2] == NV_I) valid_rhyme = true;
            else if (v[0] == NV_U && v[1] == NV_O && v[2] == NV_I) needs_more = true;
            else if (v[0] == NV_U && v[1] == NV_OW && v[2] == NV_I) needs_more = true;
            else if (v[0] == NV_U && v[1] == NV_O && v[2] == NV_U) needs_more = true;
            else if (v[0] == NV_U && v[1] == NV_OW && v[2] == NV_U) needs_more = true;
            else if (v[0] == NV_UW && v[1] == NV_OW && (v[2] == NV_I || v[2] == NV_U)) valid_rhyme = true;
            else if (v[0] == NV_UW && v[1] == NV_O && (v[2] == NV_I || v[2] == NV_U)) needs_more = true;
            else if (v[0] == NV_U && v[1] == NV_Y && (v[2] == NV_A || v[2] == NV_U)) valid_rhyme = true;
            else if (v[0] == NV_U && v[1] == NV_Y && v[2] == NV_E) needs_more = true;
            else if (v[0] == NV_U && v[1] == NV_Y && v[2] == NV_EE) needs_more = true;
            else if (init_end == 0 && v[0] == NV_Y && v[1] == NV_EE && v[2] == NV_U) valid_rhyme = true;
            else if (init_end == 0 && v[0] == NV_Y && v[1] == NV_E && v[2] == NV_U) needs_more = true;
        } else {
            if (v[0] == NV_U && v[1] == NV_Y && v[2] == NV_EE && (coda == CODA_N || coda == CODA_T)) {
                valid_rhyme = true; /* chuyên, thuyết, khuyên */
            } else if (v[0] == NV_U && v[1] == NV_Y && v[2] == NV_E && (coda == CODA_N || coda == CODA_T)) {
                needs_more = true;
            }
        }
    }

    if (valid_rhyme) {
        if (is_stop_coda(coda) && tone == VT_TONE_NONE) {
            return VT_SYLLABLE_NEEDS_CODA;
        }
        return VT_SYLLABLE_VALID;
    }
    if (needs_more) {
        return VT_SYLLABLE_NEEDS_CODA;
    }
    return VT_SYLLABLE_INVALID;
}

int vt_find_tone_index(const vt_slot_t *slots, size_t len, vt_orthography_t ortho) {
    size_t init_end = 0;
    size_t nuc_end = 0;
    bool is_qu = false;
    bool is_gi = false;
    bool prefix_only = false;
    bool invalid = false;

    parse_initial(slots, len, true, &init_end, &is_qu, &is_gi, &prefix_only, &invalid);
    if (prefix_only && init_end == len) {
        return -1;
    }

    /* Fall back gracefully if prefix parsing stopped on invalid char */
    if (invalid) {
        init_end = 0;
        while (init_end < len && !is_plain_vowel_slot(&slots[init_end])) {
            init_end++;
        }
        /* Handle qu/gi fallback */
        if (init_end >= 1 && slots[init_end - 1].base == 'q' &&
            init_end < len && slots[init_end].base == 'u' &&
            init_end + 1 < len && is_plain_vowel_slot(&slots[init_end + 1])) {
            init_end++;
        }
    }

    nuc_end = init_end;
    while (nuc_end < len && is_plain_vowel_slot(&slots[nuc_end])) {
        nuc_end++;
    }

    size_t vcount = nuc_end - init_end;
    if (vcount == 0) return -1;
    if (vcount == 1) return (int)init_end;

    /* Priority 1: Check for explicit vowel diacritics (^, ˘, ̛ ) */
    if (vcount >= 2 &&
        slots[init_end].base == 'u' && slots[init_end].mod == VT_MOD_HORN &&
        slots[init_end + 1].base == 'o' && slots[init_end + 1].mod == VT_MOD_HORN) {
        return (int)(init_end + 1); /* ươ -> tone on ơ */
    }
    for (size_t i = init_end; i < nuc_end; ++i) {
        if (slots[i].mod == VT_MOD_CIRCUMFLEX ||
            slots[i].mod == VT_MOD_BREVE ||
            slots[i].mod == VT_MOD_HORN) {
            return (int)i;
        }
    }

    /* Priority 2: Plain vowels */
    if (vcount >= 3) {
        return (int)(init_end + 1);
    }

    /* vcount == 2, no diacritic */
    bool has_coda = (nuc_end < len);
    if (has_coda) {
        return (int)(init_end + 1);
    }

    char v0 = slots[init_end].base;
    char v1 = slots[init_end + 1].base;
    bool is_oa_oe_uy = (v0 == 'o' && v1 == 'a') ||
                       (v0 == 'o' && v1 == 'e') ||
                       (v0 == 'u' && v1 == 'y');
    if (is_oa_oe_uy) {
        return (ortho == VT_ORTHO_MODERN) ? (int)(init_end + 1) : (int)init_end;
    }

    return (int)init_end;
}

static bool ascii_iequals(const char *a, size_t alen, const char *b) {
    size_t blen = strlen(b);
    if (alen != blen) return false;
    for (size_t i = 0; i < alen; ++i) {
        char ca = (a[i] >= 'A' && a[i] <= 'Z') ? (char)(a[i] - 'A' + 'a') : a[i];
        if (ca != b[i]) return false;
    }
    return true;
}

bool vt_is_english_context_word(const char *word, size_t len) {
    static const char *const k_en_ctx[] = {
        "a", "an", "and", "are", "as", "at", "back", "be", "big", "break",
        "bring", "but", "by", "calm", "can", "come", "cool", "cut", "do",
        "drag", "drop", "fall", "for", "from", "get", "go", "had", "hand",
        "has", "have", "he", "her", "his", "hold", "i", "if", "in", "is",
        "it", "keep", "lay", "left", "lie", "look", "make", "move", "my",
        "new", "not", "of", "off", "old", "on", "open", "or", "our", "out",
        "pull", "push", "put", "right", "run", "scroll", "see", "set", "shut",
        "sit", "slow", "step", "take", "tear", "that", "the", "this", "to",
        "top", "turn", "up", "was", "we", "wear", "what", "when", "where",
        "who", "why", "will", "with", "write", "you", "your"
    };
    for (size_t i = 0; i < sizeof(k_en_ctx) / sizeof(k_en_ctx[0]); ++i) {
        if (ascii_iequals(word, len, k_en_ctx[i])) return true;
    }
    return false;
}

bool vt_is_english_w_conflict_word(const char *raw, size_t len, bool prev_english,
                                   const char *prev_raw, size_t prev_len) {
    bool has_en_prev = prev_english || vt_is_english_context_word(prev_raw, prev_len);
    if (!has_en_prev) {
        return false;
    }
    static const char *const k_en_w_words[] = {
        "now", "how", "down", "town", "brown", "cow", "bow", "low",
        "mow", "row", "sow", "vow", "wow", "new", "view", "own"
    };
    for (size_t i = 0; i < sizeof(k_en_w_words) / sizeof(k_en_w_words[0]); ++i) {
        if (ascii_iequals(raw, len, k_en_w_words[i])) return true;
    }
    return false;
}

bool vt_should_restore_ambiguous_word_at_space(const char *raw, size_t len) {
    /* Extremely high-confidence English words whose Telex shape is not a native standalone VN word */
    static const char *const k_unambiguous_en[] = {
        "see", "down", "town", "brown", "crown", "if", "of"
    };
    for (size_t i = 0; i < sizeof(k_unambiguous_en) / sizeof(k_unambiguous_en[0]); ++i) {
        if (ascii_iequals(raw, len, k_unambiguous_en[i])) return true;
    }
    return false;
}
