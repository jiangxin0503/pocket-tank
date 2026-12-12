# pocket-tank 简体中文汉化层

本目录为 [pocket-tank](https://github.com/mediacutlet/pocket-tank) 提供简体中文汉化。设计原则是**不改动上游的字符串字面量和布局代码**，而是在渲染边界做运行时翻译，因此上游更新时冲突最小、随时可回退。

## 本地位置与分支

- **本地仓库**：`/Users/jiangxin/WorkBuddy/2026-12-09-21-40-09/pocket-tank`
- **汉化分支**：`zh-cn`（从 `main` 创建，所有汉化成果都在此分支；`main` 保持上游原样）
- 用 VSCode 打开：`code /Users/jiangxin/WorkBuddy/2026-12-09-21-40-09/pocket-tank`

中文文件一览：

| 文件 | 内容 |
|---|---|
| `README.zh.md` | 项目主文档中文版 |
| `i18n/README.zh.md` | 本文件——汉化层说明 |
| `sim/README.zh.md` | PC 模拟器操作、按键、参数、自检 |
| `installer/README.zh.md` | 浏览器安装器构建与原理 |
| `installer/index.zh.html` | 中文烧录网页 |
| `i18n/preview.png` | 12×12 点阵中文实际效果预览 |

## 汉化了什么

| 层 | 状态 | 说明 |
|---|---|---|
| 模型与词表 | ❌ 不碰 | 54 个 token 是冻结的 schema，与 7.56 MB 权重绑定；改词就要重新蒸馏+重训 |
| 固件界面 | ✅ 已汉化 | 1215 条 UI 文案运行时翻译；875 字 12×12 点阵中文字模；主渲染路径 + Wi-Fi 设置页 |
| 安装器网页 | ✅ 已汉化 | `installer/index.zh.html`，44 处文案全译，模板变量原样保留 |
| 文档 | ✅ 核心已译 | `README.zh.md` 完整翻译；本文件说明汉化层用法 |

## 工作原理

```
英文 UI 字面量（源码里原样保留）
        │
        ▼  zh_lookup()  二分查找翻译表
中文 UTF-8 字符串
        │
        ▼  zh_utf8_next() 解码 + zh_glyph_find() 查字模
12×12 点阵逐像素绘制（ctx 的 span 原语）
```

- `render.c` 的 `draw_text()` / `text_w()` 在 `PT_ZH` 下注入翻译与中文绘制。宽度计算和绘制共用同一套字形度量，所以原有居中/换行布局自动适配。
- `update.c`（Wi-Fi/更新页）的 `update_text()` 在查到翻译时委托给 `render_text()`；用户输入（SSID/密码）不在字典里，天然保持英文原样。
- 只有字典里命中的字符串才会被翻译；数字、Wi-Fi 名、硬件标识符等原样显示。

## 文件清单

| 文件 | 作用 |
|---|---|
| `zh.json` | 翻译字典（英文 → 中文）。共 1238 条，1215 条已译，23 条为硬件标识符/占位符故留空 |
| `extract.py` | 从源码提取候选 UI 字符串，生成/更新 `zh.json` 模板 |
| `apply_zh.py`, `apply_zh2.py` | 批量写入人工翻译（历史脚本，便于溯源） |
| `gentable.py` | 由 `zh.json` 生成 C 查找表 `zh_table.h`（按英文排序，供二分查找） |
| `fontgen.py` | 由译文用到的汉字生成 `zh_font.h`（12×12 点阵，24 字节/字） |
| `zh_lookup.h` | 翻译查找 + UTF-8 解码 + 字模检索（无渲染依赖，任意 TU 可包含） |
| `zh_i18n.h` | 便捷包装头 |
| `test_i18n.c` | 独立单元测试：查找、解码、字模覆盖、宽度 |
| `build.sh` | 一键重新生成资源 + 编译验证 |
| `preview.py` / `preview.png` | 用字模渲染中文预览图，肉眼检查清晰度 |
| `translate_html.py` | 生成 `installer/index.zh.html` |

生成物 `zh_table.h`（约 51 KB）和 `zh_font.h`（约 82 KB 源码 / 21 KB 字模数据）已提交，开箱可用。

## 如何启用

### PC 模拟器

```bash
cd sim
make ZH=1          # 启用中文 UI
./fishsim
```

不带 `ZH=1` 就是原版英文，行为与上游完全一致。

### 固件（ESP-IDF）

```bash
cd firmware
idf.py -DPT_ZH=1 build
idf.py -p /dev/cu.usbmodem* flash
esptool.py --chip esp32s3 -p /dev/cu.usbmodem* write_flash 0x290000 ../model/out/model_q4.bin
```

或在 CMake 配置时传 `-DPT_ZH=1`。启用后 app 分区增加约 150 KB（翻译表 + 字模 + 中文绘制代码），2.5 MB 的 app slot 仍够用。`docs/OTA.md` 的 OTA 流程不变：更新包仍只写 app，不碰模型和存档。

### 安装器网页

`installer/index.zh.html` 是中文版安装页的**模板**。`make_installer.py` 已支持 `--lang zh`，生成时选用该模板并填充 `{{VERSION}}`、`{{BOARDS}}` 等占位符：

```bash
tools/make_installer.py --lang zh
python3 -m http.server -d installer/dist 8765
# 打开 http://localhost:8765/  （这是填充后的 dist/index.html）
```

> 不要直接用浏览器打开 `installer/index.zh.html` 模板本身：里面的 `{{BOARDS}}` 未替换，JS 会报语法错误，按钮点不动；`file://` 也不是 Web Serial 需要的安全上下文。必须先经 `make_installer.py --lang zh` 生成 `dist/index.html`。

## 修改翻译

1. 编辑 `i18n/zh.json`，在对应英文键后填入中文。
2. 重新生成并验证：

   ```bash
   cd pocket-tank && ./i18n/build.sh
   ```

   脚本会重新生成查找表和字模，检查所有译文的汉字都有字模，并分别用 `PT_ZH=1` 和默认模式编译 `render.c` / `update.c`。
3. 如果新增了汉字，`fontgen.py` 会自动把它加入字模表。

## 其它本地化改动：初始金币

新鱼缸的初始金币（sand dollars）从上游的 0 改为 **10000**，方便直接体验商店里的所有装饰和升级。

- 实现：`common/tank.h` 的 `PT_START_SD` 宏（默认 10000）+ `common/progression.c` 的 `progression_fresh()` 里赋值；`sim/selftest_full_reset.c` 的断言同步用该宏。
- 只影响**全新鱼缸**。已有存档按自身值加载，不受影响；"重置此缸"按设计保留旧钱包，也不受影响。
- 想改数值：编辑 `common/tank.h` 里的 `#define PT_START_SD 10000`；或构建时用 `-DPT_START_SD=20000` 覆盖（模拟器 `make ZH=1 EXTRA_CFLAGS=-DPT_START_SD=20000`）。
- 想恢复上游行为：`-DPT_START_SD=0`。
- `sd_earned`（累计赚取）仍从 0 计，赠送的金币不算"赚取"，统计和自检语义不变。

## 已知限制

- **字模是 12×12 点阵**：在 3x 缩放下清晰可读（见 `preview.png`），但比英文 5×7 字体更占宽；极个别长文案在小屏上的换行位置可能与英文版略有不同。
- **不做机器翻译**：字典是人工翻译的，Technical 标识符（如 `PANC`、`EFUSE`、`ST7121`）刻意不译。
- **模型输出仍是英文 token**：这是 schema 决定的，界面中文不影响鱼的内部决策逻辑。
- **未在真机验证**：本环境没有 ESP-IDF/SDL3，已通过独立编译和点阵预览验证；真机烧录前建议先用 `make ZH=1` 的模拟器截图确认版面。

## 回退

汉化全部由 `PT_ZH` 宏控制。不定义该宏时，`render.c` / `update.c` 走原始英文路径，生成的目标码与上游一致。删除 `i18n/` 目录并把两处 `#ifdef PT_ZH` 改动移除即可完全还原。
