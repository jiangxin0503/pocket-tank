#!/usr/bin/env python3
"""Second translation pass - remaining UI text. Technical identifiers left empty."""
import json
from pathlib import Path

HERE = Path(__file__).resolve().parent

ZH2 = {
    "A NURSERY BED IS READY": "苗床已准备好",
    "A PANIC RECORD FOLLOWS": "随后有惊慌记录",
    "A STONE GATE AND TWO TURRETS": "一座石门和两座塔楼",
    "ADDING A NETWORK NEEDS THE CABLE IN": "添加网络需插入数据线",
    "ADRIFT": "漂流中", "ALMOST EMPTY": "快空了", "AMBER": "琥珀色",
    "AN UPDATE NEEDS THE CABLE IN": "更新需插入数据线",
    "AND A SANDY SLOPE": "和一片沙坡", "AND CHECK THE TIME.": "并校准时间。",
    "AND CRITTERS": "和小生物", "AND DRIFTING SPECKS": "和漂浮的微粒",
    "AND KEEP IT STILL. EVERY": "并保持不动。每一次",
    "AND KEEP THEM STILL": "让它们保持不动", "AND POUR IT INTO THE TANK": "倒进鱼缸里",
    "AND PUT THEM SIDE BY SIDE": "把它们并排放好",
    "ANOTHER BOARD. NOTHING CHANGED": "另一块板。没有改动。",
    "ANSWER. IS THE INTERNET UP?": "请回答。网络通畅吗？",
    "ARE GONE FOR GOOD.": "已永久消失。", "ARMOR": "护甲", "AUTO FEED": "自动喂食",
    "BARS": "条纹", "BASIN": "水盆", "BEHIND": "在后面", "BOLD": "大胆",
    "BRIGHT": "明亮", "BRING FORWARD": "提前", "BUMPY CAP": "凸起",
    "BY POCKET TANK. NOTHING CHANGED": "由口袋鱼缸制作。没有改动。",
    "CAPS": "大写", "CHANGE, AND MAY START OVER.": "可能变化，也可能重新开始。",
    "CHECK": "检查", "CIRCLE": "圆形", "CLEAR": "清除", "DARKER CORNERS": "较暗的角落",
    "DEL": "删除", "DELTA": "三角洲", "DEPORT": "驱逐",
    "DIGS UP SAND DOLLARS,": "挖出金币，", "FAILED: ": "失败：", "FALLS": "落下",
    "FILLING THE TANK": "正在注水", "FJORD": "峡湾", "FOR A FEW SECONDS. A FISH": "几秒钟。一条鱼",
    "FOR NOW IT'S FOR": "目前是为了", "FORGET": "忘记", "FROM THE SHELF?": "从架子上？",
    "FRONT": "前面", "GARDEN": "花园", "GENTLE": "温和", "GIVEN": "已送出",
    "GLASS": "玻璃", "GLEN": "峡谷", "GOLDEN": "金色", "GROTTO": "洞穴", "GROVE": "树林",
    "GULF": "海湾", "HAPPY": "快乐", "HAVEN": "避风港",
    "HOLD A FINGER AND THEY VISIT": "按住手指它们就会来访",
    "HOLDS ON TO YOUR FINGER,": "会抓住你的手指，", "HOME": "主页", "HONEY": "蜜色",
    "HORN": "角", "HOT PINK": "亮粉色", "IMPROV": "即兴",
    "IN THE SLEEP'S GRACE ": "在睡眠的恩赐中 ", "INTERACT WITH THE WORLD.": "与世界互动。",
    "KEEP HOLDING": "继续按住", "KEEP THIS": "保留这个", "KEEPER": "饲养员",
    "KELP": "海带", "KELP FOREST": "海带林", "KEY": "钥匙", "LANDING": "着陆",
    "LEAVE THE TANK SWIMMING A FEW": "让鱼缸再游一会儿", "LLM": "语言模型",
    "LOOK": "看", "LOOK AGAIN": "再看一眼", "LOOK OUT OF A CAVE": "从洞穴往外看",
    "LUNAR": "月色", "MAGENTA": "洋红", "MAKE A NEW ONE ANY TIME": "随时可以新建",
    "MASK": "面罩", "MEET IT": "认识它", "MOVE": "移动", "MOVING": "移动中",
    "NAPS IN THE CASTLE OR CAVE": "在城堡或山洞里打盹",
    "NATURALLY DRIFT AS THEY": "自然漂浮", "NEON GREEN": "霓虹绿",
    "NEXT SHRIMP": "下一只虾", "NONE OF THESE?": "都不是吗？", "NOOK": "角落",
    "NORMAL": "正常", "NOT YET": "还没有", "OPEN WATER": "开阔水域",
    "OPEN WATER BETWEEN": "之间的开阔水域", "OR THE FISH WILL SWIM HOME": "否则鱼会游回家",
    "OTHER TANKS ARE KEPT": "其他鱼缸会保留", "OUT FOR A WALK": "出去散步",
    "OWNED": "已拥有", "PAGE": "页", "PANC": "", "PANIC": "惊慌", "PARKED": "停靠",
    "PASSING": "经过", "PELLETS": "颗粒饲料", "PICK A THEME": "选择主题",
    "PIECE": "块", "PIECES": "块", "PIER": "码头", "PIRANHA TANK": "食人鱼缸",
    "PRESSED": "已按下", "QUIET": "安静", "QUARTET ": "四重奏 ", "QUINTET": "五重奏",
    "REFUSED": "已拒绝", "RENAME THIS TANK": "重命名这个鱼缸",
    "RENAME YOUR FISH": "重命名你的鱼",
    "REST A FINGER ON THE GLASS": "把手指停在玻璃上",
    "RESTS THERE. 3 QUICK TAPS": "停在那里。快速轻触三次",
    "ROCKS": "岩石", "ROLL": "滚动", "SAIL": "船帆", "SAME AS ITS BODY": "和身体一样",
    "SCREEN ON": "屏幕开启", "SHAPE": "形状", "SHOAL": "鱼群", "SIZE": "尺寸",
    "SLOWER WHEN THE TANK IS": "变慢当鱼缸", "SO IT KEEPS CHARGING.": "以继续充电。",
    "SOCIAL": "爱社交", "SQUARE": "方形", "STAR": "星星", "STORY": "故事",
    "SWIFT": "敏捷", "SWITCH OFF": "关闭", "SWITCH OFF?": "关闭吗？",
    "TALL ENOUGH TO HIDE IN": "高得足以藏身", "TANK FULL": "鱼缸已满",
    "TAPS MISSING THEIR MARK?": "轻触没对准标记？",
    "THAT TRUSTS YOU SWIMS OVER": "信任你的会游过来",
    "THE COIN SENDS SAND DOLLARS": "硬币送出金币", "THE NEXT FRY IS THEIRS": "下一条鱼苗是它们的",
    "THE OCTOPUS": "章鱼", "THE TANK AS IT STARTED,": "鱼缸最初的样子，",
    "THE TRIANGLE TANK": "三角鱼缸", "THEIR TANK NEEDS AN UPDATE": "它们的鱼缸需要更新",
    "THEY CALLED IT OFF": "它们取消了", "THIS TANK AND ITS FISH": "这个鱼缸和它的鱼",
    "THIS TANK AND ITS JELLIES": "这个鱼缸和它的水母", "THIS TANK. NOTHING CHANGED": "这个鱼缸。没有改动。",
    "TIME": "时间", "TO COME HOME": "回家", "TO PUT THIS ONE AWAY": "把这个收起来",
    "TO RETURN HERE.": "回到这里。", "TO RETURN TO TANKS.": "回到鱼缸。",
    "TO SEND BACK": "送回", "TO THE": "到", "TO TRY IT ON": "试戴一下",
    "TO TURN IT BACK ON.": "重新打开。", "TO UNLOCK.": "以解锁。",
    "TOUCH BACK TO NORMAL": "触摸恢复正常", "TRIANGLE": "三角形", "TRIO ": "三重奏 ",
    "UNTIL A FISH SWIMS TO IT": "直到有鱼游过来", "UNTIL THIS READS RIGHT.": "直到显示正确。",
    "UPGRADE": "升级", "UPGRADES": "升级", "USE A BACKGROUND": "使用背景",
    "V0.2.0 ALPHA": "V0.2.0 测试版", "VIGNETTE": "暗角", "WARNING": "警告",
    "WHEN ALL NEEDS ARE MET, A": "当所有需求满足时，一条", "WI-FI": "Wi-Fi",
    "WILL BE BORN IN THE GRASS": "将在草丛中诞生", "WILL BE FORGOTTEN TO MAKE ROOM": "将被忘记以腾出空间",
    "YOU CAN TRY AGAIN": "你可以再试一次", "YOU DOUBLE-TAPPED THE GLASS": "你双击了玻璃",
    "YOU HAVE": "你有", "YOU HAVE ": "你有 ", "YOU USUALLY DO.": "你通常会这样。",
    "YOUR TANK HAS THE LATEST": "你的鱼缸已是最新版本",
    "A GIFT FOR YOUR TANK": "给你的鱼缸的礼物", "A SURPRISE": "一个惊喜",
    "JUST ARRIVED": "刚到", "NEW FRY": "新鱼苗", "FRY": "鱼苗",
}


def main():
    path = HERE / "zh.json"
    data = json.loads(path.read_text(encoding="utf-8"))
    applied = 0
    for k, v in ZH2.items():
        if k in data and v:
            data[k] = v
            applied += 1
    path.write_text(json.dumps(data, ensure_ascii=False, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    total = sum(1 for v in data.values() if v)
    print(f"applied {applied}; {total}/{len(data)} translated")


if __name__ == "__main__":
    main()
