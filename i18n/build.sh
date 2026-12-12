#!/bin/bash
# Rebuild the Chinese localization assets from zh.json and verify them.
set -e
cd "$(dirname "$0")"
echo "[1/4] regenerating translation table..."
python3 gentable.py
echo "[2/4] regenerating 12x12 glyph font..."
python3 fontgen.py
echo "[3/4] verifying runtime logic..."
cc -std=c11 -I. test_i18n.c -o /tmp/pt_zh_test
/tmp/pt_zh_test
echo "[4/4] verifying render.c + update.c compile with and without PT_ZH..."
cd ..
cc -std=c11 -O0 -DPT_ZH=1 -I common -I common/llm -I i18n -c common/render.c -o /tmp/pt_render_zh.o
cc -std=c11 -O0 -DPT_ZH=1 -I common -I common/llm -I i18n -c common/update.c -o /tmp/pt_update_zh.o
cc -std=c11 -O0 -I common -I common/llm -I i18n -c common/render.c -o /tmp/pt_render.o
cc -std=c11 -O0 -I common -I common/llm -I i18n -c common/update.c -o /tmp/pt_update.o
echo "ALL OK - Chinese localization assets are up to date."
