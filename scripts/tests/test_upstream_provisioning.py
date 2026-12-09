"""Exercise Cardputer provisioning gestures and the pinned PIN audio playback."""
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class UpstreamProvisioningTests(unittest.TestCase):
    def run_cpp(self, source, *args):
        with tempfile.TemporaryDirectory(prefix="xiaoke-provisioning-") as tmp:
            path = Path(tmp)
            (path / "test.cc").write_text(source)
            subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            "-fsanitize=address,undefined", "-I", str(ROOT / "main"),
                            str(path / "test.cc"), "-o", str(path / "test")], check=True)
            subprocess.run([str(path / "test"), *map(str, args)], check=True)

    def test_board_keyboard_mapping_and_provisioning_actions(self):
        self.run_cpp(r'''
#include "boards/m5stack/cardputer-adv/wifi_keyboard.hpp"
#include <cassert>
using namespace cardputer_setup;
int main() {
    uint64_t seen = 0;
    int valid = 0;
    for (unsigned code = 0; code < 128; ++code) {
        const int key = LogicalKey(code);
        if (key < 0) continue;
        assert((seen & (1ULL << key)) == 0);
        seen |= 1ULL << key;
        ++valid;
    }
    assert(valid == 56);
    bool caps = false;
    assert(Character(LogicalKey(11), 0, caps) == '2');
    assert(Character(16, 0, caps) == 'w');
    assert(Character(31, 0, caps) == 's');
    assert(Character(39, 0, caps) == ';');
    assert(Character(53, 0, caps) == '.');
    assert(Character(41, 0, caps) == '\n');
    assert(Character(13, 0, caps) == Delete);
    assert(Character(0, 0, caps) == '`');
    assert(Character(0, 1ULL << 42, caps) == Escape);
    assert(Character(29, 0, caps) == 0 && caps);
    assert(Character(16, 0, caps) == 'W');
    assert(Character(16, 1ULL << 28, caps) == 'w');
    assert(Character(2, 1ULL << 28, caps) == '@');

    Setup flow;
    assert(flow.Handle(Escape, 0, "", false) == Command::Back);
    assert(flow.Handle('w', 0, "", false) == Command::None && flow.page == Page::Scan);
    assert(flow.Handle('\n', 0, "", false) == Command::None && flow.page == Page::Scan);
    flow.Handle(';', 2, "", false);
    assert(flow.selected == 0);
    flow.Handle('.', 2, "", false);
    flow.Handle('.', 2, "", false);
    assert(flow.selected == 1);
    assert(flow.Handle('\n', 2, "secured", true) == Command::None && flow.page == Page::Password);
    assert(flow.Handle('\n', 0, "", false) == Command::None);
    flow.Handle('x', 0, "", false);
    flow.Handle(Delete, 0, "", false);
    flow.Handle('`', 0, "", false);
    assert(flow.password == "`");
    assert(flow.Handle('\n', 0, "", false) == Command::Connect && flow.ssid == "secured");
    flow.ConnectResult(false);
    assert(flow.Handle('\n', 0, "", false) == Command::None && flow.page == Page::Password);
    assert(flow.password == "`");
    flow.Handle(Escape, 0, "", false);
    assert(flow.page == Page::Scan && flow.selected == 1 && flow.password.empty());
    assert(flow.Handle('\n', 2, "open", false) == Command::Connect && flow.password.empty());
    flow.ConnectResult(true);
    assert(flow.Handle(Escape, 0, "", false) == Command::None && flow.page == Page::Success);
    assert(flow.Handle('\n', 0, "", false) == Command::Finish);

    Setup saved;
    saved.Handle('s', 0, "", false);
    assert(saved.page == Page::Saved);
    assert(saved.Handle(Delete, 0, "", false) == Command::None);
    assert(saved.Handle(Delete, 1, "old", true) == Command::Forget);
    assert(saved.Handle('\n', 1, "existing", true) == Command::ConnectSaved);
    saved.ConnectResult(false);
    saved.Handle('\n', 0, "", false);
    assert(saved.page == Page::Password);
    saved.Handle(Escape, 0, "", false);
    saved.Handle('w', 0, "", false);
    assert(saved.page == Page::Manual && !saved.password_field);
    assert(saved.Handle('\n', 0, "", false) == Command::None);
    for (int i = 0; i < 80; ++i) saved.Handle('a', 0, "", false);
    assert(saved.ssid.size() == 32);
    saved.Handle('\t', 0, "", false);
    for (int i = 0; i < 80; ++i) saved.Handle('b', 0, "", false);
    assert(saved.password.size() == 64);
    saved.Handle(Delete, 0, "", false);
    assert(saved.password.size() == 63 && saved.ssid.size() == 32);
    assert(saved.Handle('\n', 0, "", false) == Command::Connect);
}
''')

    def test_actual_assets_and_pin_playback(self):
        directory = ROOT / "main/voice/registration"
        manifest = json.loads((directory / "UPSTREAM.json").read_text())
        self.assertEqual(set(manifest["locales"]), {p.stem for p in (ROOT / "i18n/locales").glob("*.json")})
        self.assertEqual(manifest["license"], "MIT")
        self.assertEqual(hashlib.sha256((ROOT / manifest["license_file"]).read_bytes()).hexdigest(),
                         manifest["license_sha256"])
        assets = []
        for locale, asset in manifest["locales"].items():
            path = directory / f"{locale}.bin"
            self.assertEqual(len(asset["sources"]), 10)
            self.assertEqual(hashlib.sha256(path.read_bytes()).hexdigest(), asset["sha256"])
            assets.append(path)
        self.run_cpp(r'''
#include "voice/registration_audio.hpp"
#include <cassert>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <vector>
int main(int argc, char **argv) {
    using namespace registration_audio;
    assert(!ValidCode(nullptr) && !ValidCode("") && !ValidCode("00000") &&
           !ValidCode("0000000") && !ValidCode("000 01") && ValidCode("012345"));
    for (int i = 1; i < argc; ++i) {
        std::ifstream stream(argv[i], std::ios::binary);
        const std::vector<uint8_t> data((std::istreambuf_iterator<char>(stream)), {});
        Clip clips[10];
        assert(ReadClips(data.data(), data.size(), clips));
        assert(!ReadClips(data.data(), data.size() - 1, clips));

        const auto play = [&](const char *code, auto keep, bool success) {
            std::vector<int16_t> pcm;
            assert(Play(data.data(), data.size(), code, [&](const int16_t *samples, size_t count) {
                assert(count > 0 && count <= 320 && count % 2 == 0);
                pcm.insert(pcm.end(), samples, samples + count);
                return true;
            }, keep) == success);
            return pcm;
        };
        const auto yes = [] { return true; };
        assert(play("0123", yes, false).empty());
        assert(play("012345", [] { return false; }, false).empty());
        unsigned frames = 0;
        assert(play("012345", [&] { return ++frames < 3; }, false).size() == 640);
        assert(!Play(data.data(), data.size(), "012345",
                     [](const int16_t *, size_t) { return false; }, yes));
        std::vector<int16_t> expected;
        for (char digit : std::string("098017")) {
            const auto pcm = play(std::string(6, digit).c_str(), yes, true);
            const auto length = clips[digit - '0'].samples * 2;
            assert(length >= 800 && pcm.size() == 6 * length);
            assert(std::any_of(pcm.begin(), pcm.begin() + length,
                               [](int16_t v) { return std::abs(v) > 1500; }));
            expected.insert(expected.end(), pcm.begin(), pcm.begin() + length);
        }
        assert(play("098017", yes, true) == expected);
    }
}
''', *assets)
