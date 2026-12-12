# 浏览器安装器

插上开发板，打开网页，点 Install：这就是 ESPHome 和 Home Assistant 用的「从浏览器烧录」流程（[ESP Web Tools](https://esphome.github.io/esp-web-tools/)，Apache-2.0，已内置在 `vendor/`）。桌面端需用 Chrome 或 Edge——它依赖 Web Serial，Safari 和 Firefox 没有这个能力。

> 中文页面由 [`index.zh.html`](index.zh.html) 模板生成。本分支的汉化层不改变烧录流程，只把页面文字译成中文。

## 构建上传文件夹

```
idf.py -B ~/.cache/pocket-tank/fw-build build     # 在 firmware/ 下（或任意 -B 目录）
tools/make_installer.py --lang zh                  # -> installer/dist/index.html（中文页面）
python3 -m http.server -d installer/dist 8765      # 本地检查 http://localhost:8765
```

不带 `--lang zh` 时生成的是原版英文页面（`index.html` 模板）。两个 HTML 都是**模板**，含 `{{VERSION}}`、`{{BOARDS}}` 等占位符，必须由 `make_installer.py` 填充后才能用。

> **为什么直接双击 `index.zh.html` 按钮没反应？** 因为模板里的 `{{BOARDS}}` 没有被替换，浏览器执行到 `const BOARDS = {{BOARDS}};` 会直接报语法错误，整段脚本失效，按钮自然点不动；而且 `file://` 不是安全上下文，Web Serial 本就不能用。一定要用上面的命令生成 `dist/index.html`，再通过 `localhost` 或 HTTPS 打开。

页面沿用 stratobuilds.com 的设计（`#f8f8f8` 背景、白色 / `#222` / 淡紫色 10px 圆角卡片、Google Fonts 的 Inter Tight 和 Roboto Mono、红色按钮）。只改页面时，重新运行 `make_installer.py --lang zh` 生成 `dist/index.html` 再上传即可——二进制文件和 `vendor/` 不受影响。

`installer/dist/` 就是全部内容：`index.html`、`manifest.json`、`manifest-erase.json`、`firmware/*.bin`（bootloader、分区表、app、模型）和 `vendor/`。manifest 里的偏移来自构建的 `flasher_args.json` 和 `firmware/partitions.csv`，页面会带上 git 版本号。该目录已被 gitignore：每次发版都要重新构建。

## 更新永不擦除（两个 manifest 和一处补丁）

鱼缸存档在 `0x9000` 的 NVS 里；四个分区分别位于 `0x0`、`0x8000`、`0x10000` 和 `0x290000`，所以只要原样写入这四个部分就不会动到存档，更新后鱼缸还在（`tools/flash.sh` 每天也是这么写的）。麻烦出在对话框上：ESP Web Tools 10.4.0 对没有 Improv 的设备，没有「安装但不擦除」的 manifest 选项。`new_install_prompt_erase: true` 会询问（复选框默认不勾），没有它的话对话框会无条件先擦除芯片。于是：

- `manifest.json`（红色按钮）带 `"never_erase": true`，`make_installer.py` 在组装时给复制过来的 `install-dialog-*.js` 打补丁：两处读取 `_startInstall(!0)`（擦除）的点击处理器改成 `_startInstall(!this._manifest.never_erase)`。如果处理器文本没有恰好出现两次，构建会明确报错，这样 vendor 升级就不会意外发布一个会擦除的页面。`vendor/` 本身保持原样。
- `manifest-erase.json`（「擦除开发板并全新安装」按钮）是同样的分区但带擦除询问，用于卡住的板子或想干净刷机的饲养员。设备上的重置（长按 BOOT，点玻璃）才是正常的重来方式，不需要网页。

固件侧的保证：`common/progression.c` 能加载任何更旧长度的存档（尾部只会追加），并把最早公开版本存档里唯一一次结构体中间插入（bubble_x，2026-09-14）归位；自 2026-09-29 起还能加载更新版本更长存档的头部，所以回退到旧版本也能保住鱼缸（新版本独有的尾部在旧版本里读默认值，等回到新版本再恢复）。保障手段：

- **存档布局锁**（progression.c）：对每个 save_t / fish_save_t 偏移、magic、NVS 名称和 NVS 大小预算（4000 B，计算写在注释里）做编译期断言。结构体中间插入字段、重命名 `tank`/`save`、或存档超出分区，都会在设备和模拟器上编译失败。
- **`sim/fishsim --selftest-saves`**：`sim/testdata/saves/` 里的每个存档（板子的、模拟器的、所有尾部都置位的）都会完整加载，并截断到每个旧版本的长度加载，逐字段与文件自身字节比对，保存后再比对一次；外加一个更新版本更长存档的回退场景。每个版本都应往那里加一份存档（其 README 说明了方法）。
- **`check_nvs_untouched`**（make_installer.py）：如果发布的分区表移动或调整了 nvs，或写入的任何分区与 `0x9000..0xF000` 重叠，安装器构建就会失败。
- **启动时不猜测就擦除**（main.c `nvs_start`）：只有完全无法挂载的 NVS（「无可用页」）才会被擦除，且擦除前先把原始副本写到未使用的 `storage` 分区头部（`esptool read_flash 0xA90000 0x6000`）；其他初始化错误都让鱼缸不保存地运行，不动 flash。存在但读不出的存档会关闭保存直到复位，因此不会被新鱼缸覆盖。

## 自我更新（GitHub Pages）

公开仓库的 `.github/workflows/installer.yml` 在每次推送到 `main` 且触及 `firmware/`、`common/`、`model/out/`、`installer/` 或组装脚本时，用 ESP-IDF v5.4.1 构建固件，运行 `tools/make_installer.py`，并部署到 **https://mediacutlet.github.io/pocket-tank/**。Pages 以 HTTPS 提供服务并带 `Access-Control-Allow-Origin: *`，所以 stratobuilds.com 上的副本把按钮指向那个 manifest：

```
tools/make_installer.py --manifest-url https://mediacutlet.github.io/pocket-tank/manifest.json --out /tmp/site
```

那份 `index.html` 连同它的 `vendor/esp-web-tools-<tag>/` 目录一起放在站点上——never-erase 补丁就在 vendor 的对话框 bundle 里。曾经出现过新 manifest 旁边留着旧 `vendor/`，导致每次安装都无提示擦除（09-11 那次上传，2026-09-18 发现），而主机把 `.js` 缓存一年，所以目录名现在带上打了补丁的对话框的哈希。一条命令即可构建、通过 ssh 上传（主机 `stratobuilds`）、清除 SiteGround 动态缓存并检查线上 URL：

```
pocket-tank/tools/publish_site_installer.sh
```

页面、内置 ESP Web Tools 或补丁有变化时就跑一次。页面加载时会抓取 manifest 并显示它将要实际烧录的版本和构建日期，所以推送到公开仓库就是整个发版步骤：不用上传，也不用清缓存。（手动失败的情况：Actions 跑红了——`gh run list --repo mediacutlet/pocket-tank`。）

## 托管

Web Serial 需要安全上下文，所以页面必须在 **HTTPS**（或 `localhost`）上。任何静态主机都行；manifest 和 `.bin` 文件必须能从页面源站获取（或带 CORS 头）。

**stratobuilds.com（Cloudflare 后面的 WordPress）：**把 `installer/dist/` 作为文件夹上传到 WordPress 旁边，例如 `public_html/pocket-tank/`，然后链接到 `https://stratobuilds.com/pocket-tank/`。作为普通文件夹它在 WordPress 之外，主题、缓存和安全插件都碰不到它。一次性要检查：

- 打开页面，按钮必须显示 *Install Pocket Tank*，而不是红色的不支持提示。如果一直不出现，是 Cloudflare 的 Rocket Loader 在改写 module script：把它排除在 `/pocket-tank/*` 之外（Configuration Rule），或关掉它。
- 浏览器网络标签里 `manifest.json` 和 `firmware/*.bin` 必须是 200。`.bin` 报 403 说明主机屏蔽了该类型：文件夹里的 `.htaccess` 会为 Apache/LiteSpeed 加上；nginx 则加 `types { application/octet-stream bin; }`。
- Cloudflare 默认缓存 `.bin` 和 `.js`。上传新构建后，清除 `/pocket-tank/*` 缓存（manifest 带版本号，所以缓存不刷新时页面会显示旧版本字符串）。

**GitHub Pages**（公开仓库）是另一个省事的选择：把 `dist/` 推到 `gh-pages` 分支或 `docs/installer/` 目录。Pages 提供 HTTPS 和 `Access-Control-Allow-Origin: *`，所以按钮甚至可以放在 WordPress 页面上（自定义 HTML 块里放 `<script type="module">` 标签和 `<esp-web-install-button manifest="https://...manifest.json">` 元素），而二进制文件留在 GitHub。

## 用户看到的是什么

点击 → 浏览器的串口选择框（`USB JTAG/serial debug unit`）→ *Install Pocket Tank* → 「是否安装 Pocket Tank <版本>？」→ 四个分区上的进度条 → *Installation complete*，然后开发板重启进入鱼缸：空板是全新的，用过的板子还是原来那个鱼缸。「重来」按钮会增加擦除询问（勾选 *Erase device*）。页面的「If something's off」一节覆盖了常见卡点：休眠的鱼缸会隐藏 USB 口（按 PWR）、插电时按住 BOOT 强制下载模式、Linux 组权限、只能充电的线，以及谨慎的用户可以可选地用 esptool 备份存档区。

## 验证情况

manifest 指定偏移处的 `dist/firmware/` 整套产物已用 `esptool.py write_flash` 写到真板（正是 ESP Web Tools 用同样文件做的操作），鱼缸正常启动；页面、manifest 和 vendor bundle 从本地服务器检查过。浏览器的串口选择框是原生对话框，所以点击那一步只能由人手动验证。
