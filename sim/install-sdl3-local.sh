#!/bin/bash
# 免 sudo 安装 SDL3 到项目本地目录（sim/local/），供模拟器编译使用。
# 用法：先下载 SDL3-<版本>.dmg，然后：
#   bash install-sdl3-local.sh /path/to/SDL3.dmg
#
# 做三件事：
#   1. 挂载 dmg，把 SDL3.framework 拷到 sim/local/
#   2. 在 sim/local/pkgconfig/ 生成一个 sdl3.pc
#   3. 打印编译时需要设置的环境变量

set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
LOCAL="$HERE/local"
DMG="${1:-/tmp/SDL3.dmg}"

if [ ! -f "$DMG" ]; then
  echo "错误：找不到 dmg 文件：$DMG" >&2
  echo "用法：bash $0 /path/to/SDL3.dmg" >&2
  exit 1
fi

echo "=== 1. 挂载 dmg ==="
MP=$(mktemp -d /tmp/sdl3mount.XXXXXX)
hdiutil attach "$DMG" -nobrowse -mountpoint "$MP" -quiet
echo "挂载点：$MP"
echo "dmg 内容："
ls -la "$MP"

# 找到 framework（可能在根目录或子目录）
FW=$(find "$MP" -maxdepth 3 -name 'SDL3.framework' -type d | head -1)
if [ -z "$FW" ]; then
  echo "错误：dmg 里没找到 SDL3.framework" >&2
  hdiutil detach "$MP" -quiet
  exit 1
fi
echo "找到 framework：$FW"

echo "=== 2. 拷贝 framework 到 $LOCAL ==="
mkdir -p "$LOCAL"
rm -rf "$LOCAL/SDL3.framework"
cp -R "$FW" "$LOCAL/SDL3.framework"

echo "=== 3. 生成 sdl3.pc ==="
mkdir -p "$LOCAL/pkgconfig"
cat > "$LOCAL/pkgconfig/sdl3.pc" <<EOF
prefix=$LOCAL
libdir=\${prefix}
includedir=\${prefix}

Name: sdl3
Description: SDL3 (local copy from official dmg)
Version: 3.4.22
Libs: -F\${libdir} -framework SDL3
Cflags: -I\${includedir}/SDL3.framework/Headers -DSDL_MAIN_HANDLED
EOF
echo "已生成：$LOCAL/pkgconfig/sdl3.pc"

hdiutil detach "$MP" -quiet
echo "卸载挂载点完成"

echo
echo "=== 完成 ==="
echo "编译模拟器时，在 sim/ 目录下执行："
echo "  export PKG_CONFIG_PATH=\"$LOCAL/pkgconfig\""
echo "  export DYLD_FRAMEWORK_PATH=\"$LOCAL\""
echo "  make ZH=1 && ./fishsim"
echo
echo "（ZH=1 启用中文界面；去掉则为原版英文）"
