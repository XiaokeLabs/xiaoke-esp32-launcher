"""Exercise the exact ST7789 four-key UI using the released renderer on the host."""
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from dataclasses import asdict, dataclass, replace
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts'))
from device_style import rgb565 as reference_rgb565
from generate_language_font import LANGUAGES
from ui_frame_acceptance import ELEMENT_KINDS, check_list_counter

APPLE = json.loads((ROOT / 'catalog/apple-style.json').read_text())
BOARD = "bread-compact-wifi-s3cam-st7789-240x240-4key"
WIDTH = HEIGHT = 240

# Independent expectations for positive, failure and edge routes. The expected
# Chinese UI is specified here, so a fixture cannot bless a wrong label.
EXPECTED = {
    "XIAOKE": ("小壳", "小智 AI", "贪吃蛇", "专注计时"),
    "Startup auto-open 15": ("15 秒后自动打开", "2/3"),
    "Startup auto-open 5": ("5 秒后自动打开", "2/3"),
    "Startup auto-open cancelled": ("小壳", "2/3"),
    "LAN system address and PIN": ("IP", "PIN", "010203"),
    "Current installation entry": ("查看安装任务",),
    "Current installation active entry": ("查看安装任务",),
    "Waiting to resume installation": ("安装中", "等待续装", "取消安装", "返回"),
    "Wi-Fi setup queued": ("等待打开配网，返回可取消",),
    "System information": ("启动器更新", "重配 Wi-Fi"),
    "WIFI SETUP": ("配置 Wi-Fi", "192.168.4.1", "BOOT ×2 · 返回"),
    "Register device": ("123456", "返回"),
    "Registration checking with code": ("123456",),
    "Registration offline": ("未联网", "返回"),
    "Remove": ("保留固件", "确认移除"),
    "Remove busy": ("移除", "请稍候"),
    "Replace app in place": ("返回", "更新固件"),
    "Installation binding changed": ("设备绑定已变更，请取消安装", "取消安装", "返回"),
    "Installation retry offline": ("未联网", "取消安装", "返回"),
    "Installation retry needs registration": ("未登记", "取消安装", "返回"),
    "Cancelling installation": ("正在取消安装", "返回"),
    "Installation paused": ("下载失败，请重试", "重试下载"),
    "Package verification failed": ("安装包校验失败", "重试下载"),
    "Package checksum mismatch": ("安装文件有误，请重新下载", "重试下载"),
    "Installation needs space": ("选择清理固件", "返回"),
    "Installed": ("已安装", "打开", "返回"),
    "Download": ("42%",),
    "Installing with Wi-Fi sharing": ("安装中", "共享网络名和密码", "取消安装", "返回"),
    "Verify package": ("100%",),
    "Prepare storage": ("0%",),
    "Storage unavailable": ("存储不可用",),
    "Core update in progress": ("更新启动器", "正在下载并校验", "取消安装", "返回"),
    "Core update local verification": ("正在校验本地安装包", "取消安装", "返回"),
    "Core update verifying": ("42%", "正在校验本地安装包", "取消安装", "返回"),
    "Core update paused": ("启动器更新已暂停",),
}
LOCALE = json.loads((ROOT / "i18n/locales/zh-CN.json").read_text())
SHORT = {LOCALE["ui"][key]: value for key, value in LOCALE["ui_compact"].items()}
ABSENT = {
    "Core update local verification": ("正在下载并校验",),
    "Core update verifying": ("正在下载并校验",),
    "Cancelling installation": ("取消安装", "重试下载"),
    "Installation binding changed": ("重试下载", "打开"),
    "Installation restart during cancellation": ("重试下载", "打开"),
    "Installation retry offline": ("重试下载", "重配 Wi-Fi", "配置 Wi-Fi"),
    "Installation retry needs registration": ("重试下载", "登记设备"),
    "Installed": ("取消安装", "重试下载"),
    "Registration offline": ("检查登记", "获取登记码", "重配 Wi-Fi", "配置 Wi-Fi"),
    "Register device": ("检查登记", "获取登记码"),
}
VOICE_END_SCENES = ("Voice ended on home", "Voice ended on market",
                    "Voice ended on system", "Voice ended on detail")

@dataclass(frozen=True)
class Element:
    kind: str
    left: int
    top: int
    right: int
    bottom: int
    size: int
    color: int
    focus: int
    text: str

    @property
    def box(self):
        return self.left, self.top, self.right, self.bottom

    def inside(self, other):
        return (other.left <= self.left < self.right <= other.right
                and other.top <= self.top < self.bottom <= other.bottom)

    def onscreen(self):
        return 0 <= self.left < self.right <= WIDTH and 0 <= self.top < self.bottom <= HEIGHT

    @classmethod
    def parse(cls, line):
        kind, *values, label = line.split("\t", 8)
        return cls(kind, *map(int, values), label)

def rgb565(color):
    return ((color >> 11) * 255 // 31, (color >> 5 & 63) * 255 // 63, (color & 31) * 255 // 31)

def capture(output, theme, fixture, board_name=BOARD, scenes=()):
    process = subprocess.run(
        [sys.executable, str(ROOT / "scripts/render_ui_preview.py"), "--board", board_name,
         "--locale", "zh-CN", "--theme", theme, "--device-fixtures", fixture, "--no-sheets",
         "--elements", "--jobs", "2", "--output", str(output),
         *[value for scene in scenes for value in ("--scene", scene)]],
        cwd=ROOT, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, check=False,
    )
    if process.returncode:
        raise AssertionError(process.stdout)
    manifest = json.loads((output / "boards.json").read_text())
    profile, = manifest["profiles"]
    board, = profile["boards"]
    assert board["id"] == board_name and board["page_mode"] == ("six" if board_name == BOARD else "one")
    if board_name == BOARD:
        assert board["screen_class"] == "medium" and board["input"] == "boot-alias"
        assert profile["display_config"][:4] == [240, 240, False, False]
    return profile["localized_scenes"]["zh-CN"], output / profile["profile"] / "zh-CN"

class St7789Acceptance(unittest.TestCase):
    def test_compact_countdown_keeps_time_and_full_list_position_visible(self):
        boards = (("esp32-s3-rgb-matrix", "dark", "64x64", 64),
                  ("bread-compact-wifi-128x64", "mono", "128x64-mono", 128))
        scenes = (("Startup auto-open", "2/3"), ("Startup auto-open full list", "16/16"))
        stages = ("15", "5", "cancelled")
        for board, theme, profile, width in boards:
            with TemporaryDirectory(prefix="xiaoke-compact-countdown-") as output:
                command = [sys.executable, str(ROOT / "scripts/render_ui_preview.py"),
                           "--board", board, "--theme", theme, "--device-fixtures", "normal",
                           "--no-sheets", "--elements", "--jobs", "2", "--output", output]
                command += [part for code in LANGUAGES for part in ("--locale", code)]
                command += [part for prefix, _ in scenes for stage in stages
                            for part in ("--scene", f"{prefix} {stage}")]
                subprocess.run(command, cwd=ROOT, check=True, capture_output=True, text=True)
                for code in LANGUAGES:
                    folder = Path(output) / profile / code
                    for prefix, position in scenes:
                        ledger = {stage: [Element.parse(line) for line in
                                         (folder / f"{prefix} {stage}.tsv").read_text().splitlines()]
                                  for stage in stages}
                        cards = [item for item in ledger["cancelled"] if item.kind == "card"]
                        for stage, items in ledger.items():
                            with self.subTest(board=board, locale=code, prefix=prefix, stage=stage):
                                page, = [item for item in items if item.kind == "page"]
                                self.assertEqual(page.text, position)
                                self.assertEqual(check_list_counter([list(asdict(item).values()) for item in items]), set())
                                self.assertEqual([item for item in items if item.kind == "card"], cards)
                                if stage == "cancelled":
                                    self.assertFalse(any(item.kind == "startup-countdown" for item in items))
                                    continue
                                notice, = [item for item in items if item.kind == "startup-countdown"]
                                ink, = [item for item in items if item.kind == "text" and item.text == notice.text]
                                self.assertIn(stage, ink.text)
                                self.assertTrue(ink.inside(notice))
                                self.assertLessEqual(notice.right, page.left)
                                if width == 64:
                                    with Image.open(folder / f"{prefix} {stage}.png") as pixels:
                                        self.assertEqual(pixels.size, (64, 64))
                                        center_y = (notice.top + notice.bottom) // 2
                                        self.assertEqual([pixels.getpixel((x, center_y)) for x in range(2, 7)],
                                                         [rgb565(notice.color)] * 5)
                                        self.assertNotEqual(pixels.getpixel((6, center_y)), pixels.getpixel((7, center_y)))
                                        self.assertEqual(pixels.getpixel((6, center_y - 1)), pixels.getpixel((7, center_y)))

    def test_compact_core_update_keeps_stage_and_both_actions_visible(self):
        expected = {"Core update in progress": "下载校验",
                    "Core update power notice": "请保持供电",
                    "Core update apps kept": "保留固件",
                    "Core update pairing kept": "保留登记"}
        stages = {"Core update local verification": "校验",
                  "Core update preparing": "准备存储 0%",
                  "Core update verifying": "校验 42%",
                  "Core update writing": "安装固件 100%"}
        scenes = (*[scene + suffix for scene in expected for suffix in ("", " focus 0", " focus 1")], *stages)
        boards = (("esp32-s3-rgb-matrix", "light", 64, 64),
                  ("esp32-s3-rgb-matrix", "dark", 64, 64),
                  ("bread-compact-wifi", "mono", 128, 32),
                  ("bread-compact-wifi-128x64", "mono", 128, 64))
        with TemporaryDirectory(prefix="xiaoke-compact-update-") as temporary, ThreadPoolExecutor(max_workers=2) as pool:
            base = Path(os.environ.get("XIAOKE_COMPACT_UPDATE_EVIDENCE_DIR", temporary))
            jobs = [pool.submit(capture, base / f"{board}-{theme}", theme,
                                "normal", board, scenes) for board, theme, _, _ in boards]
            for (board, theme, width, height), job in zip(boards, jobs):
                names, path = job.result()
                self.assertEqual(set(names), set(scenes))
                boxes = None
                for scene in scenes:
                    selected = int(scene.endswith(" focus 1"))
                    family = scene.rsplit(" focus ", 1)[0]
                    with self.subTest(board=board, theme=theme, scene=scene):
                        elements = list(map(Element.parse, (path / f"{scene}.tsv").read_text().splitlines()))
                        texts = [e for e in elements if e.kind in ("text", "clip-text")]
                        buttons = [e for e in elements if e.kind == "control"]
                        self.assertEqual([e.text for e in buttons], ["取消安装", "返回"])
                        self.assertEqual([e.focus for e in buttons], [int(i == selected) for i in range(2)])
                        copy = (expected | stages)[family]
                        self.assertIn(copy.replace(" ", ""), "".join(e.text for e in texts).replace(" ", ""))
                        self.assertFalse(any(e.kind == "clip-text" for e in texts))
                        self.assertEqual(any("%" in e.text for e in texts), "%" in copy)
                        self.assertFalse(any(e.kind == "ring" for e in elements))
                        for e in elements:
                            self.assertTrue(0 <= e.left < e.right <= width and 0 <= e.top < e.bottom <= height, e)
                        self.assertEqual((buttons[0].top, buttons[0].bottom), (buttons[1].top, buttons[1].bottom))
                        self.assertLessEqual(buttons[0].right, buttons[1].left)
                        if boxes is None:
                            boxes = [button.box for button in buttons]
                        self.assertEqual([button.box for button in buttons], boxes)
                        for button in buttons:
                            self.assertTrue(any(e.inside(button) for e in texts), button)
                        with Image.open(path / f"{scene}.png") as pixels:
                            self.assertEqual(pixels.size, (width, height))
                            if theme == "mono":
                                self.assertEqual(set(pixels.convert("RGB").getdata()), {(0, 0, 0), (255, 255, 255)})

    def test_exact_board_each_drawn_element_and_business_screens(self):
        settings = [(theme, fixture) for theme in ("light", "dark")
                    for fixture in ("normal", "missing-summary", "long-text")]
        evidence = os.environ.get("XIAOKE_240_EVIDENCE_DIR")
        with TemporaryDirectory(prefix="xiaoke-st7789-acceptance-") as temporary:
            base = Path(evidence or temporary)
            base.mkdir(parents=True, exist_ok=True)
            with ThreadPoolExecutor(max_workers=3) as pool:
                jobs = {key: pool.submit(capture, base / "-".join(key), *key) for key in settings}
                frames = {key: job.result() for key, job in jobs.items()}
            ledger = []
            for (theme, fixture), (names, directory) in frames.items():
                self.assertFalse(set(EXPECTED) - set(names))
                self.assertNotIn("Mobile network", names)
                self.assertTrue({"Next resident page", "Previous resident page", "System information", "Mine", "Latest"} <= set(names))
                self.assertTrue(set(VOICE_END_SCENES) <= set(names))
                voice_footer = None
                def installation_geometry(scene):
                    payload = (directory / (scene + ".tsv")).read_text()
                    return list(map(Element.parse, payload.splitlines()))
                def app_cards(scene):
                    return [e for e in installation_geometry(scene) if e.kind == "card"]
                self.assertEqual(app_cards("My apps offline"), app_cards("XIAOKE"))
                waiting = installation_geometry("Waiting to resume installation")
                writing = installation_geometry("Install app")
                for kind in ("title", "control"):
                    self.assertEqual([e.box for e in waiting if e.kind == kind],
                                     [e.box for e in writing if e.kind == kind])
                self.assertTrue(any(e.kind == "text" and e.text == "等待续装" for e in waiting))
                self.assertTrue(any(e.kind == "title" and e.text == "安装中" for e in writing))
                self.assertEqual(sum(e.kind == "text" and e.text == "安装中" for e in writing), 1)
                self.assertTrue(any(e.kind == "text" and e.text == "安装固件" for e in writing))
                self.assertEqual(sum(e.kind == "text" and e.text == "68%" for e in writing), 1)
                self.assertFalse(any(e.kind == "text" and "%" in e.text for e in waiting))
                if fixture == "normal":
                    waiting_app = next(e for e in waiting if e.kind == "text" and e.text == "小智语音助手")
                    writing_app = next(e for e in writing if e.kind == "text" and e.text == "小智语音助手")
                    self.assertEqual(waiting_app.box, writing_app.box)
                for scene in names:
                    with self.subTest(theme=theme, fixture=fixture, scene=scene):
                        image_path = directory / (scene + ".png")
                        trace = directory / (scene + ".tsv")
                        elements = list(map(Element.parse, trace.read_text().splitlines()))
                        with Image.open(image_path) as image:
                            self.check_frame(scene, fixture, image, elements)
                            if scene.startswith("Download focus "):
                                self.check_reference_actions(theme, fixture, scene, image, elements)
                        if scene in VOICE_END_SCENES:
                            notices = [e for e in elements if e.kind == "text" and e.text == "对话已结束"]
                            self.assertEqual(len(notices), 1)
                            notice, = notices
                            self.assertGreaterEqual(notice.top, 216)
                            self.assertTrue(all(e.bottom <= 216 for e in elements if e.kind == "control"))
                            if voice_footer is None:
                                voice_footer = notice
                            self.assertEqual(notice, voice_footer)
                        ledger.append({"theme": theme, "fixture": fixture, "scene": scene,
                                       "image_sha256": hashlib.sha256(image_path.read_bytes()).hexdigest(),
                                       "trace_sha256": hashlib.sha256(trace.read_bytes()).hexdigest(),
                                       "elements": [asdict(element) for element in elements]})

            if evidence:
                report = {
                    "board": BOARD, "evidence_level": "host renderer and framebuffer",
                    "coverage": {"frames": len(ledger), "elements": sum(len(row["elements"]) for row in ledger),
                                 "roles": dict(Counter(e["kind"] for row in ledger for e in row["elements"])),
                                 "fixtures": [list(key) for key in settings]},
                    "checks_per_element": {
                        "positive": "record actual displayed element and check its type, visible bounds and pixels",
                        "negative": "reject the same element with its complete box moved out of the panel",
                        "boundary": "accept the same extent flush with each valid panel edge and reject one pixel over",
                    },
                    "frames": ledger,
                }
                (base / "frame-cases.json").write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n")

    def check_frame(self, scene, fixture, image, elements):
        self.assertEqual(image.size, (WIDTH, HEIGHT))
        self.assertEqual(sum(e.kind == "title" for e in elements), 1)
        self.assertTrue(any(e.kind == "text" for e in elements))
        texts = [e for e in elements if e.kind == "text"]
        controls = [e for e in elements if e.kind == "control"]
        if scene == "XIAOKE" and fixture == "normal":
            icons = [image.crop(e.box) for e in elements if e.kind == "icon"]
            self.assertEqual(len(icons), 3)
            centers = [icon.crop((icon.width // 4, icon.height // 4,
                                  3 * icon.width // 4, 3 * icon.height // 4)) for icon in icons]
            self.assertEqual(len({center.tobytes() for center in centers}), 3)
            for center in centers:
                self.assertGreater(len(center.getcolors()), 2)
        all_labels = {e.text for e in elements}
        self.assertEqual(check_list_counter([(e.kind, *e.box, e.size, e.color, e.focus, e.text)
                                             for e in elements]), set())
        resident_pages = {
            "XIAOKE", "Mine", "Latest", "Community picks", "Downloads", "System information",
            "Next resident page", "Previous resident page", "LAN system address and PIN",
            "Current installation entry", "Device information offline", "Device information unregistered",
        }
        if scene in resident_pages:
            self.assertFalse(any(e.kind in {"header-back", "list-back"} or
                                 e.kind in {"control", "card", "row"} and e.text == "返回"
                                 for e in elements))
        if scene in {"Next resident page", "Previous resident page"}:
            expected = "我的" if scene == "Next resident page" else "系统信息"
            self.assertIn(expected, [e.text for e in elements if e.kind == "title"])
        if scene in ("XIAOKE", "My apps offline") and fixture == "normal":
            applications = {"小智 AI", "贪吃蛇", "专注计时"}
            cards = [element for element in elements if element.kind == "card" and element.text in applications]
            self.assertEqual({element.text for element in cards}, applications)
            self.assertEqual({element.bottom - element.top for element in cards}, {40})
            self.assertEqual({(element.left, element.right) for element in cards}, {(8, 232)})
            self.assertEqual([element.text for element in elements if element.kind == "page"], ["1/3"])
        if scene == "My apps offline":
            offline, = (e for e in texts if e.text == "离线，可打开已安装固件")
            self.assertGreaterEqual(offline.top, 216)
        if scene == "App saved" or scene.startswith("App saved focus "):
            self.assertIn("已收藏", [e.text for e in texts])
        if scene == "Save failed" or scene.startswith("Save failed focus "):
            self.assertIn("收藏未保存，请重试", [e.text for e in texts])
        task_and_guidance = {"Remove", "Remove confirm focus", "Remove failed", "Remove busy",
                             "Replace app in place", "Replace app in place focus 1",
                             "Registration checking", "Register device", "Core update in progress",
                             "Installing with Wi-Fi sharing", "WIFI SETUP", "Storage unavailable"}
        empty_lists = {"No app to remove", "Market empty", "Market offline", "Market unavailable"}
        if scene in task_and_guidance | empty_lists:
            placement, = [e for e in elements if e.kind == "status-placement"]
            self.assertEqual(placement.focus, 26)
        if scene in {"Current installation entry", "Current installation active entry"} and fixture == "normal":
            state = "安装中" if scene == "Current installation active entry" else "安装已暂停"
            button, = [e for e in controls if e.text == "查看安装任务"]
            phase, = [e for e in texts if e.text.startswith(state)]
            app, = [e for e in texts if e.text == "小智语音助手"]
            self.assertGreaterEqual(phase.size, 14)
            self.assertLessEqual(phase.bottom, app.top)
            self.assertLess(app.bottom, button.top)
        for value in ABSENT.get(scene, ()):
            self.assertNotIn(value, {e.text for e in controls})
        for value in EXPECTED.get(scene, ()):
            if fixture == "normal" or scene not in ("XIAOKE", "LAN system address and PIN",
                                                     "Current installation entry", "Current installation active entry"):
                self.assertIn(value, all_labels)
        for e in elements:
            self.assertIn(e.kind, ELEMENT_KINDS)
            self.assertTrue(e.onscreen(), e)
            self.assertFalse(replace(e, left=-e.right, right=e.left - e.right).onscreen())
            edge = replace(e, left=WIDTH - (e.right - e.left), right=WIDTH)
            self.assertTrue(edge.onscreen())
            self.assertFalse(replace(edge, left=edge.left + 1, right=WIDTH + 1).onscreen())
            edge = replace(e, top=HEIGHT - (e.bottom - e.top), bottom=HEIGHT)
            self.assertTrue(edge.onscreen())
            self.assertFalse(replace(edge, top=edge.top + 1, bottom=HEIGHT + 1).onscreen())
            if e.kind == "text":
                # Read actual foreground ink. An allocated box alone does not
                # prove the font had a printable glyph in the frame.
                glyph = image.crop(e.box)
                if e.text == "-/-":
                    # At 12 px these antialiased strokes have no fully opaque pixels.
                    self.assertGreater(len(glyph.getcolors(256)), 1, e)
                else:
                    self.assertIn(rgb565(e.color), glyph.getdata(), e)
            elif e.kind == "control":
                self.assertTrue(any(t.text in (e.text, SHORT.get(e.text)) and t.inside(e) for t in texts), e)
            elif e.kind == "header-divider":
                self.assertEqual(e.box, (8, 25, 232, 26))
                self.assertEqual(image.crop(e.box).getcolors(), [(224, rgb565(e.color))])
            elif e.kind in {"ring", "icon"}:
                colors = image.crop(e.box).getcolors(WIDTH * HEIGHT)
                self.assertGreater(len(colors), 1, e)
        self.assertLessEqual(sum(e.focus == 1 for e in controls), 1)
        for i, first in enumerate(controls):
            for second in controls[i + 1:]:
                if first.top == second.top:
                    self.assertEqual((first.bottom, first.size), (second.bottom, second.size))
                    self.assertLessEqual(first.right, second.left)
        if scene in {"Download", "Download focus 0", "Download focus 1"}:
            labels = [next(t for t in texts if t.text == c.text) for c in controls]
            self.assertEqual([label.text for label in labels], ["取消安装", "返回"])
            self.assertEqual(len({label.top for label in labels}), 1)
            ink_tops, ink_bottoms = [], []
            for control, label in zip(controls, labels):
                background = rgb565(control.color)
                for i in range(len(label.text)):
                    left = label.left + i * label.size
                    glyph = image.crop((left, label.top, left + label.size, label.bottom))
                    rows = [y for y in range(glyph.height)
                            if any(glyph.getpixel((x, y)) != background for x in range(glyph.width))]
                    self.assertTrue(rows, label.text[i])
                    ink_tops.append(rows[0])
                    ink_bottoms.append(rows[-1])
            self.assertLessEqual(max(ink_tops) - min(ink_tops), 1)
            self.assertEqual(len(set(ink_bottoms)), 1)
        if scene.startswith("Core update in progress"):
            self.assertNotIn("启动器更新已暂停", all_labels)
            self.assertFalse(any(label.endswith("%") for label in all_labels))
            ring, = (e for e in elements if e.kind == 'ring')
            self.assertEqual(ring.left + ring.right, WIDTH)
            if scene[-1:] in {"0", "1"}:
                self.assertEqual([i for i, control in enumerate(controls) if control.focus == 1], [int(scene[-1])])
        if scene == "Core update paused":
            self.assertFalse(any(e.kind == 'ring' for e in elements))
        if scene == "XIAOKE":
            if fixture == "normal":
                caption = next(t for t in texts if t.text.startswith("语音聊天"))
                self.assertGreaterEqual(len(image.crop(caption.box).getcolors(32)), 4, caption)
            if fixture == "missing-summary":
                self.assertFalse(any("随时陪你聊一聊" in text.text for text in texts))
                self.assertIn("小智 AI", all_labels)
            elif fixture == "long-text":
                self.assertTrue(any(text.text.startswith("城市漫步 FM") for text in texts))
        if scene == "WIFI SETUP" and fixture == "long-text":
            self.assertIn("Xiaoke-1234-5678-9023-4567-89012", all_labels)

    def check_reference_actions(self, theme, fixture, scene, image, elements):
        frame = next(row for row in APPLE['install_reference'][theme]['frames'] if row['scene'] == scene)
        palette = APPLE['palette'][theme]
        background = rgb565(reference_rgb565(palette['bg']))
        self.assertEqual(image.getpixel((0, 0)), background)
        actions = [e for e in elements if e.kind == 'control']
        self.assertEqual(len(actions), len(frame['controls']))
        for actual, expected in zip(actions, frame['controls']):
            # The specification routes the second action to the origin page.
            self.assertEqual((actual.text, list(actual.box), actual.size, actual.focus),
                             (expected['label'], expected['box'], expected['font'], int(expected['focused'])))
            # Apply the current neutral action surface to the reference geometry.
            fill = reference_rgb565(expected['fill'] if expected['focused'] else palette['secondary'])
            self.assertEqual(actual.color, fill)
            self.assertEqual(image.getpixel((actual.left, actual.top)), background)
            self.assertEqual(image.getpixel((actual.left + 1, (actual.top + actual.bottom) // 2)),
                             rgb565(fill))
        ring, = (e for e in elements if e.kind == 'ring')
        self.assertEqual(ring.size, frame['progress'])
        self.assertEqual(ring.left + ring.right, image.width)
        texts = [e for e in elements if e.kind in ('text', 'clip-text')]
        caption, body, title = frame['text_sizes']
        if fixture == 'long-text':
            # The overflow rule uses the existing caption tier for the scrolling app name.
            name, = (e for e in texts if e.text.startswith('城市漫步 FM'))
            self.assertEqual((name.kind, name.size), ('clip-text', caption))
        self.assertEqual({e.size for e in texts}, {caption, body, title})
        self.assertEqual(sum(e.text == f"{frame['progress']}%" for e in texts), 1)

if __name__ == "__main__":
    unittest.main()
