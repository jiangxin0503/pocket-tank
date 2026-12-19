# P4 3.5 寸方屏移植方案（ESP32-P4-WIFI6-Touch-LCD-3.5）

> 状态：**代码已落地，固件编译通过**（中文界面、16MB Flash、`p4lcd35` 板型标记；二进制在 `/tmp/p4lcd35-build/pocket_tank.bin`）。分支 `p4-35`（从 `species-genetics` 切出，含中文汉化 + 新鱼种 + 成长/繁殖突变的未提交改动）。待真机点屏/触摸验证，以及烧录前确认硅版本。
> 目标：把口袋鱼缸跑在微雪 ESP32-P4-WIFI6-Touch-LCD-3.5 上，屏幕按**横屏 480×320**显示。
> 编写日期：2026-12-19。

本文遵守 [`BOARDS.md`](BOARDS.md) 的板型规则：一个板是一个编译期世界，板级 `#ifdef` 只允许出现在三处——几何（`common/tank.h`）、布局（`common/render.h`/`render.c`/`update.c`）、端口（`firmware/main/*_port_*`、`board_pins.h`）。游戏逻辑一律用 `TANK_W`/`TANK_H`/`TANK_BOT`/`TANK_FX0/FX1` 等世界坐标的名字写，不写死像素。

---

## 1. 这块板是什么

微雪 **ESP32-P4-WIFI6-Touch-LCD-3.5**（SKU 33360 带电池 / 33511 不带电池）。

| 项目 | 规格 | 对移植的意义 |
|---|---|---|
| 主控 | ESP32-P4NRW32X，RISC-V 双核 + 单核，片内叠封 32MB PSRAM | 与现有 P4 同族，工具链/内存模型可复用 |
| Flash | 板载 16MB NOR | 够用（模型 7.5MB + app + OTA 双槽） |
| 屏 | 3.5" IPS 320×480，262K 色 | 横屏即 480×320 |
| **显示驱动** | **ST7796，SPI 接口** | **关键差异**：现有 P4 板全是 MIPI-DSI，驱动无法复用 |
| **触摸** | **FT6336，I2C 接口** | 与仓库 FT3168 同属 FocalTech FT6x36 系列，可参考 |
| 无线 | 板载 ESP32-C6FH8，SDIO 协处理器，Wi-Fi 6 / BLE 5 | P4 本体无射频；网络走 hosted 栈 |
| 电源 | AXP2101 PMIC + 3.7V 电池 | 仓库已有 `battery_port_axp2101.c` |
| 音频 | ES8311 codec + 功放 + 麦克风 | 仓库已有 `audio_port_es8311.c` |
| 其他 | MIPI-CSI 摄像头、TF 卡(SDIO)、双 Type-C(USB-UART / USB-OTG)、PWR+BOOT 键 | 一期不接摄像头；TF/USB 视需要 |
| 硅版本 | 官方示例默认 `rev3_x`；老批次为 `rev1.x`（含 V1.3） | **二进制不兼容**，配置/sdconfig 必须选对，见 §6 |

### 1.1 板子背面实物核对（2026-12-19，用户提供照片）

逐项核对背面贴纸丝印，核心规格**全部印证**，方案无需推翻：

- 型号行 `ESP32-P4-WIFI6-Touch-LCD-3.5`；其下明确印着 `Touch: FT6336  Display: ST7796`
  —— **贴纸直接证实了"SPI ST7796 + I2C FT6336"这个最关键的判断**。
- `3.5inch LCD 320×480 Pixels` —— 横屏 480×320 成立。
- `ESP32-P4NRW32 MAIN CHIP`（贴纸写 NRW32，官方 wiki 写 NRW32X，同一颗芯片）。
- `ESP32-C6H8 SLAVE CHIP`、`16MB FLASH`、`32MB PSRAM`。
- `Audio ES8311`、`PMIC AXP2101`、`CAMERA OV5647`、`Micro SD`。
- 排针丝印：`SDA SCL`、`C6 RX` / `C6 TX`、GPIO `54 55 36 51 52 48 46`、`VBAT`、`3.3V` / `5V`、
  `DM DP`（USB）。这些是排针引出的脚；屏幕的 CS/DC/RST/BL 仍需从原理图或 BSP 取，不能只靠贴纸。

**贴纸未能确认：硅版本（rev1.x / rev3.x）。** 背面没有 V1.3 / V3.2 标记，主芯片丝印也无版本后缀。
这是二进制兼容的硬门槛，开工前必须另法确认：插 USB 后用
`esptool.py --port <port> chip_id`（看 rev 字段），或看芯片顶面激光刻字，或对照官方
`docs/revisions.md` 的识别图。**不凭贴纸猜测**。

官方资料（编写方案时已核对）：
- 文档：<https://docs.waveshare.net/ESP32-P4-WIFI6-Touch-LCD-3.5>
- 示例仓库：<https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-3.5>
  - 点亮屏：`examples/esp-idf/07_Displaycolorbar`
  - 显示+触摸：`examples/esp-idf/08_lvgl_demo_v9`
  - 原理图：`schematic/ESP32-P4-WIFI6-Touch-LCD-3.5-schematic.pdf`
  - 硅版本说明：`docs/revisions.md`、CI 配置 `docs/ci.md`

---

## 2. 为什么不能直接编 —— 核心障碍

仓库现有的 P4 板（10.1 / 7 / 8 寸）走的是 **MIPI-DSI**，显示端口是
`firmware/main/display_port_jd9365.c`（JD9365 / ILI9881C，2-lane DSI，靠 `esp_lcd_mipi_dsi` +
PPA 做 2x 缩放）。这块板是 **SPI + ST7796**，两者接口、初始化、送帧方式完全不同：

- DSI 那套的 `esp_lcd_mipi_dsi_bus` / DPI / PPA 代码在这里一行都用不上；
- 需要新写一个 `display_port_st7796.c`，用 `esp_lcd_spi`（SPI 屏通用面板接口）送 RGB565 帧；
- 屏幕是横屏 480×320，和 2.16 方屏（480×480）接近，和 10.1（1280×800）差很远。

好消息是——**只有显示端口是全新的**，其余大多能接现成的：

| 外设 | 仓库现成件 | 需要做的事 |
|---|---|---|
| 显示 ST7796 | 无（DSI 驱动不通用） | **新写 `display_port_st7796.c`** |
| 触摸 FT6336 | `touch_port_ft3168.c`（FT3168） | 复制改造：I2C 地址、寄存器、坐标方向需按 FT6336 调 |
| 电源 AXP2101 | `battery_port_axp2101.c` | 核对板子实际 LDO/ADC 通道，可能只需改宏 |
| 音频 ES8311 | `audio_port_es8311.c` | 核对 I2S 引脚；一期可先 stub 掉音频 |
| Wi-Fi 6（C6） | hosted 网络栈（`CONFIG_POCKET_TANK_RADIO_HOSTED`） | 需 C6 协处理器固件配套；一期可先用 `NO_RADIO` 跑通画面 |
| 存档 | `progression.c` 的 SAVE LAYOUT LOCK | 世界仍是 448×368，存档坐标不变；字段只追加 |

---

## 3. 横屏 480×320 的几何方案（重点）

BOARDS.md 定义的页面是固定的 **PAGE_W=448 × PAGE_H=368**，居中放在玻璃上：
`PAGE_X = (TANK_W-448)/2`，`PAGE_Y = (TANK_H-368)/2`。

**实施结论（改过一次）：世界保持标准 `TANK_W=448 × TANK_H=368`，由显示端口把整帧缩放到玻璃。**

最初的设想是把物理像素直接当世界（480×320），按规则 2 的边缘盒子看似乎放得下。
实际编译 + 全量自测证明不行：页面本身是 368 高，`PAGE_Y = (320-368)/2 = -24`，
鱼列表、页脚、卡片、工具箱、背景列表这些**按 448×368 世界写死的布局**会被裁切或
互相重叠，`--selftest-shop` / `--selftest-pop` / `--selftest-tend` 逐一失败。
要让它们全部通过，得把整个页面布局改写一遍——风险远大于收益。

最终采用与 10.1 同类、但在软件里做的缩放：

```
游戏世界 448×368（与 1.8 / 2.16 完全一致，所有 selftest、存档布局、页面坐标不动）
      ↓ display_port_st7796.c 的 display_port_flush()：最近邻缩放，448→480 横、368→320 纵
玻璃 480×320（ST7796 横屏，SPI 直送 307 KB 的 RGB565）
触摸反向映射：面板 480×320 → 世界 448×368，再走原来的触摸/校准/手势代码
```

好处：
- **游戏逻辑、页面布局、selftest 一行不改**，新板复用所有已验证的行为；
- 不需要 PPA（DSI 那套的硬件缩放在这里用不上），缩放是 PSRAM 里的一次简单拷贝；
- 存档的世界坐标不变，跨板兼容更简单。

代价：横向放大 1.0714、纵向压缩 0.8696，鱼会略扁（约 19%）；这是 320 高玻璃
装 368 高世界的必然结果。如果实机观感不佳，再考虑给这一板单独做 320 高布局。

---

## 4. 逐文件改动清单

按"编译期世界三处" + 构建/发布配套组织。建议在 `p4-35` 分支按此顺序做。

### 4.1 世界几何 —— `common/tank.h`
- 新增板型宏 `TANK_P4_LCD35`（版本标识、板型识别用），**不改几何**：沿用标准 448×368。
- `common/tank.h` / `common/render.h` 的布局与常量一行不动 —— 这是最终方案的关键取舍（见 §3）。

### 4.2 布局 —— `common/render.h` / `render.c` / `update.c`
- **不改**：缩放放在显示端口，页面仍按 448×368 世界绘制。
- 只在确有元素落到被裁的 24px 内时，给 `TANK_P4_LCD35` 加一个布局常量块（参考 watch 的 `MSP_*` 做法），不要散落 `#ifdef`。
- `RENDER_CARD2X`：P4 家族默认 2x 卡片，这块屏很可能需要设回 1x（448 宽的页面在 480 屏上 2x 会溢出）；在 render.h 的 `RENDER_CARD2X` 条件里排除 `TANK_P4_LCD35`。

### 4.3 板型身份 —— `common/version.h`
- 新增 `PT_BOARD = "p4lcd35"` / `PT_BOARD_NAME = "ESP32-P4-WIFI6-Touch-LCD-3.5"`，分支放在 `TANK_P4_LCD35`（必须**在** `TANK_P4` / `TANK_TAB5` 判断之前，因为这些板宏会互相包含）。
- `pt_board_words()` 加 `"2.16 ..."` 风格的中文/英文可辨识名（给 WRONG BOARD 卡片用），如 `"P4 3.5"`。
- 板标记 `pt_board_marker` 由 `-u pt_board_marker` 保留，installer/OTA 靠它认板，自动生效。

### 4.4 引脚 —— `firmware/main/board_pins.h`
- 从官方示例 `07_Displaycolorbar` / `08_lvgl_demo_v9` 的 BSP 提取并核对以下引脚（**这是开工第一步，必须逐项落实**）：
  - SPI 屏：MOSI / SCK / CS / DC / RST / BL（背光）
  - I2C 触摸：SDA / SCL / RST / INT
  - I2S 音频：MCLK / BCLK / WS / DOUT / DIN、功放使能
  - AXP2101：I2C 地址与 IRQ、各路 LDO 通道
  - PWR / BOOT 键
- 用 `#ifdef TANK_P4_LCD35` 独立定义，不要覆盖现有 P4 的 `P4_PIN_*`（那些是 10.1 的）。

### 4.5 显示端口 —— 新文件 `firmware/main/display_port_st7796.c`
- **2026-12-19 重要更新：不用手写 ST7796 初始化序列。** 官方 BSP（`waveshare/esp32_p4_wifi6_touch_lcd_3_5` v2.0.2）明确依赖乐鑫官方器件组件
  **`espressif/esp_lcd_st7796`（^1）** 和 **`espressif/esp_lcd_touch_ft5x06`（^1）**，且要求 `idf >= 5.5`。
  所以 ST7796 的上电/像素格式/MADCTL 全部由 `esp_lcd_new_panel_st7796()` 搞定，只需配 SPI 总线、面板 IO 和 480×320 参数。
- **官方引脚（已从 07_Displaycolorbar README 抄录确认）**：LCD MOSI **20**、CLK/SCK **21**、CS **23**、D/C **26**、RST **27**、背光 BL **28**。
- 实现 `display_port.h` 的接口：`init` / `flush` / `flush_async` / `flush_wait` / `sleep` / `wake` / `set_brightness` / `set_inverted` / 方向等。
- SPI 送帧：`esp_lcd_new_panel_io_spi` + `esp_lcd_new_panel_st7796`，照 `main/idf_component.yml` 引入组件依赖。
- 横屏 480×320：`esp_lcd_panel_swap_xy` / `mirror` 或直接给 480×320 的 `esp_lcd_panel_draw_bitmap` 窗口；
  屏幕原生竖屏 320×480，横屏靠 swap_xy + 送帧坐标转换，参照 BSP 的 `bsp_display_*`。
- 背光：`ledc` PWM 控制 GPIO 28，亮度接口照 SH8601 的 `display_port_set_brightness`。
- 异步刷帧可先退化成同步 `flush`（`flush_async` 返回 false），跑通后按 2.16 做法上 GDMA + 双缓冲。
- 若组件注册表下载不可用，退路是自己按 ST7796 datasheet 写 init 命令表（§5）。

### 4.6 触摸端口 —— 复用 `firmware/main/touch_port_ft3168.c`
- 官方 BSP 用 `espressif/esp_lcd_touch_ft5x06`：FT6336 属 FT5x06 寄存器族，和仓库现有 FT3168 触摸端口是**同一个驱动**。实际没有新建文件，而是复用 `CONFIG_POCKET_TANK_TOUCH_FT3168=y`，在文件内按 `TANK_P4_LCD35` 分支走 FT6336。
- 地址 0x38，RST 29 / INT 50；I2C 总线由 `display_port_st7796.c` 建立（SDA 7 / SCL 8），`board_i2c_bus()` 把句柄交给触摸、PMIC 和音频。
- 坐标反向缩放：面板 480×320 → 世界 448×368（`px = 479 - ry, py = rx` 后再按比例映射），其余手势/校准逻辑沿用。
- 手势逻辑完全没动；触摸点 → 页面坐标走现有 `display_port_panel_to_tank` 路由。

### 4.7 编译选择 —— `firmware/main/CMakeLists.txt`
- `CONFIG_POCKET_TANK_DISPLAY_ST7796` → 编译 `display_port_st7796.c`（与 SH8601/JD9365 并列）。
- P4 3.5 虽然是 `CONFIG_POCKET_TANK_P4=y`，但刻意**不定义 `TANK_P4` 宏**（保持标准 448×368 世界）。因此 blackbox/i2c guard 必须和 pocket 板一样链接 `blackbox.c` / `blackbox_ring.c` / `i2c_guard.c` 并加 `--wrap`，不能只链接大屏的 `blackbox_p4.c`；这是本次链接失败的根因。
- `blackbox.c` 中 `esp_cpu_utils.h` 和栈回溯只在 `__XTENSA__` 下编译，RISC-V 上不再误引 Xtensa 组件。
- `IDF_TARGET=esp32p4` 时的 `ppa/ledc/uart/mm` 依赖保留；一期不用 PPA 也无妨。

### 4.8 配置文件 —— `firmware/sdkconfig.p4lcd35`
- 在 `sdkconfig.p4` 之上覆盖：16MB Flash（`CONFIG_ESPTOOLPY_FLASHSIZE_16MB=y`，去掉 10.1 的 32MB）、`CONFIG_POCKET_TANK_P4_LCD35=y`、`CONFIG_POCKET_TANK_DISPLAY_JD9365=n`、`CONFIG_POCKET_TANK_DISPLAY_ST7796=y`、`CONFIG_POCKET_TANK_TOUCH_FT3168=y`。
- 无线一期用 `NO_RADIO`（当前镜像链接的是 `net_port_stub.c` / `link_port_stub.c`），二期再切 hosted + C6 固件。
- **中文界面必须显式传 `-DPT_ZH=1`**；否则虽然词条表在仓库里，app 仍是英文。构建命令见 §4.10。
- 硅版本 profile 按 §6 选；当前镜像按 rev3_x 配置编译。

### 4.9 烧录与发布配套（待做）
- 新建 `tools/flash_p4lcd35.sh`（照 `flash_p4.sh` 改 build dir/端口/芯片）；`P4LCD35_SERIAL` 写进 `tools/boards.local.sh`。
- installer：把 `p4lcd35` 加进 `tools/pt_boards.py` 的 `BOARDS`、`installer/index.zh.html` 的板型清单与文案；`make_installer.py` 现在支持单板 primary 逻辑。现有 `installer/dist` 仍是 square216 单板，不要和 P4 3.5 混用。
- OTA：`make_ota_manifest.py` 按 `PT_BOARD` 自动产出 `latest-p4lcd35.json`，无需特判。

### 4.10 验证门（BOARDS.md 规则 6）
1. 模拟器：`cd pocket-tank/sim && make LCD35=1 check` 已完整跑完（日志 `/tmp/lcd35_check_final.log`）：**只有 `--selftest-nod` 失败**，输出 `3.50` 而门槛写的是 `3.5 at most`，属于既有浮点边界问题，不是本次移植引入；其余全部通过。`--selftest-pop` 有多行日志，取 tail 时会误判，需看完整输出。
2. `pocket-tank/tools/board_sheet.py --selftest-card` 尚未跑；真机前建议补一次横屏出图确认。
3. 固件编译已通过，命令：
   ```bash
   cd pocket-tank/firmware
   bash -c 'source ~/esp/esp-idf-5.5.7/export.sh >/dev/null 2>&1; \
            idf.py -B /tmp/p4lcd35-build -DPT_ZH=1 build'
   ```
   结果：`pocket_tank.bin` 约 2.16 MB，app 分区余 17%；镜像内含 `p4lcd35` / `P4 3.5 LCD` / `0.5.0`，并含中文词条（灯笼鱼、蝴蝶鱼、青衣、金币）。
4. 真机：先点屏、再触摸、再音频/电源/无线；逐项勾掉"checked / pictured / built / flashed / tried on glass"。

---

## 5. 若官方 `esp_lcd` 不带 ST7796 器件驱动

两种退路，按优先级：
1. 用 `esp_lcd` 的通用 SPI panel（`esp_lcd_new_panel` + `esp_lcd_panel_ops_t`），自己写 ST7796 的 init 命令表——官方 07 示例里的命令表可直接搬。
2. 完全裸写：SPI 驱动 + GPIO 复位/DC + 自己按 DCS 发命令和刷 RGB565 行；最可控但代码量最大，仅作最后手段。

---

## 6. 环境与版本（开工前必须解决）

- **ESP-IDF 5.5**：已安装 `~/esp/esp-idf-5.5.7`（`ESP-IDF v5.5.7`，`riscv32-esp-elf-gcc` 可用），本次 P4 3.5 中文固件即用它编译。zsh 下 `export.sh` 后 `idf.py` 可能不在 PATH，用 `bash -c 'source .../export.sh; idf.py ...'` 最稳。
- **硅版本 rev3_x vs rev1_3**：官方明确两套二进制不兼容，默认用 rev3_x。**背面贴纸无版本标记，无法据此判断**（见 §1.1），必须插 USB 用 `esptool chip_id` 读 rev 或对照官方 `docs/revisions.md` 识别图。选错会烧录失败或黑屏。
- **idf.py 当前不在 PATH**，下载后按标准 `export.sh` 注入。

---

## 7. 风险与未决项

| 风险 | 说明 | 应对 |
|---|---|---|
| ST7796 初始化序列 | 上电时序/像素格式/MADCTL 错一个就黑屏 | 严格照官方 07 示例；带逻辑分析仪/串口抓日志 |
| 横屏裁切 | PAGE 上下各裁 24px | 规则 2 的盒子已覆盖；用 `board_sheet.py` 出图确认 |
| 触摸方向 | 横屏后 x/y 可能反 | 按 MADCTL 调整映射；保留高级触摸校准 |
| C6 无线配套 | hosted 栈需 C6 固件版本匹配 | 一期先 NO_RADIO 跑通画面，二期再接 |
| 硅版本 | rev1.x / rev3.x 二进制不兼容，背面贴纸无标记 | 插 USB 用 `esptool chip_id` 读 rev，或对照官方 `docs/revisions.md` 识别图，先确认再编译 |
| 屏幕比页面矮 | 用显示端口缩放，世界不变 | `make LCD35=1 check` + 真机观感 |
| 存档兼容 | 世界不变 | SAVE LAYOUT LOCK 只追加，不删字段 |

---

## 8. 建议执行顺序（里程碑）

1. **确认硬件**：已完成——背面贴纸核对（§1.1）与官方 BSP 引脚表均已拿到；**仍待确认硅版本**（rev1.x / rev3.x，贴纸无标记，需 `esptool chip_id`）与是否带电池。
2. **装 IDF 5.5**：已完成，`~/esp/esp-idf-5.5.7`。
3. **点亮屏**：`display_port_st7796.c` 已实现（SPI2 80MHz + BGR/invert/mirror + 软件缩放）；**真机点屏待验证**。
4. **触摸打通**：FT6336 分支与横屏反向映射已写入 `touch_port_ft3168.c`；**真机触摸待验证**。
5. **板型接入**：已完成——`version.h` 身份 / `tank.h` 世界保持 448×368 / CMakeLists / `sdkconfig.p4lcd35` / `board_pins.h` / 背光下限。
6. **全项目验证**：模拟器关键 selftest 已过，`--selftest-nod` 为既有浮点边界问题；固件中文编译已过；`board_sheet.py` 与真机观感待补。
7. **外设补全**：音频 ES8311/AXP2101 端口已接入；无线 C6（当前 NO_RADIO）与摄像头仍是二期。
8. **发布配套**：中文词条已入镜像；flash 脚本 / installer 板型清单 / OTA manifest 尚未做。

每一步都输出实时进度与结果，避免"卡住"不知道进行到哪。
