/* zh_lookup.h - translation lookup + UTF-8 helpers (no render dependencies).
 * Safe to include from any translation unit. Generated tables only.
 */
#ifndef ZH_LOOKUP_H
#define ZH_LOOKUP_H

#include <string.h>
#include <stdint.h>
#include "zh_table.h"
#include "zh_font.h"

/* Binary search over the sorted English->Chinese table. Returns the original
 * pointer when not found, so callers render English unchanged. */
static const char *zh_table_find(const char *s) {
    if (!s) return s;
    int lo = 0, hi = ZH_TABLE_N - 1;
    while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        int c = strcmp(s, zh_table[mid].en);
        if (c == 0) return zh_table[mid].zh;
        if (c < 0) hi = mid - 1; else lo = mid + 1;
    }
    return 0;
}

/* Many UI strings are built with snprintf, e.g. "%d OF %d SO FAR" becomes
 * "1 OF 12 SO FAR". Those never match the table literally. Normalize every
 * decimal run to '#', look up the template, then substitute the numbers back
 * into the Chinese string ("目前 1/12"). Result lives in a static buffer:
 * draw_text()/text_w() consume it immediately and never nest a second lookup.
 * Returns the original pointer when there is no match (English unchanged). */
static const char *zh_lookup(const char *s) {
    if (!s) return s;
    const char *hit = zh_table_find(s);
    if (hit) return hit;

    char key[128];
    const char *nums[8];
    int nnum = 0, klen = 0;
    const char *p = s;
    while (*p && klen < (int)sizeof(key) - 4) {
        if (*p >= '0' && *p <= '9') {
            const char *start = p;
            while (*p >= '0' && *p <= '9') p++;
            if (nnum < 8) nums[nnum++] = start;
            key[klen++] = '#';  /* whole decimal run collapses to one '#' */
        } else {
            key[klen++] = *p++;
        }
    }
    key[klen] = 0;
    if (nnum == 0) return s;

    const char *tpl = zh_table_find(key);
    if (!tpl) return s;

    /* number spans, in order, with their lengths */
    int lens[8];
    const char *q = s;
    for (int i = 0; i < nnum; i++) {
        while (*q && !(*q >= '0' && *q <= '9')) q++;
        const char *st = q;
        while (*q >= '0' && *q <= '9') q++;
        lens[i] = (int)(q - st);
    }

    static char out[256];
    int o = 0, ni = 0;
    for (const char *t = tpl; *t && o < (int)sizeof(out) - 1; t++) {
        if (*t == '#' && ni < nnum) {
            for (int j = 0; j < lens[ni] && o < (int)sizeof(out) - 1; j++)
                out[o++] = nums[ni][j];
            ni++;
        } else {
            out[o++] = *t;
        }
    }
    out[o] = 0;
    return out;
}

/* Decode one UTF-8 codepoint at *p, advance *p. 0 on invalid byte. */
static uint32_t zh_utf8_next(const char **p) {
    const unsigned char *s = (const unsigned char *)*p;
    uint32_t cp; int n;
    if (s[0] < 0x80) { *p = (const char *)(s + 1); return s[0]; }
    else if ((s[0] & 0xE0) == 0xC0) { cp = s[0] & 0x1F; n = 2; }
    else if ((s[0] & 0xF0) == 0xE0) { cp = s[0] & 0x0F; n = 3; }
    else if ((s[0] & 0xF8) == 0xF0) { cp = s[0] & 0x07; n = 4; }
    else { *p = (const char *)(s + 1); return 0; }
    for (int i = 1; i < n; i++) {
        if ((s[i] & 0xC0) != 0x80) { *p = (const char *)(s + 1); return 0; }
        cp = (cp << 6) | (s[i] & 0x3F);
    }
    *p = (const char *)(s + n);
    return cp;
}

/* Find a glyph's 24-byte bitmap by codepoint (binary search). */
static const unsigned char *zh_glyph_find(uint32_t cp) {
    int lo = 0, hi = ZH_FONT_N - 1;
    while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        uint32_t v = zh_codepoints[mid];
        if (cp == v) return zh_glyphs[mid];
        if (cp < v) hi = mid - 1; else lo = mid + 1;
    }
    return 0;
}

#endif /* ZH_LOOKUP_H */
