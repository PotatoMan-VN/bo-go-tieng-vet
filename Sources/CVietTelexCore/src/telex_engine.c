#include "vt_internal.h"
#include <stdlib.h>
#include <string.h>

vt_engine_t *vt_engine_create(void) {
    vt_engine_t *e = (vt_engine_t *)calloc(1, sizeof(vt_engine_t));
    if (!e) return NULL;
    vt_engine_get_default_config(&e->cfg);
    vt_engine_reset(e);
    return e;
}

void vt_engine_destroy(vt_engine_t *e) {
    free(e);
}

void vt_engine_get_default_config(vt_config_t *cfg) {
    if (!cfg) return;
    cfg->enabled = true;
    cfg->w_mode = VT_W_MODE_SMART;
    cfg->orthography = VT_ORTHO_MODERN;
    cfg->auto_restore_english = true;
    cfg->bracket_telex = false;
    cfg->allow_foreign_consonants = false;
    cfg->quick_telex = false;
}

void vt_engine_set_config(vt_engine_t *e, const vt_config_t *cfg) {
    if (!e || !cfg) return;
    e->cfg = *cfg;
}

vt_config_t vt_engine_get_config(const vt_engine_t *e) {
    vt_config_t def;
    vt_engine_get_default_config(&def);
    if (!e) return def;
    return e->cfg;
}

static void clear_active_word(vt_engine_t *e) {
    e->slot_len = 0;
    e->raw_len = 0;
    e->tone = VT_TONE_NONE;
    e->tone_locked = false;
    e->last_tone_key = VT_TONE_NONE;
    e->escaped_a = false;
    e->escaped_e = false;
    e->escaped_o = false;
    e->escaped_d = false;
    e->escaped_w = false;
    e->raw_locked = false;
    e->last_key_lower = 0;
    e->prev_key_was_w_mod = false;
    e->rendered_len = 0;
    e->result_backspaces = 0;
    e->result_text_utf8[0] = '\0';
    e->composed_word_utf8[0] = '\0';
    e->raw_word_utf8[0] = '\0';
}

void vt_engine_reset(vt_engine_t *e) {
    if (!e) return;
    clear_active_word(e);
    e->prev_word_was_english = false;
    e->prev_word_raw_len = 0;
    e->prev_word_raw[0] = '\0';
}

static void render_slots_to_cp(const vt_engine_t *e, uint32_t *out_cp, size_t *out_len) {
    int tone_idx = -1;
    if (e->tone != VT_TONE_NONE && !e->raw_locked) {
        tone_idx = vt_find_tone_index(e->slots, e->slot_len, e->cfg.orthography);
    }
    for (size_t i = 0; i < e->slot_len; ++i) {
        vt_tone_t t = ((int)i == tone_idx) ? e->tone : VT_TONE_NONE;
        out_cp[i] = vt_slot_to_codepoint(&e->slots[i], t);
    }
    *out_len = e->slot_len;
}

static void sync_word_strings(vt_engine_t *e) {
    vt_utf32_to_utf8(e->rendered_cp, e->rendered_len,
                     e->composed_word_utf8, sizeof(e->composed_word_utf8));
    vt_utf32_to_utf8(e->raw_cp, e->raw_len,
                     e->raw_word_utf8, sizeof(e->raw_word_utf8));
}

static bool has_any_transform(const vt_engine_t *e) {
    if (e->tone != VT_TONE_NONE) return true;
    for (size_t i = 0; i < e->slot_len; ++i) {
        if (e->slots[i].mod != VT_MOD_NONE || e->slots[i].from_bracket) {
            return true;
        }
    }
    return false;
}

static void restore_slots_from_raw(vt_engine_t *e) {
    e->slot_len = 0;
    e->tone = VT_TONE_NONE;
    e->raw_locked = true;
    e->prev_key_was_w_mod = false;
    for (size_t i = 0; i < e->raw_len && e->slot_len < VT_MAX_SLOTS; ++i) {
        uint32_t rcp = e->raw_cp[i];
        vt_slot_t s;
        memset(&s, 0, sizeof(s));
        if (vt_is_ascii_alpha(rcp)) {
            s.base = vt_ascii_tolower(rcp);
            s.upper = vt_ascii_isupper(rcp);
        } else {
            s.base = (char)(rcp & 0x7Fu);
            s.upper = false;
        }
        s.mod = VT_MOD_NONE;
        s.literal_locked = true;
        e->slots[e->slot_len++] = s;
    }
}

static vt_action_t emit_diff(vt_engine_t *e, uint32_t typed_cp, bool allow_passthrough) {
    uint32_t next_cp[VT_MAX_SLOTS];
    size_t next_len = 0;
    render_slots_to_cp(e, next_cp, &next_len);

    size_t common = 0;
    while (common < e->rendered_len && common < next_len &&
           e->rendered_cp[common] == next_cp[common]) {
        common++;
    }

    if (allow_passthrough && typed_cp != 0 &&
        common == e->rendered_len && next_len == e->rendered_len + 1 &&
        next_cp[next_len - 1] == typed_cp) {
        memcpy(e->rendered_cp, next_cp, next_len * sizeof(uint32_t));
        e->rendered_len = next_len;
        e->result_backspaces = 0;
        e->result_text_utf8[0] = '\0';
        sync_word_strings(e);
        return VT_ACTION_PASSTHROUGH;
    }

    uint32_t backspaces = (uint32_t)(e->rendered_len - common);
    vt_utf32_to_utf8(next_cp + common, next_len - common,
                     e->result_text_utf8, sizeof(e->result_text_utf8));
    e->result_backspaces = backspaces;

    memcpy(e->rendered_cp, next_cp, next_len * sizeof(uint32_t));
    e->rendered_len = next_len;
    sync_word_strings(e);

    if (backspaces == 0 && e->result_text_utf8[0] == '\0') {
        return VT_ACTION_CONSUME_ONLY;
    }
    return VT_ACTION_REPLACE;
}

static bool append_slot(vt_engine_t *e, char base, bool upper, vt_mod_t mod,
                        bool literal_locked, bool synthetic_from_w, bool from_bracket) {
    if (e->slot_len >= VT_MAX_SLOTS) return false;
    vt_slot_t s;
    s.base = base;
    s.upper = upper;
    s.mod = mod;
    s.literal_locked = literal_locked;
    s.synthetic_from_w = synthetic_from_w;
    s.from_bracket = from_bracket;
    e->slots[e->slot_len++] = s;
    return true;
}

static void record_raw_cp(vt_engine_t *e, uint32_t cp) {
    if (e->raw_len < VT_MAX_RAW) {
        e->raw_cp[e->raw_len++] = cp;
    }
}

static bool slot_is_qu_u(const vt_engine_t *e, size_t idx) {
    return idx == 1 && e->slots[0].base == 'q' && !e->slots[0].literal_locked &&
           e->slots[1].base == 'u' && !e->slots[1].literal_locked;
}

static bool has_h_or_th_initial(const vt_engine_t *e) {
    if (e->slot_len >= 2 && e->slots[0].base == 'h' && !e->slots[0].literal_locked) {
        return true;
    }
    if (e->slot_len >= 3 && e->slots[0].base == 't' && e->slots[1].base == 'h' &&
        !e->slots[0].literal_locked && !e->slots[1].literal_locked) {
        return true;
    }
    return false;
}

/* Promotes 'ưo' or 'uơ' to 'ươ' once a coda consonant or semivowel (i/u) is attached */
static void promote_uo_cluster_if_coda_present(vt_engine_t *e) {
    if (e->slot_len < 3) return;
    for (size_t i = 0; i + 2 < e->slot_len; ++i) {
        if (e->slots[i].base == 'u' && e->slots[i + 1].base == 'o' &&
            !e->slots[i].literal_locked && !e->slots[i + 1].literal_locked &&
            !slot_is_qu_u(e, i)) {
            bool u_horn = (e->slots[i].mod == VT_MOD_HORN);
            bool o_horn = (e->slots[i + 1].mod == VT_MOD_HORN);
            if (u_horn != o_horn) {
                char next_b = e->slots[i + 2].base;
                if (!e->slots[i + 2].literal_locked &&
                    (next_b == 'c' || next_b == 'm' || next_b == 'n' ||
                     next_b == 'p' || next_b == 't' || next_b == 'i' || next_b == 'u')) {
                    e->slots[i].mod = VT_MOD_HORN;
                    e->slots[i + 1].mod = VT_MOD_HORN;
                }
            }
        }
    }
}

/* Attempts to apply 'w' as a vowel modifier (ă, ơ, ư, ươ) */
static bool try_apply_w_modifier(vt_engine_t *e, bool prefix_only) {
    if (e->slot_len == 0) return false;

    /* Search backward for vowel cluster */
    int last_v = -1;
    for (int i = (int)e->slot_len - 1; i >= 0; --i) {
        if (prefix_only && i != (int)e->slot_len - 1) {
            /* In prefix-only mode, allow uo right at end, otherwise only index slot_len-1 */
            if (!(i == (int)e->slot_len - 2 &&
                  e->slots[i].base == 'u' && e->slots[i + 1].base == 'o')) {
                break;
            }
        }
        const vt_slot_t *s = &e->slots[i];
        if (s->literal_locked || !vt_is_ascii_vowel(s->base)) {
            continue;
        }
        if (slot_is_qu_u(e, (size_t)i)) {
            continue;
        }
        last_v = i;
        break;
    }

    if (last_v < 0) return false;

    /* Check if this vowel cluster ends at 'u' + 'o' (or 'ư' + 'o') */
    if (last_v >= 1 &&
        e->slots[last_v - 1].base == 'u' && !e->slots[last_v - 1].literal_locked &&
        !slot_is_qu_u(e, (size_t)(last_v - 1)) &&
        e->slots[last_v].base == 'o' && e->slots[last_v].mod == VT_MOD_NONE) {

        bool has_coda_after = ((size_t)(last_v + 1) < e->slot_len);
        if (e->slots[last_v - 1].mod == VT_MOD_HORN) {
            /* uwow -> ươ */
            e->slots[last_v].mod = VT_MOD_HORN;
            return true;
        }
        if (e->slots[last_v - 1].mod == VT_MOD_NONE) {
            /* Special huow / thuowr without coda -> uơ; otherwise uow -> ươ */
            if (!has_coda_after && has_h_or_th_initial(e) &&
                ((last_v == 2 && e->slots[0].base == 'h') ||
                 (last_v == 3 && e->slots[0].base == 't' && e->slots[1].base == 'h'))) {
                e->slots[last_v].mod = VT_MOD_HORN;
                return true;
            }
            e->slots[last_v - 1].mod = VT_MOD_HORN;
            e->slots[last_v].mod = VT_MOD_HORN;
            return true;
        }
    }

    /* Handle 'oa' + w -> oă, 'ua' + w -> uă (quă) */
    vt_slot_t *target = &e->slots[last_v];
    if (target->base == 'a' && target->mod == VT_MOD_NONE) {
        target->mod = VT_MOD_BREVE;
        return true;
    }
    if (target->base == 'o' && target->mod == VT_MOD_NONE) {
        target->mod = VT_MOD_HORN;
        return true;
    }
    if (target->base == 'u' && target->mod == VT_MOD_NONE) {
        target->mod = VT_MOD_HORN;
        return true;
    }

    return false;
}

static bool undo_previous_w_modifier(vt_engine_t *e) {
    if (e->slot_len > 0 && e->slots[e->slot_len - 1].synthetic_from_w) {
        e->slot_len--;
        if (vt_find_tone_index(e->slots, e->slot_len, e->cfg.orthography) < 0) {
            e->tone = VT_TONE_NONE;
        }
        return true;
    }
    /* Strip HORN from ươ pair if both u and o have HORN */
    for (int i = (int)e->slot_len - 1; i >= 1; --i) {
        if (e->slots[i].base == 'o' && e->slots[i].mod == VT_MOD_HORN &&
            e->slots[i - 1].base == 'u' && e->slots[i - 1].mod == VT_MOD_HORN) {
            e->slots[i].mod = VT_MOD_NONE;
            e->slots[i - 1].mod = VT_MOD_NONE;
            return true;
        }
    }
    for (int i = (int)e->slot_len - 1; i >= 0; --i) {
        if (e->slots[i].mod == VT_MOD_BREVE || e->slots[i].mod == VT_MOD_HORN) {
            e->slots[i].mod = VT_MOD_NONE;
            return true;
        }
    }
    return false;
}

static bool should_smart_w_stay_literal_immediately(const vt_engine_t *e) {
    if (e->slot_len == 0) return true;
    const vt_slot_t *prev = &e->slots[e->slot_len - 1];
    if (prev->literal_locked) return true;

    /* Check if any eligible a/o/u exists in the word at all */
    for (int i = (int)e->slot_len - 1; i >= 0; --i) {
        const vt_slot_t *s = &e->slots[i];
        if (s->literal_locked || !vt_is_ascii_vowel(s->base)) continue;
        if (slot_is_qu_u(e, (size_t)i)) continue;
        if (s->mod == VT_MOD_NONE &&
            (s->base == 'a' || s->base == 'o' || s->base == 'u')) {
            return false;
        }
        /* Post-e/i/y with no a/o/u -> literal w (new, view, review) */
    }
    return true;
}

static vt_tone_t tone_for_key(char ch) {
    switch (ch) {
        case 's': return VT_TONE_ACUTE;
        case 'f': return VT_TONE_GRAVE;
        case 'r': return VT_TONE_HOOK;
        case 'x': return VT_TONE_TILDE;
        case 'j': return VT_TONE_DOT;
        default:  return VT_TONE_NONE;
    }
}

static void lock_if_invalid_without_overwrite(vt_engine_t *e) {
    if (!e->cfg.auto_restore_english || e->raw_locked || e->slot_len == 0) return;
    vt_syllable_status_t st = vt_validate_syllable(
        e->slots, e->slot_len, e->tone, e->cfg.allow_foreign_consonants, NULL, NULL);
    if (st == VT_SYLLABLE_INVALID) {
        e->raw_locked = true;
        for (size_t i = 0; i < e->slot_len; ++i) {
            e->slots[i].literal_locked = true;
        }
        e->tone = VT_TONE_NONE;
    }
}

static void maybe_restore_if_invalid_midword(vt_engine_t *e) {
    if (!e->cfg.auto_restore_english || e->raw_locked || e->slot_len == 0) return;
    vt_syllable_status_t st = vt_validate_syllable(
        e->slots, e->slot_len, e->tone, e->cfg.allow_foreign_consonants, NULL, NULL);
    if (st == VT_SYLLABLE_INVALID) {
        restore_slots_from_raw(e);
    }
}

static bool is_sentence_terminator(uint32_t cp) {
    return cp == '\n' || cp == '\r' || cp == '.' || cp == '!' || cp == '?' ||
           cp == ';' || cp == ':';
}

static void finalize_prev_word(vt_engine_t *e, uint32_t delimiter_cp, bool was_english) {
    if (is_sentence_terminator(delimiter_cp)) {
        e->prev_word_was_english = false;
        e->prev_word_raw_len = 0;
        e->prev_word_raw[0] = '\0';
        return;
    }
    e->prev_word_was_english = was_english;
    size_t copy_len = e->raw_len;
    if (copy_len >= VT_MAX_RAW) copy_len = VT_MAX_RAW - 1;
    for (size_t i = 0; i < copy_len; ++i) {
        e->prev_word_raw[i] = (e->raw_cp[i] <= 0x7Fu) ? (char)e->raw_cp[i] : '?';
    }
    e->prev_word_raw[copy_len] = '\0';
    e->prev_word_raw_len = copy_len;
}

static vt_action_t handle_word_delimiter(vt_engine_t *e, uint32_t cp) {
    if (e->slot_len == 0) {
        if (is_sentence_terminator(cp)) {
            e->prev_word_was_english = false;
            e->prev_word_raw_len = 0;
            e->prev_word_raw[0] = '\0';
        }
        e->result_backspaces = 0;
        e->result_text_utf8[0] = '\0';
        return VT_ACTION_PASSTHROUGH;
    }

    /* Enter/Return/Tab never rewrite screen text before it */
    if (cp == '\n' || cp == '\r' || cp == '\t') {
        bool was_en = e->raw_locked;
        finalize_prev_word(e, cp, was_en);
        clear_active_word(e);
        return VT_ACTION_PASSTHROUGH;
    }

    char raw_ascii[VT_MAX_RAW];
    size_t rlen = e->raw_len < VT_MAX_RAW ? e->raw_len : VT_MAX_RAW - 1;
    for (size_t i = 0; i < rlen; ++i) {
        raw_ascii[i] = (e->raw_cp[i] <= 0x7Fu) ? (char)e->raw_cp[i] : '?';
    }
    raw_ascii[rlen] = '\0';

    bool should_restore = false;
    bool transformed = has_any_transform(e);
    vt_syllable_status_t st = vt_validate_syllable(
        e->slots, e->slot_len, e->tone, e->cfg.allow_foreign_consonants, NULL, NULL);

    if (e->cfg.auto_restore_english && !e->raw_locked && transformed) {
        if (st != VT_SYLLABLE_VALID) {
            should_restore = true;
        } else if (vt_should_restore_ambiguous_word_at_space(raw_ascii, rlen)) {
            should_restore = true;
        } else if (vt_is_english_w_conflict_word(
                       raw_ascii, rlen, e->prev_word_was_english,
                       e->prev_word_raw, e->prev_word_raw_len)) {
            should_restore = true;
        }
    }

    bool word_is_english = e->raw_locked || should_restore ||
                           (st != VT_SYLLABLE_VALID) ||
                           vt_is_english_context_word(raw_ascii, rlen);

    if (should_restore) {
        /* Diff rendered_cp against raw_cp + delimiter cp */
        uint32_t out_cp[VT_MAX_RAW + 1];
        size_t out_len = rlen;
        for (size_t i = 0; i < rlen; ++i) {
            out_cp[i] = e->raw_cp[i];
        }
        out_cp[out_len++] = cp;

        size_t common = 0;
        while (common < e->rendered_len && common < rlen &&
               e->rendered_cp[common] == out_cp[common]) {
            common++;
        }

        uint32_t bs = (uint32_t)(e->rendered_len - common);
        char out_utf8[VT_MAX_UTF8];
        vt_utf32_to_utf8(out_cp + common, out_len - common, out_utf8, sizeof(out_utf8));

        finalize_prev_word(e, cp, true);
        clear_active_word(e);
        e->result_backspaces = bs;
        memcpy(e->result_text_utf8, out_utf8, sizeof(e->result_text_utf8));
        return VT_ACTION_REPLACE;
    }

    finalize_prev_word(e, cp, word_is_english);
    clear_active_word(e);
    return VT_ACTION_PASSTHROUGH;
}

static vt_action_t handle_backspace(vt_engine_t *e) {
    if (e->slot_len == 0) {
        e->result_backspaces = 0;
        e->result_text_utf8[0] = '\0';
        return VT_ACTION_PASSTHROUGH;
    }

    char removed_base = e->slots[e->slot_len - 1].base;
    e->slot_len--;
    e->prev_key_was_w_mod = false;

    if (e->slot_len == 0) {
        clear_active_word(e);
        return VT_ACTION_PASSTHROUGH;
    }

    /* Trim matching raw key from raw_cp if possible */
    if (e->raw_len > 0) {
        for (int i = (int)e->raw_len - 1; i >= 0; --i) {
            if (vt_ascii_tolower(e->raw_cp[i]) == removed_base) {
                for (size_t j = (size_t)i; j + 1 < e->raw_len; ++j) {
                    e->raw_cp[j] = e->raw_cp[j + 1];
                }
                e->raw_len--;
                break;
            }
        }
    }

    if (e->raw_locked) {
        if (e->rendered_len > 0) e->rendered_len--;
        e->result_backspaces = 0;
        e->result_text_utf8[0] = '\0';
        sync_word_strings(e);
        return VT_ACTION_PASSTHROUGH;
    }

    if (vt_find_tone_index(e->slots, e->slot_len, e->cfg.orthography) < 0) {
        e->tone = VT_TONE_NONE;
    }

    uint32_t next_cp[VT_MAX_SLOTS];
    size_t next_len = 0;
    render_slots_to_cp(e, next_cp, &next_len);

    /* If deleting last char left the exact prefix intact, let physical Backspace do it */
    if (next_len + 1 == e->rendered_len &&
        memcmp(next_cp, e->rendered_cp, next_len * sizeof(uint32_t)) == 0) {
        memcpy(e->rendered_cp, next_cp, next_len * sizeof(uint32_t));
        e->rendered_len = next_len;
        e->result_backspaces = 0;
        e->result_text_utf8[0] = '\0';
        sync_word_strings(e);
        return VT_ACTION_PASSTHROUGH;
    }

    /* Otherwise replace from common prefix (taking physical backspace into account:
       Note: when returning REPLACE on Backspace, physical Backspace is consumed so we emit
       total backspaces from e->rendered_len) */
    size_t common = 0;
    while (common < e->rendered_len && common < next_len &&
           e->rendered_cp[common] == next_cp[common]) {
        common++;
    }
    e->result_backspaces = (uint32_t)(e->rendered_len - common);
    vt_utf32_to_utf8(next_cp + common, next_len - common,
                     e->result_text_utf8, sizeof(e->result_text_utf8));
    memcpy(e->rendered_cp, next_cp, next_len * sizeof(uint32_t));
    e->rendered_len = next_len;
    sync_word_strings(e);
    return VT_ACTION_REPLACE;
}

vt_action_t vt_engine_feed_literal_w(vt_engine_t *e, bool uppercase) {
    if (!e) return VT_ACTION_PASSTHROUGH;
    uint32_t cp = uppercase ? 'W' : 'w';
    if (!e->cfg.enabled) {
        e->result_backspaces = 0;
        e->result_text_utf8[0] = '\0';
        return VT_ACTION_PASSTHROUGH;
    }
    record_raw_cp(e, cp);
    append_slot(e, 'w', uppercase, VT_MOD_NONE, true, false, false);
    e->escaped_w = true;
    e->prev_key_was_w_mod = false;
    e->last_key_lower = 'w';
    if (!e->cfg.allow_foreign_consonants) {
        e->raw_locked = true;
    }
    return emit_diff(e, cp, true);
}

vt_action_t vt_engine_escape_to_raw(vt_engine_t *e) {
    if (!e || e->slot_len == 0 || e->raw_locked || !has_any_transform(e)) {
        if (e) {
            e->result_backspaces = 0;
            e->result_text_utf8[0] = '\0';
        }
        return VT_ACTION_PASSTHROUGH;
    }
    restore_slots_from_raw(e);
    return emit_diff(e, 0, false);
}

vt_action_t vt_engine_feed_key(vt_engine_t *e, uint32_t codepoint, bool is_backspace) {
    if (!e) return VT_ACTION_PASSTHROUGH;

    if (!e->cfg.enabled) {
        e->result_backspaces = 0;
        e->result_text_utf8[0] = '\0';
        return VT_ACTION_PASSTHROUGH;
    }

    if (is_backspace || codepoint == 0x08u || codepoint == 0x7Fu) {
        return handle_backspace(e);
    }

    /* Bracket Telex ('[' -> ơ, ']' -> ư) when enabled */
    if (e->cfg.bracket_telex && (codepoint == '[' || codepoint == ']')) {
        /* Double-bracket escape: [[ -> [, ]] -> ] */
        if (e->slot_len > 0 && e->slots[e->slot_len - 1].from_bracket &&
            ((codepoint == '[' && e->slots[e->slot_len - 1].base == 'o') ||
             (codepoint == ']' && e->slots[e->slot_len - 1].base == 'u'))) {
            e->slot_len--;
            record_raw_cp(e, codepoint);
            append_slot(e, (char)codepoint, false, VT_MOD_NONE, true, false, false);
            e->raw_locked = true;
            e->prev_key_was_w_mod = false;
            e->last_key_lower = codepoint;
            return emit_diff(e, codepoint, false);
        }
        record_raw_cp(e, codepoint);
        char vbase = (codepoint == '[') ? 'o' : 'u';
        append_slot(e, vbase, false, VT_MOD_HORN, false, false, true);
        e->prev_key_was_w_mod = false;
        e->last_key_lower = codepoint;
        return emit_diff(e, codepoint, false);
    }

    /* Non-alphabetic character acts as word delimiter */
    if (!vt_is_ascii_alpha(codepoint)) {
        return handle_word_delimiter(e, codepoint);
    }

    char ch = vt_ascii_tolower(codepoint);
    bool upper = vt_ascii_isupper(codepoint);

    record_raw_cp(e, codepoint);

    /* If raw_locked is already active, simply append literal character */
    if (e->raw_locked) {
        append_slot(e, ch, upper, VT_MOD_NONE, true, false, false);
        e->prev_key_was_w_mod = false;
        e->last_key_lower = (uint32_t)ch;
        return emit_diff(e, codepoint, true);
    }

    /* 1. Quick Telex: cc->ch, gg->gi, kk->kh, nn->ng, pp->ph, qq->qu, tt->th */
    if (e->cfg.quick_telex && e->slot_len == 1 &&
        !e->slots[0].literal_locked && e->slots[0].mod == VT_MOD_NONE &&
        e->slots[0].base == ch) {
        char second = 0;
        switch (ch) {
            case 'c': case 'k': case 'p': case 't': second = 'h'; break;
            case 'g': second = 'i'; break;
            case 'n': second = 'g'; break;
            case 'q': second = 'u'; break;
            default: break;
        }
        if (second != 0) {
            append_slot(e, second, upper, VT_MOD_NONE, false, false, false);
            e->prev_key_was_w_mod = false;
            e->last_key_lower = (uint32_t)ch;
            return emit_diff(e, codepoint, false);
        }
    }

    /* 2. 'w' / 'W' handling (Smart W / Classic W / Prefix-Only W) */
    if (ch == 'w') {
        /* Universal double-W escape right after a modifying W (aww, oww, uww, uoww, uwoww, ww) */
        if (e->prev_key_was_w_mod && e->last_key_lower == 'w' &&
            undo_previous_w_modifier(e)) {
            e->escaped_w = true;
            e->prev_key_was_w_mod = false;
            append_slot(e, 'w', upper, VT_MOD_NONE, true, false, false);
            e->last_key_lower = 'w';
            lock_if_invalid_without_overwrite(e);
            return emit_diff(e, codepoint, false);
        }

        if (e->escaped_w) {
            append_slot(e, 'w', upper, VT_MOD_NONE, true, false, false);
            e->prev_key_was_w_mod = false;
            e->last_key_lower = 'w';
            maybe_restore_if_invalid_midword(e);
            return emit_diff(e, codepoint, true);
        }

        if (e->cfg.w_mode == VT_W_MODE_SMART) {
            if (!should_smart_w_stay_literal_immediately(e) &&
                try_apply_w_modifier(e, false)) {
                e->prev_key_was_w_mod = true;
                e->last_key_lower = 'w';
                maybe_restore_if_invalid_midword(e);
                return emit_diff(e, codepoint, false);
            }
            /* Literal 'w' in Smart W mode */
            append_slot(e, 'w', upper, VT_MOD_NONE, true, false, false);
            e->prev_key_was_w_mod = false;
            e->last_key_lower = 'w';
            maybe_restore_if_invalid_midword(e);
            return emit_diff(e, codepoint, true);
        } else if (e->cfg.w_mode == VT_W_MODE_CLASSIC) {
            if (try_apply_w_modifier(e, false)) {
                e->prev_key_was_w_mod = true;
                e->last_key_lower = 'w';
                maybe_restore_if_invalid_midword(e);
                return emit_diff(e, codepoint, false);
            }
            /* Standalone or post-consonant w -> ư in Classic W mode */
            append_slot(e, 'u', upper, VT_MOD_HORN, false, true, false);
            e->prev_key_was_w_mod = true;
            e->last_key_lower = 'w';
            maybe_restore_if_invalid_midword(e);
            return emit_diff(e, codepoint, false);
        } else { /* VT_W_MODE_PREFIX_ONLY */
            if (try_apply_w_modifier(e, true)) {
                e->prev_key_was_w_mod = true;
                e->last_key_lower = 'w';
                maybe_restore_if_invalid_midword(e);
                return emit_diff(e, codepoint, false);
            }
            append_slot(e, 'w', upper, VT_MOD_NONE, true, false, false);
            e->prev_key_was_w_mod = false;
            e->last_key_lower = 'w';
            maybe_restore_if_invalid_midword(e);
            return emit_diff(e, codepoint, true);
        }
    }

    e->prev_key_was_w_mod = false;

    /* 3. Circumflex keys: a -> â, e -> ê, o -> ô (and aaa->aa, eee->ee, ooo->oo) */
    if (ch == 'a' || ch == 'e' || ch == 'o') {
        bool escaped = (ch == 'a' && e->escaped_a) ||
                       (ch == 'e' && e->escaped_e) ||
                       (ch == 'o' && e->escaped_o);
        if (!escaped) {
            int match_idx = -1;
            for (int i = (int)e->slot_len - 1; i >= 0; --i) {
                if (!e->slots[i].literal_locked && e->slots[i].base == ch) {
                    match_idx = i;
                    break;
                }
            }
            if (match_idx >= 0) {
                vt_slot_t *m = &e->slots[match_idx];
                if (m->mod == VT_MOD_NONE) {
                    /* Only apply circumflex if it doesn't break an existing multi-vowel cluster
                       like 'hoa' + 'a' or 'quo' + 'o' unless u+o->uô */
                    bool allow_circ = true;
                    if (ch == 'a' && match_idx > 0 &&
                        e->slots[match_idx - 1].base == 'o' &&
                        !e->slots[match_idx - 1].literal_locked) {
                        allow_circ = false; /* oa + a is not oâ */
                    }
                    if (ch == 'o' && match_idx >= 1 &&
                        e->slots[match_idx - 1].base == 'q') {
                        allow_circ = false;
                    }
                    if (allow_circ) {
                        m->mod = VT_MOD_CIRCUMFLEX;
                        e->last_key_lower = (uint32_t)ch;
                        maybe_restore_if_invalid_midword(e);
                        return emit_diff(e, codepoint, false);
                    }
                } else if (m->mod == VT_MOD_CIRCUMFLEX) {
                    /* Triple-key undo (aaa -> aa, eee -> ee, ooo -> oo) */
                    m->mod = VT_MOD_NONE;
                    if (ch == 'a') e->escaped_a = true;
                    if (ch == 'e') e->escaped_e = true;
                    if (ch == 'o') e->escaped_o = true;
                    append_slot(e, ch, upper, VT_MOD_NONE, false, false, false);
                    e->last_key_lower = (uint32_t)ch;
                    lock_if_invalid_without_overwrite(e);
                    return emit_diff(e, codepoint, false);
                }
            }
        }
    }

    /* 4. 'd' -> 'đ' (and 'ddd' -> 'dd') */
    if (ch == 'd' && e->slot_len > 0 &&
        e->slots[0].base == 'd' && !e->slots[0].literal_locked && !e->escaped_d) {
        if (e->slots[0].mod == VT_MOD_NONE) {
            e->slots[0].mod = VT_MOD_STROKE;
            e->last_key_lower = 'd';
            maybe_restore_if_invalid_midword(e);
            return emit_diff(e, codepoint, false);
        } else if (e->slots[0].mod == VT_MOD_STROKE) {
            e->slots[0].mod = VT_MOD_NONE;
            e->escaped_d = true;
            append_slot(e, 'd', upper, VT_MOD_NONE, false, false, false);
            e->last_key_lower = 'd';
            lock_if_invalid_without_overwrite(e);
            return emit_diff(e, codepoint, false);
        }
    }

    /* 5. Tone keys (s, f, r, x, j) and tone clear (z) when a vowel exists */
    if (ch == 's' || ch == 'f' || ch == 'r' || ch == 'x' || ch == 'j' || ch == 'z') {
        int has_vowel = (vt_find_tone_index(e->slots, e->slot_len, e->cfg.orthography) >= 0);
        if (has_vowel) {
            if (ch == 'z') {
                if (e->tone != VT_TONE_NONE) {
                    e->tone = VT_TONE_NONE;
                    e->tone_locked = false;
                    e->last_key_lower = 'z';
                    return emit_diff(e, codepoint, false);
                }
                /* 'z' with no tone falls through as literal letter -> triggers English restore */
            } else if (!e->tone_locked) {
                vt_tone_t target = tone_for_key(ch);
                if (e->tone == target) {
                    /* Double-tone undo (ss, ff, rr, xx, jj) */
                    e->tone = VT_TONE_NONE;
                    e->tone_locked = true;
                    append_slot(e, ch, upper, VT_MOD_NONE, false, false, false);
                    e->last_key_lower = (uint32_t)ch;
                    maybe_restore_if_invalid_midword(e);
                    return emit_diff(e, codepoint, true);
                }
                e->tone = target;
                e->last_key_lower = (uint32_t)ch;
                maybe_restore_if_invalid_midword(e);
                return emit_diff(e, codepoint, false);
            }
        }
    }

    /* 6. Normal letter append */
    append_slot(e, ch, upper, VT_MOD_NONE, false, false, false);
    promote_uo_cluster_if_coda_present(e);
    e->last_key_lower = (uint32_t)ch;
    maybe_restore_if_invalid_midword(e);
    return emit_diff(e, codepoint, true);
}

uint32_t vt_engine_result_backspaces(const vt_engine_t *e) {
    return e ? e->result_backspaces : 0;
}

const char *vt_engine_result_text_utf8(const vt_engine_t *e) {
    return e ? e->result_text_utf8 : "";
}

const char *vt_engine_composed_word_utf8(const vt_engine_t *e) {
    return e ? e->composed_word_utf8 : "";
}

const char *vt_engine_raw_word_utf8(const vt_engine_t *e) {
    return e ? e->raw_word_utf8 : "";
}

bool vt_engine_has_active_word(const vt_engine_t *e) {
    return e && e->slot_len > 0;
}
