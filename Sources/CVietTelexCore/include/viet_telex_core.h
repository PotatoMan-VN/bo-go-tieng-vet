#ifndef VIET_TELEX_CORE_H
#define VIET_TELEX_CORE_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Controls how the letter 'w'/'W' behaves while typing Vietnamese in Telex.
 */
typedef enum {
    /**
     * Smart W (Default):
     * - Standalone / initial / post-consonant / post-e,i,y 'w' outputs literal 'w'
     *   (e.g., w -> w, www -> www, web -> web, wifi -> wifi, new -> new, swift -> swift).
     * - Vowel modifiers work naturally: aw -> a breve, ow -> o horn, uw -> u horn, uow -> uo horn.
     * - Double 'w' (ww) after a vowel modifier undoes it and outputs literal 'w'
     *   (aww -> aw, oww -> ow, uww -> uw, uoww -> uow, uwoww -> uow).
     * - Automatic English 'w'-word restoration when phonotactically invalid or English bigram context.
     */
    VT_W_MODE_SMART = 0,

    /**
     * Classic Telex W:
     * - Standalone or initial 'w' produces 'ư' (ws -> ứ, wf -> ừ, ww -> w).
     * - Auto-restoration still protects English words (web, wifi, new) when enabled.
     */
    VT_W_MODE_CLASSIC = 1,

    /**
     * Strict Prefix W:
     * - 'w' only modifies an immediately preceding 'a', 'o', or 'u' (aw, ow, uw, uow).
     * - Never transforms standalone 'w' and never applies delayed horn across codas.
     */
    VT_W_MODE_PREFIX_ONLY = 2
} vt_w_mode_t;

/**
 * Tone placement style for open two-vowel syllables (oa, oe, uy).
 */
typedef enum {
    VT_ORTHO_MODERN = 0,      /* hoà, hoẻ, thuý */
    VT_ORTHO_TRADITIONAL = 1  /* hòa, khỏe, thúy */
} vt_orthography_t;

/**
 * Action returned by vt_engine_feed_key / vt_engine_feed_literal_w / vt_engine_escape_to_raw.
 */
typedef enum {
    /**
     * Let the OS / host app process the physical key normally (0 synthetic events needed).
     */
    VT_ACTION_PASSTHROUGH = 0,

    /**
     * Consume the physical key, send vt_engine_result_backspaces(e) Backspace strokes,
     * then insert vt_engine_result_text_utf8(e).
     */
    VT_ACTION_REPLACE = 1,

    /**
     * Consume the physical key without emitting backspaces or text.
     */
    VT_ACTION_CONSUME_ONLY = 2
} vt_action_t;

/**
 * Engine configuration. No fixed-size array fields for clean Swift Clang bridging.
 */
typedef struct {
    bool enabled;
    vt_w_mode_t w_mode;
    vt_orthography_t orthography;
    bool auto_restore_english;
    bool bracket_telex;             /* '[' -> ơ, ']' -> ư when enabled (default: false) */
    bool allow_foreign_consonants;  /* allow f, j, w, z as initial consonants (default: false) */
    bool quick_telex;               /* cc->ch, gg->gi, kk->kh, nn->ng, pp->ph, qq->qu, tt->th */
} vt_config_t;

typedef struct vt_engine vt_engine_t;

vt_engine_t *vt_engine_create(void);
void vt_engine_destroy(vt_engine_t *e);

void vt_engine_get_default_config(vt_config_t *cfg);
void vt_engine_set_config(vt_engine_t *e, const vt_config_t *cfg);
vt_config_t vt_engine_get_config(const vt_engine_t *e);

/**
 * Resets the active word composition buffer (e.g., on mouse click, arrow keys, focus switch).
 */
void vt_engine_reset(vt_engine_t *e);

/**
 * Feeds a single key event to the engine.
 * - Pass is_backspace=true (with codepoint=0 or 8) for Backspace.
 * - Pass ASCII/Unicode codepoint (e.g., 'a'..'z', 'A'..'Z', ' ', '.', '\n', '[', ']') otherwise.
 */
vt_action_t vt_engine_feed_key(vt_engine_t *e, uint32_t codepoint, bool is_backspace);

/**
 * Inserts a literal, modifier-locked 'w' or 'W' (used for Option+W / Option+Shift+W).
 */
vt_action_t vt_engine_feed_literal_w(vt_engine_t *e, bool uppercase);

/**
 * Reverts the active composed Vietnamese word back to its raw ASCII keystrokes (Esc key undo).
 * Returns VT_ACTION_PASSTHROUGH if there is nothing modified to undo.
 */
vt_action_t vt_engine_escape_to_raw(vt_engine_t *e);

/**
 * Result accessors for the most recent feed/escape call.
 * Pointers remain valid until the next mutating call on the same engine.
 */
uint32_t vt_engine_result_backspaces(const vt_engine_t *e);
const char *vt_engine_result_text_utf8(const vt_engine_t *e);
const char *vt_engine_composed_word_utf8(const vt_engine_t *e);
const char *vt_engine_raw_word_utf8(const vt_engine_t *e);
bool vt_engine_has_active_word(const vt_engine_t *e);

#ifdef __cplusplus
}
#endif

#endif /* VIET_TELEX_CORE_H */
