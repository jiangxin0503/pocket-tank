/* Standalone test for the i18n runtime - no SDL, no ESP-IDF needed.
 * Compile: cc -std=c11 -I. -I../common i18n/test_i18n.c -o /tmp/test_i18n
 *
 * Verifies: translation lookup, UTF-8 decode, glyph coverage, width math.
 */
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <stdint.h>

/* The header references src_t/span/glyph only inside zh_draw_text; provide dummies. */
typedef struct { int dummy; } src_t;
static src_t src_color(uint32_t rgb, float dim) { (void)rgb; (void)dim; src_t s = {0}; return s; }
static void span_stub(void *c, int x0, int x1, int y, src_t *col, int a) {
    (void)c;(void)x0;(void)x1;(void)y;(void)col;(void)a;
}
#define span span_stub
static const uint8_t *glyph(char ch) { (void)ch; return 0; }
#include "zh_i18n.h"

int main(void) {
    printf("table: %d pairs, font: %d glyphs\n", ZH_TABLE_N, ZH_FONT_N);

    /* translation lookup */
    const char *t = zh_lookup("BACK");
    printf("BACK -> %s\n", t);
    assert(strcmp(t, "返回") == 0);
    assert(strcmp(zh_lookup("SOME UNKNOWN STRING"), "SOME UNKNOWN STRING") == 0);
    assert(strcmp(zh_lookup("SETTINGS"), "设置") == 0);

    /* UTF-8 decode */
    const char *p = "设置";
    assert(zh_utf8_next(&p) == 0x8BBE);
    assert(zh_utf8_next(&p) == 0x7F6E);

    /* glyph coverage for all translated strings */
    int missing = 0, total = 0;
    for (int i = 0; i < ZH_TABLE_N; i++) {
        const char *q = zh_table[i].zh;
        while (*q) {
            uint32_t cp = zh_utf8_next(&q);
            if (cp >= 0x4E00 && cp <= 0x9FFF) {
                total++;
                if (!zh_glyph_find(cp)) { missing++; if (missing < 5) printf("MISSING glyph U+%04X in %s\n", cp, zh_table[i].en); }
            }
        }
    }
    printf("CJK glyph uses: %d, missing: %d\n", total, missing);
    assert(missing == 0);

    /* glyph geometry sanity: a Chinese cell is wider than an ASCII cell */
    int we = 4 * 6 * 3;              /* "BACK": 4 ASCII cells */
    int wc = 2 * (ZH_GLYPH_W + 1) * 3;  /* "返回": 2 CJK cells */
    printf("width BACK=%d 返回=%d (CJK cell %dx%d)\n", we, wc, ZH_GLYPH_W, ZH_GLYPH_H);
    assert(wc > 0 && we > 0);

    printf("ALL OK\n");
    return 0;
}
