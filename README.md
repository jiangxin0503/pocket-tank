# pocket-tank 🐟

> [English](README.en.md) · [简体中文](README.zh.md)

**一个微型语言模型，让 8 美元芯片上的鱼缸活了起来。**

一个从 260 亿参数教师模型蒸馏而来的 1400 万参数 Transformer，完全运行在 ESP32-S3 微控制器上，为一个小小的虚拟鱼缸做出所有高层决策：什么时候进食、探索、社交、休息或者玩耍。无网络、无云端。整个"大脑"是一个 7.56 MB 的文件，直接从 flash 读取；鱼缸就活在你单手可握的小小 AMOLED 屏上。（芯片约 8 美元；带屏幕和电池的整板约 35 美元。）

<img src="docs/media/hero-tank.png" width="448" alt="一个口袋鱼缸：五条鱼，其中两条是典范，配有火山、城堡、珊瑚、螃蟹、章鱼、海马和螺">

**[安装](https://pocketank.com/install/)** ·
**[手册](https://pocketank.com/manual/)** ·
**[更新](https://pocketank.com/updates/)** ·
**[帮助](https://pocketank.com/help/)** ·
**[Discord](https://pocketank.com/discord)** ·
**[视频](https://youtu.be/C2z7x47xxdM)**

> **简体中文汉化版**（`zh-cn` 分支）。固件界面、安装器网页与核心文档均已汉化。汉化层说明与本地路径见 [i18n/README.zh.md](i18n/README.zh.md)；模拟器见 [sim/README.zh.md](sim/README.zh.md)；安装器见 [installer/README.zh.md](installer/README.zh.md)。

鱼不是靠脚本驱动的。每条鱼都会定期把自己的处境写成一行文字交给模型（饥饿、能量、谁在附近、它自己的性格），模型补全这一行，给出一个目标和一个紧急度。反射层再把目标变成每一帧的动作。当模型不确定时，鱼会明显地*犹豫*。

```
zone 2 hunger 7 energy 5 stress 2 curiosity 8 bold 4 social 6 stage adult
trust 6 bored 3 food near 12 friend mid 3 bubble mid 10 reef far 7
wall clear last explore time day  ->  seek_food urgency 8
```

这个仓库就是完整的项目：训练好的模型、制造它的蒸馏流水线、PC 模拟器，以及固件。当前版本是 **v0.4.4**（alpha）。

**只想要一个鱼缸？** 买下面任意一块板子，在 Chrome 或 Edge 中打开[安装页面](https://pocketank.com/install/)，点击 Install 即可。不需要工具链，之后鱼缸会通过 Wi-Fi 自行更新。饲养员能做的一切都在[手册](https://pocketank.com/manual/)里。

## 目录

- [开发板](#开发板)
- [关键数字](#关键数字)
- [它由什么组成](#它由什么组成)
- [鱼会做什么](#鱼会做什么)
- [活着的鱼缸](#活着的鱼缸)
- [试一试：PC 模拟器](#试一试pc-模拟器)
- [试一试：QEMU 中的固件](#试一试qemu-中的固件)
- [在真实硬件上构建](#在真实硬件上构建)
- [训练你自己的模型](#训练你自己的模型)
- [目录结构](#目录结构)
- [文档](#文档)
- [许可](#许可)

## 开发板

四款微雪（Waveshare）开发板，全部是 ESP32-S3 + 8 MB PSRAM，带 AMOLED、触摸、运动传感器和电池。四款板子上的鱼、商店和存档都一样。

| 1.8 寸 | 吊坠 | 手表 | 方形 |
|:---:|:---:|:---:|:---:|
| <img src="docs/media/board-amoled18.webp" width="200" alt="微雪 1.8 寸板：黑色圆角矩形"> | <img src="docs/media/board-round175c.webp" width="200" alt="微雪 1.75C 板：银色圆环中的圆形屏幕"> | <img src="docs/media/board-watch206.webp" width="200" alt="微雪 2.06 寸手表，带表带"> | <img src="docs/media/board-amoled216.webp" width="200" alt="微雪 2.16 寸板：白色外壳中的方形屏幕"> |

![同一个鱼缸在 1.8、吊坠、手表和方形板上的样子](docs/media/sim-four-boards.png)

两款大屏（微雪 ESP32-P4 10.1 和 M5Stack Tab5）的构建已在代码树中，但仍在开发中，尚未上线安装页。

## 关键数字

| | 教师 | 学生（实际发布） |
|---|---|---|
| 模型 | gemma4:26b | pocket-tank 14.3M（dim 384，8 层，8 头） |
| 参数量 | ~26,000,000,000 | 14,300,000，约少 1,818 倍 |
| 体积 | ~18 GB（Q4_K_M） | 57 MB fp32 → **7.56 MB 4-bit** |
| 词表 | ~262K tokens | **54 tokens**（闭式 schema 词表） |
| 运行环境 | 桌面 GPU | ESP32-S3，直接从 flash 读取，无网络 |
| 一致率 | | 72% 的选择与教师一致（教师与自己一致率为 82%） |

在真实板子上，一次决策约需 4 秒，同时另一个核以超过 20 fps 渲染鱼缸。模型用 51,613 条教师标注的情境训练。每个测量数字、学习曲线和方法说明见 [docs/stats.md](docs/stats.md)。

## 它由什么组成

三层，严格分离，全部位于 `common/`，未经修改地同时编译进模拟器和固件：

- **反射层**（`tank.c`）。物理、转向、群游、触摸、喂食、饥饿经济、水草和藻类。每帧都运行，从不等待模型。
- **LLM 顾问**（`llm/`）。llama2.c 风格的 4-bit 推理引擎、词级分词器，以及一个共享状态编码器。只有当鱼的处境发生有意义的变化时才会重新询问模型，因此满缸（五条鱼 + 两位访客）共用一个大脑，也不会有谁因为排队而挨饿。模型运行在第二个核上，使用 SIMD 点积；权重从 flash 内存映射，从不拷贝。
- **养成层**（`progression.c`）。长期游戏：成长、出生、性状漂移、徽章、金币、持久化。断电后一切仍在。

一条刻意坚持的规则：**模型拥有自己的决策。** 没有任何兜底启发式去推翻它。模型选了目标，鱼就会执行。不确定性表现为可见的犹豫，而不是被静默覆盖。

## 鱼会做什么

七个目标：`seek_food`（觅食）、`follow_friend`（跟随朋友）、`inspect_reef`（查看礁石）、`visit_bubbles`（拜访气泡）、`explore`（探索）、`rest`（休息）、`dart_play`（嬉戏）。每条鱼有五种驱动力（饥饿、能量、压力、好奇、无聊）、三种性格特质（大胆、爱社交、懒惰）、对你的信任分，以及生命阶段。所有这些都写进状态行，所以大胆的鱼和害羞的鱼面对同样的处境会给出不同答案——模型是靠示例而不是靠规则学会的。

无聊让鱼缸保持变化：一条鱼沉迷某项活动约一分钟后就会失去新鲜感，转而做别的。模型从自己的分布中采样，而不是总取最高分的答案，这保留了教师模型的多样性，且不影响生存（无论什么性格，快饿死的鱼仍有至少 89% 的概率选择 `seek_food`）。schema 见 [model/schema.md](model/schema.md)。

## 活着的鱼缸

新鱼缸从两条由你设计并命名的小鱼苗开始。喂它们，它们会在几天里长大，逐渐信任你的手指，并组建外貌遗传自双亲的家庭。草会生长，藻类会蒙上玻璃，所以总有东西可以修剪和擦拭。照顾鱼缸能赚金币，商店里可以买植物、装饰、背景和小生物（螺、虾、螃蟹、海马、章鱼）。把两个鱼缸并排放置，鱼会通过直连无线链路互相拜访。

这一切都不是脚本，而且全都会被保存。

![商店](docs/media/sim-shop.png)
![新鱼苗的家庭页面：它遗传了什么](docs/media/sim-birth-family.png)

**完整导览见[手册](https://pocketank.com/manual/)**，每个版本的变更见[更新页](https://pocketank.com/updates/)。

## 试一试：PC 模拟器

模拟器在 SDL3 窗口中运行完全相同的 `common/` 代码，用随附的模型作为大脑。需要 SDL3：

```bash
git clone https://github.com/mediacutlet/pocket-tank.git
cd pocket-tank
brew install sdl3 pkgconf   # macOS；Linux（Ubuntu 25.04+）用 apt install pkg-config libsdl3-dev
cd sim && make && ./fishsim
```

Makefile 会按你机器的架构构建（当前的 Mac 是 Apple Silicon）。鼠标就是你的手指。按键、参数和无需窗口的自测（`make check`）见 [sim/README.md](sim/README.md)。

**中文界面**：构建时加 `ZH=1` 即可启用运行时中文（`cd sim && make ZH=1 && ./fishsim`），详见 [i18n/README.zh.md](i18n/README.zh.md)。

## 试一试：QEMU 中的固件

固件可以在乐鑫的 QEMU 中以真实硬件配置启动，并填充好模型分区：

```bash
cd firmware && ./run_qemu.sh
```

你会看到一个模拟的 ESP32-S3 从 flash 内存映射模型并开始做决策。显示和触摸是桩实现；决策输出到日志。

## 在真实硬件上构建

[浏览器安装器](https://pocketank.com/install/)是简单路径。这里是开发者路径。四款板子用 ESP-IDF v5.4.1 从同一棵树构建：

| 板子 | 屏幕 | 构建 |
|---|---|---|
| **ESP32-S3-Touch-AMOLED-1.8**（V1 和 V2，自动检测） | 368×448，显示为 448×368 鱼缸 | 默认 |
| **ESP32-S3-Touch-AMOLED-1.75C**，吊坠（普通 **1.75** 和 **1.75-B** 跑同一镜像，beta） | 466 px 圆形 | `sdkconfig.round` |
| **ESP32-S3-Touch-AMOLED-2.06**，手表 | 410×502，竖屏 | `sdkconfig.watch` |
| **ESP32-S3-Touch-AMOLED-2.16**，方形 | 480×480 | `sdkconfig.square` |

```bash
. ~/esp/esp-idf/export.sh
tools/ota_key.sh                       # 仅需一次：之后每次构建都会签名
cd firmware && idf.py build
idf.py -p /dev/cu.usbmodem* flash
esptool.py --chip esp32s3 -p /dev/cu.usbmodem* write_flash 0x290000 ../model/out/model_q4.bin
```

其他板子各自添加自己的配置片段，并在各自的构建目录中构建：

```bash
idf.py -B build-round -DSDKCONFIG=build-round/sdkconfig "-DSDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.round" build
```

（手表或方形把 `round` 换成 `watch` / `square` 即可）。模型位于独立的 raw 分区，只需烧录一次。用你自己的密钥烧录的鱼缸只接受该密钥签名的 OTA 更新；浏览器安装器是进入正式发布通道的方式。

逐步操作：[docs/bringup.md](docs/bringup.md)。一次改动如何到达每块板子：[docs/BOARDS.md](docs/BOARDS.md)。Wi-Fi 更新：[docs/OTA.md](docs/OTA.md)。自建安装器：[installer/README.md](installer/README.md)。

**其他板子。** 社区移植版让鱼缸跑在从 2.8 寸"廉价黄屏"到 10 寸 ESP32-P4 面板等各种硬件上，它们位于作者的 fork 中，列在 [docs/PORTS.md](docs/PORTS.md)。

## 训练你自己的模型

完整的蒸馏流水线都在这里。`model/gen_traces.py` 让无界面鱼缸对任意 Ollama 提供的教师模型运行，记录状态→目标对；`train_tokenizer.py`、`train.py` 和 `export_q4.py` 把它从 JSONL 变成可烧录的 4-bit 二进制；`eval.py` 在新情境上测量与教师的一致率。它建立在 [karpathy/llama2.c](https://github.com/karpathy/llama2.c) 的克隆之上，位于 `model/llama2.c/`。

逐步命令：[docs/pipeline.md](docs/pipeline.md)。项目踩过的两个坑，都在 [docs/stats.md](docs/stats.md) 里：教师提示词是整个数据集的 DNA（改动一句话就让某个目标从 45% 的标注降到 14%），以及通宵训练前花七分钟检查提示词总是值得的。

## 目录结构

- `common/`：模拟器和固件逐字共享的一切（反射层、渲染器、养成层、鱼缸互联、`llm/`）
- `sim/`：PC 模拟器和自测
- `firmware/`：ESP-IDF 应用，含每块板子的显示、触摸、电池、运动、时钟、音频和无线移植，以及 QEMU 工具
- `model/`：schema、轨迹生成、训练、评估和 4-bit 导出
- `installer/`：浏览器安装页
- `tools/`：构建辅助工具（图标、声音、安装器、发布清单、触摸校准）
- `assets/`：像素画源图和音效
- `i18n/`：**本次新增的中文汉化层**（翻译字典、字模生成器、构建脚本）

## 文档

**模型**
- [docs/stats.md](docs/stats.md)：每个测量数字，带日期
- [docs/pipeline.md](docs/pipeline.md)：从教师到可烧录二进制
- [model/schema.md](model/schema.md)：状态编码与目标输出
- [docs/retrain-v3.md](docs/retrain-v3.md)、[docs/retrain-v4.md](docs/retrain-v4.md)、[docs/retrain-next.md](docs/retrain-next.md)：重训操作手册

**鱼缸**
- [docs/progression.md](docs/progression.md)：养成契约（成长、饥饿、信任、维护、睡眠、繁殖），证据见 [docs/progression-next.md](docs/progression-next.md)
- [docs/genetics-0.4.md](docs/genetics-0.4.md)：身体、鱼鳍、花纹与遗传
- [docs/tank-link-0.4.md](docs/tank-link-0.4.md)：并排的鱼缸
- [docs/swim-depth.md](docs/swim-depth.md)、[docs/render-stack.md](docs/render-stack.md)、[docs/decoration-shelf.md](docs/decoration-shelf.md)：谁画在谁前面，以及架子
- [docs/AUDIO.md](docs/AUDIO.md)：声音设计

**硬件**
- [docs/BOARDS.md](docs/BOARDS.md)：各板子的共性与差异，并链接到每块板子的笔记
- [docs/bringup.md](docs/bringup.md)： bring-up 检查清单
- [docs/DEVICE.md](docs/DEVICE.md)：烧录规则
- [docs/OTA.md](docs/OTA.md)：Wi-Fi 更新
- [docs/memory_budget.md](docs/memory_budget.md)：flash、PSRAM 和 SRAM
- [docs/PORTS.md](docs/PORTS.md)：社区移植到其他板子

## 许可

Pocket Tank 免费。任何非商业用途都可以使用、修改、在你自己的板子上构建并分享，包括饲养员、爱好者和学校社团。

销售它或任何基于它的东西（烧录好的板子、套件、众筹活动）都需要事先获得书面许可：strato@pocketank.com。尽管开口。

条款见 [PolyForm Noncommercial License 1.0.0](LICENSE)。v0.3.9.2 及之前的版本以 MIT 发布并保持 MIT；见 [NOTICE](NOTICE)。`model/llama2.c/` 是单独克隆的，有自己的 MIT 许可。

想提交 pull request？先读 [CONTRIBUTING.md](CONTRIBUTING.md)。
