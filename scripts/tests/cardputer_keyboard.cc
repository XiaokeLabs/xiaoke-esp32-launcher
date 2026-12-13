#include "board.h"
#include "voice/profile.hpp"
#include "ui/primary_click.hpp"
#include <cassert>
#include <deque>

using esp_err_t = int;
using i2c_master_bus_handle_t = void *;
using i2c_master_dev_handle_t = void *;
using gpio_num_t = int;
using i2c_port_num_t = int;
constexpr int ESP_OK = 0, ESP_ERR_INVALID_ARG = -1, ESP_ERR_INVALID_STATE = -2;
constexpr int SOC_HP_I2C_NUM = 2, I2C_NUM_0 = 0, I2C_CLK_SRC_DEFAULT = 0;
constexpr int GPIO_NUM_8 = 8, GPIO_NUM_9 = 9, I2C_ADDR_BIT_LEN_7 = 0;
#define ESP_ERROR_CHECK(x) assert((x) == ESP_OK)
struct i2c_master_bus_config_t {
    int i2c_port, sda_io_num, scl_io_num, clk_source, glitch_ignore_cnt;
    struct { bool enable_internal_pullup; } flags;
};
struct i2c_device_config_t { int dev_addr_length, device_address, scl_speed_hz; };

enum class Fault { None, Bus, Attach, Setup, Status, Fifo, Ack };
static Fault fault;
static int skip, calls, buses, devices;
static int64_t now;
static bool overflow, boot;
static std::deque<uint8_t> fifo;

int64_t esp_timer_get_time() { return now; }
bool fail(Fault where) {
    ++calls;
    if (fault != where) return false;
    if (skip > 0) {
        --skip;
        return false;
    }
    fault = Fault::None;
    return true;
}
int i2c_master_get_bus_handle(int, void **) { return -1; }
int i2c_new_master_bus(const i2c_master_bus_config_t *, void **bus) {
    *bus = &buses;
    if (fail(Fault::Bus)) return -1;
    assert(++buses == 1);
    return ESP_OK;
}
int i2c_del_master_bus(void *bus) {
    assert(bus == &buses && !devices && --buses == 0);
    return ESP_OK;
}
int i2c_master_bus_add_device(void *bus, const i2c_device_config_t *cfg, void **device) {
    assert(bus == &buses && buses && cfg->device_address == 0x34);
    *device = &devices;
    if (fail(Fault::Attach)) return -1;
    assert(++devices == 1);
    return ESP_OK;
}
int i2c_master_bus_rm_device(void *device) {
    assert(device == &devices && --devices == 0);
    return ESP_OK;
}
int i2c_master_transmit_receive(void *device, const uint8_t *reg, size_t, uint8_t *value, size_t, int) {
    assert(device == &devices && devices);
    if (*reg == 2) {
        if (fail(Fault::Status)) return -1;
        *value = overflow ? 8 : 0;
    } else {
        assert(*reg == 4);
        if (fail(Fault::Fifo)) return -1;
        *value = fifo.empty() ? 0 : fifo.front();
        if (!fifo.empty()) fifo.pop_front();
    }
    return ESP_OK;
}
int i2c_master_transmit(void *device, const uint8_t *data, size_t, int) {
    assert(device == &devices && devices);
    if (fail(data[0] == 2 ? Fault::Ack : Fault::Setup)) return -1;
    if (data[0] == 2) overflow = false;
    return ESP_OK;
}

bool Board::StartNetwork() { return false; }
bool Board::ConfigureNetwork() { return false; }
bool Board::NetworkConnected() const { return false; }
bool Board::SynchronizeClock() { return false; }
bool Board::ButtonPressed(BoardButton) { return false; }
bool Board::ButtonRead(BoardButton b) { return boot && b == BoardButton::Ok; }
Board &Board::GetInstance() { return *create_board(); }
constexpr int esp_lcd_new_panel_st7789 = 0;
struct SpiBoardConfig {
    const char *type;
    int width, height, mosi, sclk, cs, dc, reset, backlight, spi_mode, clock_hz, offset_x, offset_y;
    bool mirror_x, mirror_y, swap_xy, invert, bgr, backlight_active_low;
    int action, up, down;
    bool sio_mode;
};
struct SpiBoard : Board {
    SpiBoard(const SpiBoardConfig &, int) {}
    void Initialize() override { InitializeInputs(); }
    virtual void InitializeInputs() = 0;
    void FlushDisplay(const uint16_t *) override {}
    const char *name() const override { return ""; }
    const char *type() const override { return ""; }
    int DisplayWidth() const override { return 240; }
    int DisplayHeight() const override { return 135; }
};

#include "boards/m5stack/cardputer-adv/base_board.cc"

void key(int index, bool down = true) {
    for (int code = 1; code < 128; ++code)
        if (cardputer_setup::LogicalKey(code) == index) {
            fifo.push_back(code | (down ? 0x80 : 0));
            return;
        }
    assert(false);
}

void recover(CardputerBase &board) {
    assert(fault == Fault::None);
    int previous = calls;
    now += 249999;
    assert(!board.ButtonRead(BoardButton::Ok) && calls == previous);
    key(41); // A stale Enter must be discarded during reinitialization.
    ++now;
    assert(!board.ButtonPressed(BoardButton::Ok) && fifo.empty() && calls > previous);
    now += 10000;
    key(41);
    assert(board.ButtonRead(BoardButton::Ok) && board.ButtonPressed(BoardButton::Ok));
    assert(!board.ButtonPressed(BoardButton::Ok));
    now += 10000;
    key(41, false);
    assert(!board.ButtonRead(BoardButton::Ok));
}

int main() {
    for (auto failure : {Fault::Bus, Fault::Attach, Fault::Setup, Fault::Fifo, Fault::Ack}) {
        CardputerBase board;
        fault = failure;
        board.Initialize();
        recover(board);
    }
    for (auto failure : {Fault::Status, Fault::Fifo, Fault::Ack}) {
        for (bool full : {false, true}) {
            CardputerBase board;
            board.Initialize();
            now += 10000;
            for (auto index : {39, 53, 13, 41}) key(index);
            assert(board.ButtonRead(BoardButton::Ok));
            base_ui::PrimaryClick click;
            click.UpdateLevel(true, now, true, board.PrimaryButtonSource());
            now += 650000;
            overflow = full;
            fault = failure;
            key(41, false);
            assert(!board.ButtonRead(BoardButton::Ok));
            PrimaryButtonInput input;
            assert(board.TakePrimaryButtonInput(input) && input.overflow);
            assert(!board.TakePrimaryButtonInput(input));
            click.Replay(input, now, true, [](bool down, base_ui::PrimaryAction action, uint8_t) {
                assert(!down && action == base_ui::PrimaryAction::None);
            });
            assert(!click.InProgress());
            for (auto button : {BoardButton::Up, BoardButton::Down, BoardButton::Back}) {
                assert(!board.ButtonRead(button) && !board.ButtonPressed(button));
                assert(board.TakeNavigationCancellation(button));
                assert(!board.TakeNavigationCancellation(button));
            }
            recover(board);
        }
    }
    {
        CardputerBase board;
        board.Initialize();
        boot = true;
        assert(board.ButtonRead(BoardButton::Ok));
        for (int i = 0; i < 20; ++i) {
            now += 250000;
            fault = Fault::Fifo;
            assert(board.ButtonRead(BoardButton::Ok) && fault == Fault::None);
            PrimaryButtonInput input;
            assert(!board.TakePrimaryButtonInput(input));
            assert(board.PrimaryButtonSource() == PrimaryButtonSources::Native);
            assert(base_i2c::Find(8, 9) == &buses && devices == 1);
        }
        boot = false;
        assert(!board.ButtonRead(BoardButton::Ok));
        recover(board);
    }
    {
        // Overflow without a bus error also invalidates a held key. Discard
        // the full hardware queue without discarding the next fresh press.
        CardputerBase board;
        board.Initialize();
        key(39);
        now += 10000;
        assert(board.ButtonRead(BoardButton::Up));
        overflow = true;
        for (int i = 0; i < 10; ++i) key(41);
        now += 10000;
        assert(!board.ButtonPressed(BoardButton::Up) && !board.ButtonRead(BoardButton::Ok));
        assert(fifo.empty() && !overflow && board.TakeNavigationCancellation(BoardButton::Up));
        key(53);
        now += 10000;
        assert(board.ButtonPressed(BoardButton::Down) && board.ButtonRead(BoardButton::Down));
        assert(!board.ButtonPressed(BoardButton::Down));
        key(53, false);
        now += 10000;
        assert(!board.ButtonRead(BoardButton::Down));
    }
    for (auto failure : {Fault::Fifo, Fault::Ack}) {
        CardputerBase board;
        board.Initialize();
        board.CaptureKeys(true);
        now += 10000;
        key(29); key(30); key(41);
        fault = failure;
        skip = failure == Fault::Fifo ? 2 : 0;
        assert(!board.TakeKey() && fault == Fault::None);
        now += 250000;
        assert(!board.TakeKey() && fifo.empty());
        key(30);
        now += 10000;
        assert(board.TakeKey() == 'a' && !board.TakeKey());
    }
    assert(!devices && !buses && !base_i2c::Find(8, 9));
}
