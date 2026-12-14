#ifndef VT_INTERNAL_H
#define VT_INTERNAL_H

#include "viet_telex_core.h"
#include <stddef.h>

#define VT_MAX_SLOTS 64
#define VT_MAX_RAW 64
#define VT_MAX_UTF8 256

typedef enum {
    VT_TONE_NONE = 0,
    VT_TONE_ACUTE = 1, /* sắc - s */
    VT_TONE_GRAVE = 2, /* huyền - f */
    VT_TONE_HOOK = 3,  /* hỏi - r */
    VT_TONE_TILDE = 4, /* ngã - x */
    VT_TONE_DOT = 5    /* nặng - j */
} vt_tone_t;

typedef enum {
    VT_MOD_NONE = 0,
    VT_MOD_CIRCUMFLEX = 1, /* â, ê, ô */
    VT_MOD_BREVE = 2,      /* ă */
    VT_MOD_HORN = 3,       /* ơ, ư */
    VT_MOD_STROKE = 4      /* đ */
} vt_mod_t;

typedef enum {
    VT_SYLLABLE_VALID = 0,        /* Complete valid Vietnamese syllable */
    VT_SYLLABLE_PREFIX_VALID = 1, /* Valid consonant/glide prefix so far (e.g., "tr", "qu", "gi") */
    VT_SYLLABLE_NEEDS_CODA = 2,   /* Nucleus requires a coda or missing tone on stop coda */
    VT_SYLLABLE_INVALID = 3       /* Phonotactically impossible in Vietnamese */
} vt_syllable_status_t;

typedef struct {
    char base;            /* lowercase ASCII 'a'..'z' or punctuation */
    bool upper;           /* original capitalization */
    vt_mod_t mod;         /* vowel/consonant diacritic */
    bool literal_locked;  /* true for escaped/literal 'w' or locked characters */
    bool synthetic_from_w;/* true if 'ư' originated from standalone 'w' or bracket */
    bool from_bracket;    /* true if originated from '[' or ']' */
} vt_slot_t;

struct vt_engine {
    vt_config_t cfg;

    vt_slot_t slots[VT_MAX_SLOTS];
    size_t slot_len;

    uint32_t raw_cp[VT_MAX_RAW];
    size_t raw_len;

    vt_tone_t tone;
    bool tone_locked;       /* true after double tone undo (ss, ff, rr, xx, jj) */
    vt_tone_t last_tone_key;/* tracks double-tone key */

    bool escaped_a;         /* aaa -> aa */
    bool escaped_e;         /* eee -> ee */
    bool escaped_o;         /* ooo -> oo */
    bool escaped_d;         /* ddd -> dd */
    bool escaped_w;         /* ww -> w */

    bool raw_locked;        /* true once restored to English or raw */
    uint32_t last_key_lower;
    bool prev_key_was_w_mod;/* true if the immediately preceding key was 'w' that modified a vowel */

    bool prev_word_was_english;
    char prev_word_raw[VT_MAX_RAW];
    size_t prev_word_raw_len;

    uint32_t rendered_cp[VT_MAX_SLOTS];
    size_t rendered_len;

    uint32_t result_backspaces;
    char result_text_utf8[VT_MAX_UTF8];
    char composed_word_utf8[VT_MAX_UTF8];
    char raw_word_utf8[VT_MAX_UTF8];
};

/* unicode_vn.c */
bool vt_is_ascii_vowel(char c);
bool vt_is_ascii_alpha(uint32_t cp);
char vt_ascii_tolower(uint32_t cp);
bool vt_ascii_isupper(uint32_t cp);
uint32_t vt_slot_to_codepoint(const vt_slot_t *slot, vt_tone_t tone);
size_t vt_utf32_to_utf8(const uint32_t *cp, size_t len, char *out, size_t out_cap);

/* phonology_vn.c */
vt_syllable_status_t vt_validate_syllable(const vt_slot_t *slots, size_t len,
                                          vt_tone_t tone,
                                          bool allow_foreign_consonants,
                                          size_t *out_init_end,
                                          size_t *out_nuc_end);
int vt_find_tone_index(const vt_slot_t *slots, size_t len,
                       vt_orthography_t ortho);
bool vt_is_english_context_word(const char *word, size_t len);
bool vt_is_english_w_conflict_word(const char *raw, size_t len, bool prev_english,
                                   const char *prev_raw, size_t prev_len);
bool vt_should_restore_ambiguous_word_at_space(const char *raw, size_t len);

#endif /* VT_INTERNAL_H */
