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
static const char *zh_lookup(const char *s) {
    if (!s) return s;
    int lo = 0, hi = ZH_TABLE_N - 1;
    while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        int c = strcmp(s, zh_table[mid].en);
        if (c == 0) return zh_table[mid].zh;
        if (c < 0) hi = mid - 1; else lo = mid + 1;
    }
    return s;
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
