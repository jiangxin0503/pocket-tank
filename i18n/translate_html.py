#!/usr/bin/env python3
"""Build a Chinese copy of installer/index.html without touching the original.
Translates only visible text nodes; keeps {{TEMPLATES}}, tags, CSS and JS intact.
"""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "installer" / "index.html"
DST = ROOT / "installer" / "index.zh.html"

# Exact visible-text replacements (longest first to avoid partial overlaps).
REPL = [
    ("<title>Install Pocket Tank</title>", "<title>安装口袋鱼缸</title>"),
    ("Pocket Tank &middot; Installer", "口袋鱼缸 · 安装器"),
    ("<h1>Install Pocket Tank</h1>", "<h1>安装口袋鱼缸</h1>"),
    ("A tiny fish tank where a small AI decides what the fish do, all on the board. Install it from this page. Update it the same way.",
     "一个小小的鱼缸，由板上的微型 AI 决定鱼儿的行动。在此页面安装，也用同样的方式更新。"),
    ("<h2>Install</h2>", "<h2>安装</h2>"),
    ("<b>Pick your board.</b>", "<b>选择你的开发板。</b>"),
    ("<b>Plug the board into your computer.</b> Use a USB-C cable that carries data. Some cables only charge.",
     "<b>把开发板接到电脑。</b>使用能传数据的 USB-C 数据线，有些线只能充电。"),
    ("<b>Click Install.</b> Pick <code>USB JTAG/serial debug unit</code> from the list. On Linux it may say <code>ttyACM0</code>.",
     "<b>点击安装。</b>在列表中选择 <code>USB JTAG/serial debug unit</code>。Linux 上可能显示为 <code>ttyACM0</code>。"),
    ("<b>Wait a minute or two.</b> When it says <em>Installation complete</em>, click <em>Next</em>.",
     "<b>等待一两分钟。</b>当显示<em>安装完成</em>后，点击<em>下一步</em>。"),
    ("<b>Connect it to Wi-Fi.</b> Pick your network and type its password. The tank's screen stays dark until you finish. Now your tank can update itself, with no cable. You can also skip this and set it up later on the tank.",
     "<b>连接 Wi-Fi。</b>选择你的网络并输入密码。完成之前屏幕会保持熄灭。之后鱼缸就能无线自我更新。你也可以跳过，稍后在鱼缸上设置。"),
    ("<b>New board:</b> you get a fresh tank with two baby fish.", "<b>新板子：</b>你会得到一个全新的鱼缸，里面有两条小鱼苗。"),
    ("<b>Already have a tank:</b> it comes back just as you left it.", "<b>已有鱼缸：</b>它会保持你离开时的样子。"),
    ("Pick your board above first.", "请先在上方的选项中选择开发板。"),
    ("<button slot=\"activate\">Install Pocket Tank</button>", "<button slot=\"activate\">安装口袋鱼缸</button>"),
    ("This browser can't talk to USB devices. Use Chrome or Edge on a computer.",
     "此浏览器无法访问 USB 设备。请在电脑上使用 Chrome 或 Edge。"),
    ("Open this page with https:// to install.", "请通过 https:// 打开本页面以安装。"),
    ("<b>Updating?</b> Use the same button. It never erases your tank: your fish, their names, badges, sand dollars and decorations all stay.",
     "<b>要更新？</b>用同一个按钮即可。它绝不会清除你的鱼缸：鱼、名字、徽章、沙钱和装饰都会保留。"),
    ("The pop-up says <em>Install</em> even when you're updating. That's normal. If the screen is dark, the tank is asleep: press <kbd>PWR</kbd> firmly to wake it first, or it won't show up in the list.",
     "即使是在更新，弹窗也会显示<em>安装</em>，这是正常的。如果屏幕是暗的，说明鱼缸在休眠：先用力按一下 <kbd>PWR</kbd> 唤醒它，否则它不会出现在列表里。"),
    ("<h2>Start over</h2>", "<h2>重新开始</h2>"),
    ("To reset your tank, you don't need this page. Hold <kbd>BOOT</kbd>, tap the screen, and answer YES. You get two new baby fish.",
     "要重置鱼缸，不需要本页面。按住 <kbd>BOOT</kbd>，轻触屏幕，选择「是」，就会得到两条新的小鱼苗。"),
    ("Board not starting, or want a clean wipe? This button erases everything, then installs fresh. <b>Your tank will be gone.</b>",
     "开发板无法启动，或想彻底清空？这个按钮会清除所有内容并重新安装。<b>你的鱼缸将会消失。</b>"),
    ("<button slot=\"activate\">Erase the board and install fresh</button>", "<button slot=\"activate\">清空开发板并重新安装</button>"),
    ("In the pop-up, tick <em>Erase device</em>. If you leave it unticked, it just installs like the red button.",
     "在弹窗中勾选<em>擦除设备</em>。如果不勾选，就和红色按钮一样只是安装。"),
    ("<h2>Which board?</h2>", "<h2>支持哪些板子？</h2>"),
    ("<span class=\"pill\">Supported</span>", "<span class=\"pill\">已支持</span>"),
    ("<b>Waveshare ESP32-S3-Touch-AMOLED-1.8</b>, version V1 or V2. About $35 with the screen and a battery.",
     "<b>微雪 ESP32-S3-Touch-AMOLED-1.8</b>，V1 或 V2 版本。含屏幕和电池约 35 美元。"),
    ("Other boards won't work yet. The installer may still run on them, but the screen will stay blank.",
     "其他板子目前还不能用。安装器也许能在这类板子上运行，但屏幕会一直黑着。"),
    ("<h2>Having trouble?</h2>", "<h2>遇到问题？</h2>"),
    ("<summary>My board isn't in the list</summary>", "<summary>我的板子不在列表里</summary>"),
    ("If the screen is dark, the tank is asleep. Press <kbd>PWR</kbd> firmly to wake it, then try again.",
     "如果屏幕是暗的，鱼缸正在休眠。用力按一下 <kbd>PWR</kbd> 唤醒它，然后再试。"),
    ("Still missing? Hold <kbd>BOOT</kbd> while you plug in the cable. That always makes it show up.",
     "还是找不到？插线时按住 <kbd>BOOT</kbd>，这样它一定会出现。"),
    ("Also try another cable, and plug straight into the computer, not a hub.",
     "也可以换一根线，并直接插到电脑上，不要经过扩展坞。"),
    ("<summary>The install fails or stops partway</summary>", "<summary>安装失败或中途停止</summary>"),
    ("Close anything else using the board, like a serial monitor or this page in another tab. Unplug, plug back in, and click Install again.",
     "关闭其他占用开发板的程序，比如串口监视器，或在另一个标签页打开的本页面。拔下再插上，然后重新点击安装。"),
    ("Still failing? Hold <kbd>BOOT</kbd> while you plug in, then try again. Your tank is safe either way.",
     "仍然失败？插线时按住 <kbd>BOOT</kbd> 再试。无论哪种情况，你的鱼缸都是安全的。"),
    ("<summary>Linux: \"permission denied\"</summary>", "<summary>Linux：「权限被拒绝」</summary>"),
    ("then log out and back in. (On some systems the group is <code>uucp</code>.)",
     "然后退出并重新登录。（某些系统上用户组是 <code>uucp</code>。）"),
    ("<summary>Windows: it shows up but won't connect</summary>", "<summary>Windows：能识别但连不上</summary>"),
    ("Windows 10 and 11 already have the driver. If Device Manager shows a warning on the board, install Espressif's USB driver or try another USB port.",
     "Windows 10 和 11 已自带驱动。如果设备管理器中该板子有警告，请安装乐鑫的 USB 驱动，或换一个 USB 口。"),
    ("<summary>Back up my tank first (optional, uses a terminal)</summary>", "<summary>先备份我的鱼缸（可选，需使用终端）</summary>"),
    ("Updates keep your tank, but if you'd like a copy: install esptool (<code>pip install esptool</code>) and wake the tank. To save it: <code>esptool.py --chip esp32s3 read_flash 0x9000 0x6000 my-tank.bin</code>. To put it back: <code>esptool.py --chip esp32s3 write_flash 0x9000 my-tank.bin</code>",
     "更新会保留你的鱼缸，但如果你想备份一份：安装 esptool（<code>pip install esptool</code>）并唤醒鱼缸。备份命令：<code>esptool.py --chip esp32s3 read_flash 0x9000 0x6000 my-tank.bin</code>。恢复命令：<code>esptool.py --chip esp32s3 write_flash 0x9000 my-tank.bin</code>"),
    ("<summary>What gets installed?</summary>", "<summary>会安装哪些内容？</summary>"),
    ("The app, the 7.5 MB AI model, and two small startup files. Your tank's save sits in a separate spot the installer never touches. Only the erase button clears it.",
     "应用、7.5 MB 的 AI 模型，以及两个小的启动文件。你的鱼缸存档存放在安装器绝不会触及的独立区域，只有「清空」按钮才会清除它。"),
    ("<p>Everything runs on the board. Nothing is sent anywhere.</p>", "<p>一切都在开发板上运行，不会向任何地方发送数据。</p>"),
    (">Source on GitHub</a>", ">GitHub 源码</a>"),
]


def main():
    html = SRC.read_text(encoding="utf-8")
    hits = 0
    for en, zh in REPL:
        if en in html:
            html = html.replace(en, zh)
            hits += 1
        else:
            print("MISS:", en[:60])
    # mark language: replace the source lang instead of adding a second attribute
    # (the source is <html lang="en">; a naive insert produced <html lang="zh-CN" lang="en">)
    html = re.sub(r'(<html[^>]*?\blang=)["\'][^"\']*["\']', r'\1"zh-CN"', html, count=1)
    if re.search(r'<html(?![^>]*\blang=)', html):
        html = html.replace("<html", '<html lang="zh-CN"', 1)
    DST.write_text(html, encoding="utf-8")
    print(f"translated {hits}/{len(REPL)} blocks -> {DST}")


if __name__ == "__main__":
    main()
