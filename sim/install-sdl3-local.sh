#!/bin/bash
# 免 sudo 安装 SDL3 到项目本地目录（sim/local/），供模拟器编译使用。
# 用法：先下载 SDL3-<版本>.dmg，然后：
#   bash install-sdl3-local.sh /path/to/SDL3.dmg
#
# 做四件事：
#   1. 挂载 dmg，从 xcframework 中挑出 macOS 版 SDL3.framework 拷到 sim/local/
#      （不能挑 ios-arm64：那是 iPhone 的 arm64 库，Mac 上根本链接不了）
#   2. 建好 include/SDL3 头文件路径，使源码里的 #include <SDL3/SDL.h> 可用
#   3. 生成 sdl3.pc 和一个轻量 pkg-config 脚本（本机没装 pkg-config 也能编译）
#   4. 打印编译时需要设置的环境变量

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
cleanup() {
  if [ -d "$MP" ]; then
    hdiutil detach "$MP" -quiet >/dev/null 2>&1 || true
    rmdir "$MP" >/dev/null 2>&1 || true
  fi
}
trap cleanup EXIT
hdiutil attach "$DMG" -nobrowse -mountpoint "$MP" -quiet
echo "挂载点：$MP"

# xcframework 里同时有 macOS / iOS / tvOS  slices。模拟器是 Mac 程序，
# 必须选 macos-arm64_x86_64；选到 ios-arm64 会在链接时报架构不匹配。
FW=$(find "$MP" -maxdepth 4 -type d -path '*macos*/SDL3.framework' 2>/dev/null | head -1)
if [ -z "$FW" ]; then
  FW=$(find "$MP" -maxdepth 4 -type d -name 'SDL3.framework' 2>/dev/null | head -1)
  if [ -n "$FW" ]; then
    echo "警告：dmg 里没有明确的 macOS slice，正在使用：$FW" >&2
  fi
fi
if [ -z "$FW" ]; then
  echo "错误：dmg 里没找到 SDL3.framework" >&2
  exit 1
fi
echo "找到 macOS framework：$FW"
echo "架构：$(lipo -info "$FW/Versions/A/SDL3" 2>/dev/null || file "$FW/SDL3")"

echo "=== 2. 拷贝 framework 到 $LOCAL ==="
mkdir -p "$LOCAL"
rm -rf "$LOCAL/SDL3.framework"
cp -R "$FW" "$LOCAL/SDL3.framework"

# main.c 写的是 #include <SDL3/SDL.h>；framework 内部是 Headers/SDL.h，
# 所以建一个 include/SDL3 -> framework/Headers 的软链，对应 -I$LOCAL/include。
echo "=== 3. 生成头文件路径与 sdl3.pc ==="
mkdir -p "$LOCAL/include"
ln -sfn ../SDL3.framework/Headers "$LOCAL/include/SDL3"
# 版本化 framework 的 Info.plist 在 Versions/A/Resources/ 下（顶层没有）。
INFO_PLIST="$LOCAL/SDL3.framework/Resources/Info.plist"
if [ ! -f "$INFO_PLIST" ]; then
  INFO_PLIST=$(find "$LOCAL/SDL3.framework" -name Info.plist -type f | head -1)
fi
VERSION=$(plutil -extract CFBundleShortVersionString raw -o - "$INFO_PLIST" 2>/dev/null) || VERSION=""
if [[ ! "$VERSION" =~ ^[0-9]+(\.[0-9]+)*$ ]]; then
  VERSION="3.4.22"
fi

mkdir -p "$LOCAL/pkgconfig"
cat > "$LOCAL/pkgconfig/sdl3.pc" <<EOF
prefix=$LOCAL
libdir=\${prefix}
includedir=\${prefix}/include

Name: sdl3
Description: SDL3 macOS framework (local copy from official dmg)
Version: $VERSION
Libs: -F\${libdir} -framework SDL3 -Wl,-rpath,\${libdir}
Cflags: -I\${includedir} -DSDL_MAIN_HANDLED
EOF
echo "已生成：$LOCAL/pkgconfig/sdl3.pc"

# 本机没有 pkg-config，也不必为此装 brew：附带一个只解析 .pc 的极小实现。
echo "=== 4. 生成轻量 pkg-config ==="
mkdir -p "$LOCAL/bin"
cat > "$LOCAL/bin/pkg-config" <<'PYEOF'
#!/usr/bin/python3
"""Minimal pkg-config: enough for `pkg-config --cflags/--libs sdl3`.
Reads only .pc files from PKG_CONFIG_PATH (or ../pkgconfig next to this script)."""
import os
import re
import shlex
import sys

PC_DIR = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "pkgconfig")
SEARCH = [p for p in os.environ.get("PKG_CONFIG_PATH", PC_DIR).split(":") if p]

MODES = {"--cflags", "--libs", "--cflags-only-I", "--cflags-only-other",
         "--libs-only-L", "--libs-only-l", "--libs-only-other",
         "--modversion", "--exists", "--list-all"}

modes, packages, silent, variable = [], [], False, None
for arg in sys.argv[1:]:
    if arg in MODES:
        modes.append(arg)
    elif arg == "--silence-errors":
        silent = True
    elif arg.startswith("--variable="):
        variable = arg.split("=", 1)[1]
    elif arg.startswith("--"):
        pass  # --static, --define-variable=..., --print-errors, etc.
    else:
        packages.append(arg)


def find_pc(name):
    for directory in SEARCH:
        path = os.path.join(directory, name + ".pc")
        if os.path.isfile(path):
            return path
    return None


class Package:
    def __init__(self, path):
        self.vars, self.cflags, self.libs, self.version = {}, [], [], ""
        with open(path, encoding="utf-8") as handle:
            for raw in handle:
                line = raw.strip()
                if not line or line.startswith("#"):
                    continue
                match = re.match(r"^([A-Za-z_][A-Za-z0-9_]*)=(.*)$", line)
                if match:
                    self.vars[match.group(1)] = match.group(2).strip()
                    continue
                match = re.match(r"^(Version|Cflags|Libs):\s*(.*)$", line)
                if not match:
                    continue
                key, value = match.group(1), self.expand(match.group(2))
                if key == "Version":
                    self.version = value
                elif key == "Cflags":
                    self.cflags.extend(shlex.split(value))
                elif key == "Libs":
                    self.libs.extend(shlex.split(value))

    def expand(self, text):
        for _ in range(20):
            new = re.sub(r"\$\{([A-Za-z_][A-Za-z0-9_]*)\}",
                         lambda m: self.vars.get(m.group(1), ""), text)
            if new == text:
                break
            text = new
        return text


def filt(tokens, kind):
    if kind == "all":
        return tokens
    if kind == "I":
        return [t for t in tokens if t.startswith("-I")]
    if kind == "Cother":
        return [t for t in tokens if not t.startswith("-I")]
    if kind == "L":
        return [t for t in tokens if t.startswith("-L")]
    if kind == "l":
        return [t for t in tokens if t.startswith("-l")]
    if kind == "Lother":
        return [t for t in tokens if not t.startswith(("-L", "-l"))]
    return tokens


if "--list-all" in modes:
    for directory in SEARCH:
        for name in sorted(os.listdir(directory)):
            if name.endswith(".pc"):
                print(name[:-3])
    sys.exit(0)

if not packages:
    print("pkg-config: missing package name", file=sys.stderr)
    sys.exit(1)

pcs = []
for name in packages:
    path = find_pc(name)
    if not path:
        if not silent:
            print("Package '%s' was not found" % name, file=sys.stderr)
        sys.exit(1)
    pcs.append(Package(path))

if "--exists" in modes:
    sys.exit(0)
if "--modversion" in modes:
    print(" ".join(p.version for p in pcs))
    sys.exit(0)
if variable is not None:
    print(" ".join(p.vars.get(variable, "") for p in pcs))
    sys.exit(0)

cflags, libs = [], []
for p in pcs:
    cflags.extend(p.cflags)
    libs.extend(p.libs)

out = []
if not modes or any(m.startswith("--cflags") for m in modes):
    if "--cflags-only-I" in modes:
        out += filt(cflags, "I")
    elif "--cflags-only-other" in modes:
        out += filt(cflags, "Cother")
    else:
        out += filt(cflags, "all")
if not modes or any(m.startswith("--libs") for m in modes):
    if "--libs-only-L" in modes:
        out += filt(libs, "L")
    elif "--libs-only-l" in modes:
        out += filt(libs, "l")
    elif "--libs-only-other" in modes:
        out += filt(libs, "Lother")
    else:
        out += filt(libs, "all")
print(" ".join(out))
PYEOF
chmod +x "$LOCAL/bin/pkg-config"
echo "已生成：$LOCAL/bin/pkg-config"

# 自检：确保头文件与库都能被找到
"$LOCAL/bin/pkg-config" --exists sdl3 || { echo "错误：sdl3.pc 校验失败" >&2; exit 1; }
echo "pkg-config --cflags --libs sdl3 => $($LOCAL/bin/pkg-config --cflags --libs sdl3)"
test -f "$LOCAL/include/SDL3/SDL.h" || { echo "错误：SDL3/SDL.h 不可见" >&2; exit 1; }
echo "头文件可见：$LOCAL/include/SDL3/SDL.h"

cleanup
trap - EXIT

echo
echo "=== 完成 ==="
echo "编译模拟器时，在 sim/ 目录下执行："
echo "  export PATH=\"$LOCAL/bin:\$PATH\""
echo "  export PKG_CONFIG_PATH=\"$LOCAL/pkgconfig\""
echo "  export DYLD_FRAMEWORK_PATH=\"$LOCAL\""
echo "  make ZH=1 && ./fishsim"
echo
echo "（ZH=1 启用中文界面；去掉则为原版英文）"
