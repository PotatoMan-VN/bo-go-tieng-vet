#include "viet_telex_core.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_total = 0;
static int g_failed = 0;

/* Decodes a UTF-8 buffer into UTF-32 codepoints */
static size_t utf8_to_utf32(const char *s, uint32_t *out, size_t max_out) {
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
        } else if ((*p & 0xF8u) == 0xF0u) {
            cp = (uint32_t)(*p++ & 0x07u) << 18;
            if ((*p & 0xC0u) == 0x80u) cp |= (uint32_t)(*p++ & 0x3Fu) << 12;
            if ((*p & 0xC0u) == 0x80u) cp |= (uint32_t)(*p++ & 0x3Fu) << 6;
            if ((*p & 0xC0u) == 0x80u) cp |= (uint32_t)(*p++ & 0x3Fu);
        } else {
            p++;
            continue;
        }
        out[n++] = cp;
    }
    return n;
}

static size_t utf32_to_utf8_buf(const uint32_t *cp, size_t len, char *out, size_t cap) {
    size_t pos = 0;
    for (size_t i = 0; i < len; ++i) {
        uint32_t c = cp[i];
        if (c <= 0x7Fu) {
            if (pos + 1 >= cap) break;
            out[pos++] = (char)c;
        } else if (c <= 0x7FFu) {
            if (pos + 2 >= cap) break;
            out[pos++] = (char)(0xC0u | (c >> 6));
            out[pos++] = (char)(0x80u | (c & 0x3Fu));
        } else if (c <= 0xFFFFu) {
            if (pos + 3 >= cap) break;
            out[pos++] = (char)(0xE0u | (c >> 12));
            out[pos++] = (char)(0x80u | ((c >> 6) & 0x3Fu));
            out[pos++] = (char)(0x80u | (c & 0x3Fu));
        } else {
            if (pos + 4 >= cap) break;
            out[pos++] = (char)(0xF0u | (c >> 18));
            out[pos++] = (char)(0x80u | ((c >> 12) & 0x3Fu));
            out[pos++] = (char)(0x80u | ((c >> 6) & 0x3Fu));
            out[pos++] = (char)(0x80u | (c & 0x3Fu));
        }
    }
    out[pos] = '\0';
    return pos;
}

/* Simulates a real OS text editor buffer applying every PASSTHROUGH / REPLACE step */
static void simulate_typing_with_cfg(const vt_config_t *cfg, const char *keys,
                                     char *out_buf, size_t out_cap) {
    vt_engine_t *e = vt_engine_create();
    vt_engine_set_config(e, cfg);

    uint32_t screen[4096];
    size_t slen = 0;

    for (size_t i = 0; keys[i] != '\0'; ++i) {
        unsigned char k = (unsigned char)keys[i];
        vt_action_t act;
        if (k == '\b') {
            act = vt_engine_feed_key(e, 0, true);
            if (act == VT_ACTION_PASSTHROUGH) {
                if (slen > 0) slen--;
            } else if (act == VT_ACTION_REPLACE) {
                uint32_t bs = vt_engine_result_backspaces(e);
                while (bs > 0 && slen > 0) {
                    slen--;
                    bs--;
                }
                uint32_t add[256];
                size_t add_len = utf8_to_utf32(vt_engine_result_text_utf8(e), add, 256);
                for (size_t j = 0; j < add_len && slen < 4096; ++j) {
                    screen[slen++] = add[j];
                }
            }
        } else if (k == 0x1B) { /* Esc */
            act = vt_engine_escape_to_raw(e);
            if (act == VT_ACTION_REPLACE) {
                uint32_t bs = vt_engine_result_backspaces(e);
                while (bs > 0 && slen > 0) {
                    slen--;
                    bs--;
                }
                uint32_t add[256];
                size_t add_len = utf8_to_utf32(vt_engine_result_text_utf8(e), add, 256);
                for (size_t j = 0; j < add_len && slen < 4096; ++j) {
                    screen[slen++] = add[j];
                }
            }
        } else if (k == 0x17) { /* Ctrl/Option+W sentinel for tests: lowercase literal w */
            act = vt_engine_feed_literal_w(e, false);
            if (act == VT_ACTION_PASSTHROUGH) {
                if (slen < 4096) screen[slen++] = 'w';
            } else if (act == VT_ACTION_REPLACE) {
                uint32_t bs = vt_engine_result_backspaces(e);
                while (bs > 0 && slen > 0) { slen--; bs--; }
                uint32_t add[256];
                size_t add_len = utf8_to_utf32(vt_engine_result_text_utf8(e), add, 256);
                for (size_t j = 0; j < add_len && slen < 4096; ++j) screen[slen++] = add[j];
            }
        } else {
            act = vt_engine_feed_key(e, (uint32_t)k, false);
            if (act == VT_ACTION_PASSTHROUGH) {
                if (slen < 4096) screen[slen++] = (uint32_t)k;
            } else if (act == VT_ACTION_REPLACE) {
                uint32_t bs = vt_engine_result_backspaces(e);
                while (bs > 0 && slen > 0) {
                    slen--;
                    bs--;
                }
                uint32_t add[256];
                size_t add_len = utf8_to_utf32(vt_engine_result_text_utf8(e), add, 256);
                for (size_t j = 0; j < add_len && slen < 4096; ++j) {
                    screen[slen++] = add[j];
                }
            }
        }
    }

    utf32_to_utf8_buf(screen, slen, out_buf, out_cap);
    vt_engine_destroy(e);
}

static void check_case(const char *label, const vt_config_t *cfg,
                       const char *input, const char *expected) {
    char actual[4096];
    simulate_typing_with_cfg(cfg, input, actual, sizeof(actual));
    g_total++;
    if (strcmp(actual, expected) != 0) {
        g_failed++;
        fprintf(stderr, "FAIL [%s]: input=\"%s\"\n  expected: \"%s\"\n  actual:   \"%s\"\n",
                label, input, expected, actual);
    }
}

static void test_core_vietnamese_vowels_and_tones(void) {
    vt_config_t cfg;
    vt_engine_get_default_config(&cfg);

    /* Basic vowels, circumflex, đ, and 6 tones */
    check_case("tones_a", &cfg, "a as af ar ax aj", "a á à ả ã ạ");
    check_case("tones_aw", &cfg, "awn awns awnf awnr awnx awnj", "ăn ắn ằn ẳn ẵn ặn");
    check_case("tones_aa", &cfg, "aan aans aanf aanr aanx aanj", "ân ấn ần ẩn ẫn ận");
    check_case("tones_ee", &cfg, "ee ees eef eer eex eej", "ê ế ề ể ễ ệ");
    check_case("tones_oo", &cfg, "oo oos oof oor oox ooj", "ô ố ồ ổ ỗ ộ");
    check_case("tones_ow", &cfg, "ow ows owf owr owx owj", "ơ ớ ờ ở ỡ ợ");
    check_case("tones_uw", &cfg, "uw uws uwf uwr uwx uwj", "ư ứ ừ ử ữ ự");
    check_case("dd_words", &cfg, "ddi dduowngf ddaats ddeem ddooj", "đi đường đất đêm độ");
    check_case("tone_clear_z", &cfg, "tieengsz dduowcjz", "tiêng đươc");

    /* Free-order typing */
    check_case("free_order_tieng", &cfg, "tieengs tieesng tieseng", "tiếng tiếng tiếng");
    check_case("free_order_toan", &cfg, "toans tosan", "toán toán");
    check_case("free_order_duoc", &cfg, "dduowcj dduocwj", "được được");
    check_case("free_order_truong", &cfg, "truwowngf truwongf truowngf", "trường trường trường");
    check_case("uo_diphthongs", &cfg, "uwowcs muowif ruowuj ruwowuj", "ước mười rượu rượu");
    check_case("special_uow", &cfg, "quow thuowr huow huowng", "quơ thuở huơ hương");

    /* Uppercase preservation */
    check_case("uppercase_vn", &cfg, "VIEEJT NAM DDUOWCJ TRUWOWNGF", "VIỆT NAM ĐƯỢC TRƯỜNG");
    check_case("titlecase_vn", &cfg, "Tieengs Vieejt", "Tiếng Việt");

    /* gi & qu edge cases */
    check_case("gi_qu_edges", &cfg, "giaf gif ginf gieengs giuwx quaf quys quyeets", "già gì gìn giếng giữ quà quý quyết");
    check_case("quyet_and_gi_shift", &cfg, "quyeets gif gifas", "quyết gì giá");
    check_case("gi_to_gia", &cfg, "gifa ginf", "già gìn");
    check_case("qu_words", &cfg, "quaf quys quoocs quow quynhf quyts", "quà quý quốc quơ quỳnh quýt");

    /* Modern vs Traditional orthography */
    check_case("ortho_modern", &cfg, "hofa hoef thuyf thuys hofan", "hoà hoè thuỳ thuý hoàn");
    cfg.orthography = VT_ORTHO_TRADITIONAL;
    check_case("ortho_trad", &cfg, "hofa hoef thuyf thuys hofan", "hòa hòe thùy thúy hoàn");
}

static void test_smart_w_feature(void) {
    vt_config_t cfg;
    vt_engine_get_default_config(&cfg);
    cfg.w_mode = VT_W_MODE_SMART;

    /* Standalone, initial, post-consonant, post-e/i/y literal w */
    check_case("smart_w_standalone", &cfg, "w W www www.apple.com", "w W www www.apple.com");
    check_case("smart_w_initial", &cfg, "web wifi window wasd wow wee", "web wifi window wasd wow wee");
    check_case("smart_w_post_cons_eiy", &cfg, "new view review swift two twice", "new view review swift two twice");

    /* Vietnamese w vowel transforms */
    check_case("smart_w_vn_vowels", &cfg, "awn trawng mow thowif tuw nhuw dduowcj truwowngf",
               "ăn trăng mơ thời tư như được trường");

    /* Double-w (ww) universal escapes */
    check_case("smart_w_ww_escapes", &cfg, "aww oww uww uoww uwoww noww",
               "aw ow uw uow uow now");

    /* Option+W literal w sentinel (\x17) */
    check_case("option_w_literal", &cfg, "a\x17 o\x17 u\x17", "aw ow uw");

    /* Non-VN clusters with w */
    check_case("smart_w_non_vn_clusters", &cfg, "show flow know browser draw sweet",
               "show flow know browser draw sweet");

    /* Auto-restore with auto_restore_english = false for raw showw -> show */
    vt_config_t raw_cfg = cfg;
    raw_cfg.auto_restore_english = false;
    check_case("ww_showw_no_autorestore", &raw_cfg, "showw", "show");

    /* Mid-word phonotactic violations */
    check_case("smart_w_midword_restore", &cfg,
               "power tower flower download await away aware awesome awkward",
               "power tower flower download await away aware awesome awkward");

    /* Word-end open-ă violations */
    check_case("smart_w_wordend_aw", &cfg, "raw law saw paw ", "raw law saw paw ");

    /* Bigram English context vs Vietnamese preservation */
    check_case("smart_w_en_bigrams", &cfg,
               "right now , scroll down , go down , see how , in town ",
               "right now , scroll down , go down , see how , in town ");
    check_case("smart_w_vn_phrases", &cfg,
               "cais now , uwowcs mow , quar bow , how luwar , coo ddown ",
               "cái nơ , ước mơ , quả bơ , hơ lửa , cô đơn ");
}

static void test_classic_and_prefix_w_modes(void) {
    vt_config_t cfg;
    vt_engine_get_default_config(&cfg);
    cfg.w_mode = VT_W_MODE_CLASSIC;

    check_case("classic_w_basic", &cfg, "w ws wf wr wx wj ww", "ư ứ ừ ử ữ ự w");
    check_case("classic_w_autorestore", &cfg, "web wifi new", "web wifi new");

    cfg.w_mode = VT_W_MODE_PREFIX_ONLY;
    check_case("prefix_w_basic", &cfg, "w awn ow uw tuw web mangw", "w ăn ơ ư tư web mangw");
}

static void test_mixed_english_and_fixes(void) {
    vt_config_t cfg;
    vt_engine_get_default_config(&cfg);

    /* Common mixed developer/English words */
    check_case("mixed_dev_words", &cfg,
               "fix text next export string refresh claude array[0] off pass error sorry coffee",
               "fix text next export string refresh claude array[0] off pass error sorry coffee");

    /* Double-key undo */
    check_case("double_key_undo", &cfg, "aaa eee ooo ddd xooonge", "aa ee oo dd xooonge");
    check_case("double_key_xoong", &cfg, "xooong", "xoong");

    vt_config_t no_restore = cfg;
    no_restore.auto_restore_english = false;
    check_case("double_tone_undo_no_restore", &no_restore, "tass taff", "tas taf");

    /* Enter key preserves what is on screen; Space triggers word-end restoration */
    check_case("enter_preserves_screen", &cfg, "raw\nraw ", "ră\nraw ");

    /* Esc undo reverts modified word to raw keystrokes */
    check_case("esc_undo", &cfg, "vieejt\x1B raw\x1B", "vieejt raw");

    /* Backspace editing */
    check_case("backspace_tieng", &cfg, "tieengs\b", "tiến");
    check_case("backspace_tieng_retype", &cfg, "tieengs\b\bf", "tiề");
    check_case("backspace_gia_to_gi", &cfg, "giaf\b", "gì");
    check_case("backspace_ho_to_h", &cfg, "hof\b", "h");

    /* Bracket Telex toggle */
    cfg.bracket_telex = true;
    check_case("bracket_telex_on", &cfg, "[ ] [[ ]] ddu[cj", "ơ ư [ ] được");

    /* Quick Telex toggle */
    cfg.bracket_telex = false;
    cfg.quick_telex = true;
    check_case("quick_telex_on", &cfg, "ccaof ggaf kkoong nnuwowif ppongf qqas ttoong",
               "chào già không người phòng quá thông");

    cfg.quick_telex = false;
    check_case("coda_ch_nh_words", &cfg, "thichs lichj leechj khueechs huynhf huychj",
               "thích lịch lệch khuếch huỳnh huỵch");
}

static void test_minimal_prefix_diff(void) {
    vt_engine_t *e = vt_engine_create();

    /* "dduowcj" should produce minimal backspaces */
    vt_action_t a1 = vt_engine_feed_key(e, 'd', false); /* "d" -> passthrough */
    vt_action_t a2 = vt_engine_feed_key(e, 'd', false); /* "đ" -> bs 1, "đ" */
    uint32_t bs2 = vt_engine_result_backspaces(e);
    vt_action_t a3 = vt_engine_feed_key(e, 'u', false); /* "đu" -> passthrough */
    vt_action_t a4 = vt_engine_feed_key(e, 'o', false); /* "đuo" -> passthrough */
    vt_action_t a5 = vt_engine_feed_key(e, 'w', false); /* "đươ" -> bs 2, "ươ" */
    uint32_t bs5 = vt_engine_result_backspaces(e);
    vt_action_t a6 = vt_engine_feed_key(e, 'c', false); /* "đươc" -> passthrough */
    vt_action_t a7 = vt_engine_feed_key(e, 'j', false); /* "được" -> bs 2, "ợc" */
    uint32_t bs7 = vt_engine_result_backspaces(e);

    g_total++;
    if (a1 != VT_ACTION_PASSTHROUGH ||
        a2 != VT_ACTION_REPLACE || bs2 != 1 ||
        a3 != VT_ACTION_PASSTHROUGH ||
        a4 != VT_ACTION_PASSTHROUGH ||
        a5 != VT_ACTION_REPLACE || bs5 != 2 ||
        a6 != VT_ACTION_PASSTHROUGH ||
        a7 != VT_ACTION_REPLACE || bs7 != 2 ||
        strcmp(vt_engine_composed_word_utf8(e), "được") != 0 ||
        strcmp(vt_engine_raw_word_utf8(e), "dduowcj") != 0) {
        g_failed++;
        fprintf(stderr, "FAIL [minimal_diff]: unexpected diff steps (bs2=%u bs5=%u bs7=%u word=%s)\n",
                bs2, bs5, bs7, vt_engine_composed_word_utf8(e));
    }

    vt_engine_destroy(e);
}

static void test_extra_edge_cases(void) {
    vt_config_t cfg;
    vt_engine_get_default_config(&cfg);

    /* URLs and developer symbols */
    check_case("urls_and_paths", &cfg,
               "https://www.apple.com/swift?view=new&flow=raw ",
               "https://www.apple.com/swift?view=new&flow=raw ");

    /* Sentence boundary resets English bigram context so 'nơ' works in new sentence */
    check_case("sentence_resets_bigram", &cfg,
               "right now . now ",
               "right now . nơ ");

    /* Backspace inside raw-locked English word */
    check_case("backspace_raw_locked", &cfg, "show\b\bow", "show");

    /* Disabled engine passes through verbatim */
    cfg.enabled = false;
    check_case("disabled_passthrough", &cfg, "tieengs vieejt dduowcj", "tieengs vieejt dduowcj");

    /* Uppercase Option+W literal W */
    vt_engine_t *e = vt_engine_create();
    vt_engine_feed_key(e, 'A', false);
    vt_action_t act = vt_engine_feed_literal_w(e, true);
    g_total++;
    if (act != VT_ACTION_PASSTHROUGH ||
        strcmp(vt_engine_composed_word_utf8(e), "AW") != 0 ||
        !vt_engine_has_active_word(e)) {
        g_failed++;
        fprintf(stderr, "FAIL [option_shift_w]: got \"%s\"\n", vt_engine_composed_word_utf8(e));
    }
    vt_engine_reset(e);
    g_total++;
    if (vt_engine_has_active_word(e)) {
        g_failed++;
        fprintf(stderr, "FAIL [engine_reset]: expected empty active word after reset\n");
    }
    vt_engine_destroy(e);
}

int main(void) {
    test_core_vietnamese_vowels_and_tones();
    test_smart_w_feature();
    test_classic_and_prefix_w_modes();
    test_mixed_english_and_fixes();
    test_minimal_prefix_diff();
    test_extra_edge_cases();

    printf("test_viet_telex: %d/%d checks passed\n", g_total - g_failed, g_total);
    return (g_failed == 0) ? 0 : 1;
}
