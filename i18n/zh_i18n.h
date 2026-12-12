/* zh_i18n.h - convenience wrapper for the Chinese localization runtime.
 *
 * Text drawing is inlined in render.c's draw_text()/text_w() so it can use
 * render.c's private span()/src_color()/glyph() primitives. This header only
 * supplies the data + lookup/decode helpers shared by render.c and update.c.
 */
#ifndef ZH_I18N_H
#define ZH_I18N_H
#include "zh_lookup.h"
#endif /* ZH_I18N_H */
