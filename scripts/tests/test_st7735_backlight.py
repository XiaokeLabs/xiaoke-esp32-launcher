"""Verify the exact ST7735 board keeps its backlight off through the first frame."""

import os
from pathlib import Path
import shlex
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]


class BacklightStartupTest(unittest.TestCase):
    def test_first_full_frame_and_indexed_stripes(self):
        board = ROOT / "main/boards/xiaoke/bread-compact-st7735-3key/base_board.cc"
        source = board.read_text()
        self.assertIn(".backlight = -1,", source)
        start = source.index("class BreadSt7735 final")
        implementation = source[start:source.index("DECLARE_BOARD(BreadSt7735)", start)]
        stubs = r'''
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <vector>
#include "primary_button_input.hpp"
constexpr int BOARD_DISPLAY_BL_GPIO = 42;
constexpr int BOARD_LCD_HEIGHT = 80;
constexpr int BOARD_BTN_BACK_GPIO = 0;
constexpr int kConfig = 0, create_panel = 0;
using portMUX_TYPE = int;
constexpr int portMUX_INITIALIZER_UNLOCKED = 0;
void portENTER_CRITICAL(portMUX_TYPE*) {}
void portEXIT_CRITICAL(portMUX_TYPE*) {}
using gpio_num_t = int;
int gpio_get_level(gpio_num_t) { return 1; }
int64_t esp_timer_get_time() { return 0; }
struct esp_timer_create_args_t {
    void (*callback)(void*) = nullptr;
    void* arg = nullptr;
    const char* name = nullptr;
};
using esp_timer_handle_t = const esp_timer_create_args_t*;
int esp_timer_create(const esp_timer_create_args_t* args, esp_timer_handle_t* handle) {
    static esp_timer_create_args_t timer;
    timer = *args;
    *handle = &timer;
    return 0;
}
int esp_timer_start_periodic(esp_timer_handle_t handle, int period) {
    assert(handle && handle->callback && period == 2000);
    return 0;
}
#define ESP_ERROR_CHECK(call) assert((call) == 0)
enum Event { BacklightOff, PanelReady, TransferDone, ScanSettle, BacklightOn };
std::vector<Event> events;
constexpr unsigned pdMS_TO_TICKS(unsigned milliseconds) { return milliseconds; }
void vTaskDelay(unsigned ticks) {
    assert(ticks >= 50);
    events.push_back(ScanSettle);
}
struct VoiceAudioConfig {
    enum class Codec { I2sSimplex } codec;
    int bclk, ws, dout, mic_bclk, mic_ws, din;
};
struct SpiBoard {
    SpiBoard(int, int) {}
    virtual bool VoiceAudioProfile(VoiceAudioConfig&) const = 0;
    virtual bool TakePrimaryButtonInput(PrimaryButtonInput&) = 0;
    void Initialize() {
        InitializePower();
        InitializeInputs();
        events.push_back(PanelReady);
    }
    void FlushDisplay(const uint16_t *pixels) {
        for (int y = 0; y < BOARD_LCD_HEIGHT; y += 8) FlushDisplayRows(pixels, y, 8);
    }
    virtual void FlushDisplayRows(const uint16_t *pixels, int y, int rows) {
        assert(pixels && y >= 0 && rows > 0 && y + rows <= BOARD_LCD_HEIGHT);
        events.push_back(TransferDone);
    }
protected:
    virtual void InitializePower() = 0;
    virtual void InitializeInputs() = 0;
    static void SetOutput(int pin, bool high) {
        assert(pin == BOARD_DISPLAY_BL_GPIO);
        events.push_back(high ? BacklightOn : BacklightOff);
    }
};
'''
        test = r'''
int main() {
    uint16_t pixel = 0;
    BreadSt7735 board;
    board.Initialize();
    assert((events == std::vector<Event>{BacklightOff, PanelReady}));
    board.FlushDisplay(&pixel);
    std::vector<Event> whole{BacklightOff, PanelReady};
    whole.insert(whole.end(), 10, TransferDone);
    whole.push_back(ScanSettle);
    whole.push_back(BacklightOn);
    assert(events == whole);
    board.FlushDisplayRows(&pixel, 0, 4);
    assert(events.back() == TransferDone);

    events.clear();
    board.Initialize();
    board.FlushDisplayRows(&pixel, 4, 76);
    assert((events == std::vector<Event>{BacklightOff, PanelReady, TransferDone}));
    for (int y = 0; y < BOARD_LCD_HEIGHT; y += 4) {
        board.FlushDisplayRows(&pixel, y, 4);
        assert(events.back() == (y == 76 ? BacklightOn : TransferDone));
    }
    assert(events[events.size() - 2] == ScanSettle);
    board.FlushDisplay(&pixel);
    assert(events.back() == TransferDone);
    std::puts("Full-frame, indexed-stripe, out-of-order and subsequent flush checks passed");
}
'''
        with tempfile.TemporaryDirectory() as name:
            folder = Path(name)
            harness = folder / "test.cpp"
            harness.write_text(stubs + implementation + test)
            executable = folder / "backlight"
            compiler = shlex.split(os.environ.get("CXX", "c++"))
            subprocess.run([*compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            "-I", str(ROOT / "main/boards/common"), str(harness),
                            "-o", str(executable)], check=True)
            subprocess.run([str(executable)], check=True, timeout=10)
