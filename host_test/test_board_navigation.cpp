#include "test_harness.h"
#include <string>
#include "../main/boards/common/debounced_navigation.hpp"
#include "../main/boards/common/three_key_navigation.hpp"
#include "../main/boards/folotoy/ai-passport/adc_keys.hpp"
#include "../main/boards/common/navigation_input.hpp"
#include "../main/ui/pointer_gestures.hpp"
#include "../main/ui/primary_click.hpp"
#include "../main/ui/list_renderer.hpp"
#include "../main/boards/common/keyboard_navigation.hpp"
#include "../components/esp_lcd_touch_cst3530/include/cst3530_frame.h"
#include "../components/esp_lcd_axs15231b/include/axs15231b_frame.h"
#include "../main/boards/espressif/esp32-s3-box-lite/adc_keys.hpp"
#include <algorithm>
#include <vector>

namespace {
int64_t now = 1000;
int levels[64];
void reset() { now = 1000; std::fill(std::begin(levels), std::end(levels), 1); }
void key(NavigationInput &input, int pin, bool down) {
    levels[pin] = !down;
    input.Read(BoardButton::Back);
    now += 31000;
    input.Read(BoardButton::Back);
}
}
int64_t esp_timer_get_time() { return now; }
int gpio_config(const gpio_config_t *) { return ESP_OK; }
int gpio_get_level(gpio_num_t pin) { return levels[pin]; }

int run_board_navigation_tests() {
    TestStats s{};
    using base_ui::PrimaryAction;
    using base_ui::PrimaryClick;
    {
        reset();
        NavigationInput input(0, 1, 2, false, -1, false, 4);
        input.Initialize();
        key(input, 0, true);
        EXPECT(&s, input.PrimarySource() == 1 && input.Read(BoardButton::Ok));
        key(input, 4, true);
        key(input, 0, false);
        now += 750000;
        EXPECT(&s, !input.Read(BoardButton::Ok) && !input.LongPress(BoardButton::Back, 700));
        key(input, 4, false);
        key(input, 4, true);
        EXPECT(&s, input.PrimarySource() == 2 && input.Read(BoardButton::Ok));
    }
    {
        PrimaryClick click;
        EXPECT(&s, click.UpdateLevel(true, 1000, true, 1) == PrimaryAction::None);
        EXPECT(&s, click.UpdateLevel(false, 50000, true, 0) == PrimaryAction::None);
        EXPECT(&s, click.UpdateLevel(true, 90000, true, 2) == PrimaryAction::None);
        EXPECT(&s, click.UpdateLevel(false, 140000, true, 0) == PrimaryAction::None);
        EXPECT(&s, click.UpdateLevel(false, 401000, true, 0) == PrimaryAction::Execute);
        EXPECT(&s, click.UpdateLevel(true, 430000, true, 2) == PrimaryAction::None);
        EXPECT(&s, click.UpdateLevel(false, 490000, true, 0) == PrimaryAction::None);
        EXPECT(&s, click.UpdateLevel(true, 530000, true, 2) == PrimaryAction::None);
        EXPECT(&s, click.UpdateLevel(false, 590000, true, 0) == PrimaryAction::Back);
    }
    for (int gap : {16, 21, 24, 27}) {
        PrimaryButtonSampler sampler;
        PrimaryClick click;
        std::vector<PrimaryAction> actions;
        auto remember = [&](bool, PrimaryAction action, uint8_t) {
            if (action != PrimaryAction::None) actions.push_back(action);
        };
        // The display task observes the first press, then stalls across the release.
        for (int ms = 0; ms <= 240; ms += 2) {
            sampler.Sample((ms >= 10 && ms < 85) || (ms >= 85 + gap && ms < 160 + gap), ms * 1000);
            if (ms == 60 || ms == 240) click.Replay(sampler.Take(), ms * 1000, true, remember);
        }
        click.Replay(sampler.Take(), 700000, true, remember);
        EXPECT(&s, actions == std::vector<PrimaryAction>{PrimaryAction::Back});
    }
    {
        PrimaryButtonSampler sampler;
        PrimaryClick click;
        std::vector<PrimaryAction> actions;
        const auto remember = [&](bool, PrimaryAction action, uint8_t) {
            if (action != PrimaryAction::None) actions.push_back(action);
        };
        // The same batch can include a short main BOOT click and an alias
        // click. Preserve their sources so they never form a double click.
        for (int ms = 0; ms <= 200; ms += 2) {
            const bool main = ms >= 20 && ms < 50;
            const bool alias = ms >= 100 && ms < 130;
            sampler.Sample(main || alias, ms * 1000, main ? 1 : alias ? 2 : 0);
        }
        const auto input = sampler.Take();
        EXPECT(&s, input.count == 4 && input.edges[0].source == 1 &&
                   input.edges[1].source == 1 && input.edges[2].source == 2);
        click.Replay(input, 200000, true, remember);
        click.Replay(sampler.Take(), 500000, true, remember);
        EXPECT(&s, actions == std::vector<PrimaryAction>{PrimaryAction::Execute});
    }
    {
        PrimaryButtonSampler sampler;
        PrimaryClick click;
        std::vector<PrimaryAction> actions;
        auto remember = [&](bool, PrimaryAction action, uint8_t) {
            if (action != PrimaryAction::None) actions.push_back(action);
        };
        for (int ms = 0; ms <= 520; ms += 2)
            sampler.Sample((ms >= 20 && ms < 60) || (ms >= 460 && ms < 500), ms * 1000);
        click.Replay(sampler.Take(), 520000, true, remember);
        click.Replay(sampler.Take(), 900000, true, remember);
        EXPECT(&s, actions.size() == 2 && actions[0] == PrimaryAction::Execute &&
                   actions[1] == PrimaryAction::Execute);
        actions.clear();
        for (int ms = 920; ms <= 1280; ms += 2)
            sampler.Sample((ms / 20) % 2, ms * 1000);
        const auto overflow = sampler.Take();
        EXPECT(&s, overflow.overflow);
        click.Replay(overflow, 1280000, true, remember);
        click.Replay(sampler.Take(), 1700000, true, remember);
        EXPECT(&s, actions.empty());
    }
    // 电阻梯阈值必须互斥，GPIO0 不能被当成低电平退出键。
    for (int mv : {-100, -1, 1900, 3300, 4095}) EXPECT(&s, PassportAdcKeys(mv) == 0);
    for (int mv : {0, 1, 149}) EXPECT(&s, PassportAdcKeys(mv) == 1);
    for (int mv : {150, 300, 446}) EXPECT(&s, PassportAdcKeys(mv) == 2);
    for (int mv : {447, 595, 1899}) EXPECT(&s, PassportAdcKeys(mv) == 4);
    ThreeKeyNavigation ladder;
    ladder.Update(4, 1000); ladder.Update(4, 31000);
    EXPECT(&s, !ladder.Pressed(BoardButton::Ok));
    ladder.Update(0, 100000); ladder.Update(0, 130000);
    EXPECT(&s, ladder.Pressed(BoardButton::Ok));
    EXPECT(&s, !ladder.Pressed(BoardButton::Ok));
    ladder.Update(4, 200000); ladder.Update(4, 230000);
    ladder.Update(4, 930000);
    EXPECT(&s, ladder.Read(BoardButton::Back));
    EXPECT(&s, !ladder.LongPress(BoardButton::Back, 3000));
    ladder.Update(4, 3230000);
    EXPECT(&s, ladder.LongPress(BoardButton::Back, 3000));
    ladder.Update(0, 3240000); ladder.Update(0, 3270000);
    EXPECT(&s, !ladder.Read(BoardButton::Back));
    EXPECT(&s, !ladder.Pressed(BoardButton::Ok));
    // 即使在长按期间没有轮询，松开也不能穿透成短按确认。
    ladder.Update(4, 3300000); ladder.Update(4, 3330000);
    ladder.Update(0, 5000000); ladder.Update(0, 5030000);
    EXPECT(&s, !ladder.Pressed(BoardButton::Ok));
    ladder.Update(4, 5100000); ladder.Update(4, 5130000);
    ladder.Update(1, 5200000); ladder.Update(1, 5230000);
    EXPECT(&s, !ladder.Pressed(BoardButton::Ok));
    EXPECT(&s, ladder.Pressed(BoardButton::Up));
    ladder.Update(1, 5630000);
    EXPECT(&s, ladder.Pressed(BoardButton::Up));
    ladder.Reset(); // 采样失败取消按住/确认/重复，不能模拟一次释放。
    EXPECT(&s, !ladder.Read(BoardButton::Back));
    EXPECT(&s, !ladder.Pressed(BoardButton::Ok));
    EXPECT(&s, !ladder.Pressed(BoardButton::Up));
    ladder.Update(4, 6000000); ladder.Update(4, 6030000); ladder.Reset();
    ladder.Update(0, 6100000); ladder.Update(0, 6130000);
    EXPECT(&s, !ladder.Pressed(BoardButton::Ok));
    DebouncedNavigation external;
    external.Update(1, 1000); external.Update(0, 11000); external.Update(1, 21000);
    external.Update(1, 50000);
    EXPECT(&s, !external.Pressed(BoardButton::Up));
    external.Update(1, 51000);
    EXPECT(&s, external.Pressed(BoardButton::Up));
    EXPECT(&s, !external.Pressed(BoardButton::Up));
    external.Update(3, 61000); // 第二键变化不影响已稳定的第一键。
    EXPECT(&s, external.Read(BoardButton::Up));
    external.Update(3, 91000);
    EXPECT(&s, external.Pressed(BoardButton::Down));
    external.Update(3, 500000);
    EXPECT(&s, external.Pressed(BoardButton::Up));
    external.Reset(); // I2C 失败不能留下边沿、重复或长按状态。
    EXPECT(&s, !external.Read(BoardButton::Up));
    EXPECT(&s, !external.Pressed(BoardButton::Down));
    external.Update(8, 600000); external.Update(8, 630000);
    EXPECT(&s, !external.LongPress(BoardButton::Back, 3000, 3629999));
    EXPECT(&s, external.LongPress(BoardButton::Back, 3000, 3630000));
    reset(); NavigationInput direct(0, -1, -1, false, -1, true); direct.Initialize();
    key(direct, 0, true); key(direct, 0, false);
    EXPECT(&s, direct.Pressed(BoardButton::Ok));
    now += 400000;
    EXPECT(&s, !direct.Pressed(BoardButton::Down));
    key(direct, 0, true); now += 3000000;
    EXPECT(&s, direct.LongPress(BoardButton::Back, 3000));
    key(direct, 0, false);
    EXPECT(&s, !direct.Pressed(BoardButton::Ok));

    uint8_t axs[8] = {0, 1, 0x82, 0x7f, 0, 0xab, 0, 0};
    uint16_t ax = 0, ay = 0;
    EXPECT(&s, axs15231b_first_contact(axs, sizeof(axs), 639, 171, &ax, &ay) == 1);
    EXPECT(&s, ax == 639 && ay == 171);
    axs[3] = 0x80; // raw x=640，必须在变换之前拒绝，不能裁剪成按钮。
    EXPECT(&s, axs15231b_first_contact(axs, sizeof(axs), 639, 171, &ax, &ay) == -1);
    axs[3] = 0x7f; axs[5] = 172;
    EXPECT(&s, axs15231b_first_contact(axs, sizeof(axs), 639, 171, &ax, &ay) == -1);
    axs[5] = 171; axs[2] = 0x42;
    EXPECT(&s, axs15231b_first_contact(axs, sizeof(axs), 639, 171, &ax, &ay) == 0);
    axs[2] = 0xc2;
    EXPECT(&s, axs15231b_first_contact(axs, sizeof(axs), 639, 171, &ax, &ay) == -1);
    axs[1] = 0;
    EXPECT(&s, axs15231b_first_contact(axs, sizeof(axs), 639, 171, &ax, &ay) == 0);
    axs[1] = 2;
    EXPECT(&s, axs15231b_first_contact(axs, sizeof(axs), 639, 171, &ax, &ay) == -1);
    EXPECT(&s, axs15231b_first_contact(axs, 7, 639, 171, &ax, &ay) == -1);
    EXPECT(&s, axs15231b_first_contact(nullptr, 8, 639, 171, &ax, &ay) == -1);
    EXPECT(&s, axs15231b_first_contact(axs, 8, 639, 171, nullptr, &ay) == -1);
    reset(); NavigationInput one(0); one.Initialize();
    key(one, 0, true); key(one, 0, false);
    EXPECT(&s, !one.Read(BoardButton::Back));
    EXPECT(&s, !one.Pressed(BoardButton::Down));
    now += 360000;
    EXPECT(&s, one.Pressed(BoardButton::Down));
    EXPECT(&s, !one.Pressed(BoardButton::Down));
    EXPECT(&s, !one.Pressed(BoardButton::Ok));
    key(one, 0, true); key(one, 0, false); now += 50000;
    key(one, 0, true); key(one, 0, false);
    EXPECT(&s, one.Pressed(BoardButton::Ok));
    EXPECT(&s, !one.Pressed(BoardButton::Ok));
    now += 400000; EXPECT(&s, !one.Pressed(BoardButton::Down));
    key(one, 0, true); now += 710000;
    EXPECT(&s, one.Read(BoardButton::Back));
    EXPECT(&s, !one.LongPress(BoardButton::Back, 3000));
    now += 2300000; EXPECT(&s, one.LongPress(BoardButton::Back, 3000));
    key(one, 0, false);
    EXPECT(&s, !one.Read(BoardButton::Back));
    EXPECT(&s, !one.Pressed(BoardButton::Ok));
    now += 400000; EXPECT(&s, !one.Pressed(BoardButton::Down));
    reset(); NavigationInput held(0, 1, 2, false, 3); held.Initialize();
    for (auto [pin, button] : {std::pair{0, BoardButton::Ok},
                               std::pair{1, BoardButton::Up},
                               std::pair{2, BoardButton::Down},
                               std::pair{3, BoardButton::Back}}) {
        key(held, pin, true);
        EXPECT(&s, held.Read(button));
        // Reading a held direction must not consume its navigation edge.
        if (button == BoardButton::Up || button == BoardButton::Down) {
            EXPECT(&s, held.Pressed(button));
            EXPECT(&s, held.Read(button));
            EXPECT(&s, !held.Pressed(button));
        }
        key(held, pin, false);
        EXPECT(&s, !held.Read(button));
    }
    reset(); NavigationInput three(0, 1, 2); three.Initialize();
    key(three, 1, true); EXPECT(&s, three.Pressed(BoardButton::Up));
    EXPECT(&s, !three.Pressed(BoardButton::Up));
    // Run the GPIO debounce and UI recognizer together. The release gap is
    // shorter than the former BOOT debounce, including every sampling phase.
    for (int64_t gap : {15000, 20000, 25000}) {
        for (int64_t phase : {0, 1000, 2000, 3000, 4000}) {
            reset();
            NavigationInput fast(0, 1, 2);
            base_ui::PrimaryClick click;
            std::vector<base_ui::PrimaryAction> actions;
            for (int64_t t = phase; t <= 500000; t += 5000) {
                now = t + 1000;
                const bool first = t >= 12000 && t < 42000;
                const bool second = t >= 42000 + gap && t < 72000 + gap;
                levels[0] = !(first || second);
                const auto action = click.UpdateLevel(fast.Read(BoardButton::Ok), now);
                if (action != base_ui::PrimaryAction::None) actions.push_back(action);
            }
            EXPECT(&s, actions == std::vector{base_ui::PrimaryAction::Back});
        }
    }
    reset();
    NavigationInput bounce(0, 1, 2);
    base_ui::PrimaryClick single;
    std::vector<base_ui::PrimaryAction> actions;
    for (int64_t t = 0; t <= 500000; t += 5000) {
        now = t + 1000;
        levels[0] = !((t >= 10000 && t < 15000) || (t >= 20000 && t < 65000) ||
                     (t >= 70000 && t < 75000));
        const auto action = single.UpdateLevel(bounce.Read(BoardButton::Ok), now);
        if (action != base_ui::PrimaryAction::None) actions.push_back(action);
    }
    EXPECT(&s, actions == std::vector{base_ui::PrimaryAction::Execute});
    reset(); NavigationInput two(9, -1, 18); two.Initialize();
    key(two, 18, true); EXPECT(&s, two.Pressed(BoardButton::Down));
    now += 419000; EXPECT(&s, !two.Pressed(BoardButton::Down));
    now += 1000; EXPECT(&s, two.Pressed(BoardButton::Down));
    now += 110000; EXPECT(&s, two.Pressed(BoardButton::Down));
    // 释放开始就停止重复，不必再等去抖窗，避免越过想选的选项。
    levels[18] = 1; now += 110000;
    EXPECT(&s, !two.Pressed(BoardButton::Down));
    now += 31000; EXPECT(&s, !two.Pressed(BoardButton::Down));
    key(two, 9, true); key(two, 9, false);
    EXPECT(&s, two.Pressed(BoardButton::Ok));
    EXPECT(&s, !two.Pressed(BoardButton::Ok));
    EXPECT(&s, !two.Read(BoardButton::Back));
    key(three, 2, true); EXPECT(&s, three.Pressed(BoardButton::Down));
    key(three, 0, true); key(three, 0, false);
    EXPECT(&s, three.Pressed(BoardButton::Ok));
    EXPECT(&s, !three.Read(BoardButton::Back));
    // 不足 30ms 的反弹不产生导航事件。
    key(three, 1, false); levels[1] = 0; three.Read(BoardButton::Back);
    now += 10000; levels[1] = 1; three.Read(BoardButton::Back); now += 40000;
    EXPECT(&s, !three.Pressed(BoardButton::Up));
    reset(); levels[0] = 0; NavigationInput high(0, -1, -1, true); high.Initialize();
    levels[0] = 1; high.Read(BoardButton::Back); now += 31000; high.Read(BoardButton::Back);
    now += 710000; EXPECT(&s, high.Read(BoardButton::Back));
    reset(); NavigationInput four(0, 1, 2, false, 3); four.Initialize();
    key(four, 3, true); EXPECT(&s, four.Read(BoardButton::Back));
    EXPECT(&s, four.Pressed(BoardButton::Back));
    now += 3100000; EXPECT(&s, four.LongPress(BoardButton::Back, 3000));
    key(four, 3, false); EXPECT(&s, !four.Read(BoardButton::Back));
    key(four, 3, true); key(four, 3, false);
    EXPECT(&s, !four.Pressed(BoardButton::Back));
    KeyboardNavigation keyboard;
    keyboard.Update(true, false, false, false, 1000);
    EXPECT(&s, keyboard.Pressed(BoardButton::Up));
    EXPECT(&s, !keyboard.Pressed(BoardButton::Up));
    keyboard.Update(true, false, false, false, 410000);
    EXPECT(&s, keyboard.Pressed(BoardButton::Up));
    keyboard.Update(false, true, true, false, 420000);
    EXPECT(&s, keyboard.Pressed(BoardButton::Down));
    EXPECT(&s, keyboard.Pressed(BoardButton::Ok));
    keyboard.Update(false, false, false, true, 430000);
    EXPECT(&s, keyboard.Read(BoardButton::Back));
    EXPECT(&s, !keyboard.LongPress(BoardButton::Back, 3000, 500000));
    EXPECT(&s, keyboard.LongPress(BoardButton::Back, 3000, 3500000));
    keyboard.Update(false, false, false, false, 3510000);
    EXPECT(&s, !keyboard.Pressed(BoardButton::Back));
    EXPECT(&s, !keyboard.Read(BoardButton::Back));
    BoxLiteAdcKeys adc;
    EXPECT(&s, adc.Update(2410, 0) == BoxLiteAdcKeys::Key::None);
    EXPECT(&s, adc.Update(2410, 31000) == BoxLiteAdcKeys::Key::Previous);
    EXPECT(&s, adc.Update(1980, 40000) == BoxLiteAdcKeys::Key::Previous);
    EXPECT(&s, adc.Update(1980, 71000) == BoxLiteAdcKeys::Key::Confirm);
    EXPECT(&s, adc.Update(820, 80000) == BoxLiteAdcKeys::Key::Confirm);
    EXPECT(&s, adc.Update(820, 111000) == BoxLiteAdcKeys::Key::Next);
    EXPECT(&s, adc.Update(-1, 120000) == BoxLiteAdcKeys::Key::Next);
    EXPECT(&s, adc.Update(-1, 151000) == BoxLiteAdcKeys::Key::None);
    EXPECT(&s, adc.Update(900, 160000) == BoxLiteAdcKeys::Key::None);
    EXPECT(&s, adc.Update(1100, 170000) == BoxLiteAdcKeys::Key::None);
    EXPECT(&s, adc.Update(1100, 210000) == BoxLiteAdcKeys::Key::None);
    // 中文名称按像素而不是字节裁剪；短 UTF-8、代理区和超范围编码不能越界读取。
    EXPECT(&s, text_metrics::width("小智 AI") == 42);
    EXPECT(&s, text_metrics::wide("小智"));
    EXPECT(&s, !text_metrics::wide("XIAOKE"));
    const char *mixed = "应用 日本語 A\xf0\x90\x80\x80";
    for (size_t capacity = 1; capacity <= strlen(mixed) + 1; ++capacity) {
        std::vector<char> formatted(capacity);
        snprintf(formatted.data(), capacity, "%s", mixed);
        text_metrics::trim_invalid_tail(formatted.data());
        EXPECT(&s, strlen(formatted.data()) < capacity);
        EXPECT(&s, !strncmp(mixed, formatted.data(), strlen(formatted.data())));
        const char *cursor = formatted.data();
        while (*cursor) EXPECT(&s, text_metrics::next(cursor) != 0xfffd);
    }
    char replacement[] = "A\xef\xbf\xbd";
    text_metrics::trim_invalid_tail(replacement);
    EXPECT(&s, !strcmp(replacement, "A\xef\xbf\xbd"));
    char clipped[32];
    text_metrics::clip(clipped, sizeof(clipped), "小智应用合集", 42);
    EXPECT(&s, !strcmp(clipped, "小智..."));
    text_metrics::clip(clipped, sizeof(clipped), "小智", 24);
    EXPECT(&s, !strcmp(clipped, "小智"));
    text_metrics::clip(clipped, sizeof(clipped), "小智", 12);
    EXPECT(&s, !strcmp(clipped, "小"));
    text_metrics::clip(clipped, sizeof(clipped), "A\nB", 24);
    EXPECT(&s, !strcmp(clipped, "A B"));
    // 完整重建多页密码、URL 和混合中英文；页宽不得越界或拆开 UTF-8。
    for (const char *value : {"AB12CD34EF56", "192.168.4.1", "xiaoke.click/console/", "小智应用 AI"}) {
        std::string rebuilt;
        for (uint64_t phase = 0; rebuilt.size() < strlen(value); ++phase) {
            text_metrics::page(clipped, sizeof(clipped), value, 48, phase);
            EXPECT(&s, clipped[0] && text_metrics::width(clipped) <= 48);
            rebuilt += clipped;
        }
        EXPECT(&s, rebuilt == value);
        text_metrics::page(clipped, sizeof(clipped), value, 48, 0);
        const std::string first_page = clipped;
        const size_t pages = (text_metrics::width(value) + 47) / 48;
        text_metrics::page(clipped, sizeof(clipped), value, 48, pages);
        EXPECT(&s, first_page == clipped);
    }
    for (const char *malformed : {"\xe4", "\xe4\xb8", "\x80", "\xf4\x90\x80\x80", "\xed\xa0\x80", "\xe0\x80\x80"}) {
        const char *cursor = malformed;
        EXPECT(&s, text_metrics::next(cursor) == 0xfffd);
        EXPECT(&s, cursor == malformed + 1);
    }

    using namespace base_ui;
    // 外设上报的 key 数可达 15，不能据此越界计算 32 字节触控帧校验和。
    uint8_t frame[32] = {0x55, 0, 0xff, 1};
    EXPECT(&s, cst3530_frame_valid(frame, sizeof(frame)));
    frame[3] = 0xf5;
    EXPECT(&s, !cst3530_frame_valid(frame, sizeof(frame)));
    frame[3] = 0x15;
    EXPECT(&s, !cst3530_frame_valid(frame, sizeof(frame)));
    frame[3] = 5;
    EXPECT(&s, cst3530_frame_valid(frame, sizeof(frame)));
    frame[4] = 1;
    EXPECT(&s, !cst3530_frame_valid(frame, sizeof(frame)));
    EXPECT(&s, !cst3530_frame_valid(frame, 3));
    EXPECT(&s, !cst3530_frame_valid(nullptr, 32));
    // 2.16 英寸圆角方屏：内容与点击区域必须共同避开物理裁切区。
    const auto safe = layout(480, 480, false, true, 48);
    EXPECT(&s, safe.x == 48 && safe.y == 48 && safe.width == 384 && safe.height == 384);
    const auto first_card = safe.item_box(0, 10, false, true);
    EXPECT(&s, first_card.x >= safe.x && first_card.y >= safe.y);
    EXPECT(&s, safe.row_at(first_card.x - 1, first_card.y, 0, 10, false, true) == -1);
    EXPECT(&s, safe.row_at(first_card.x, first_card.y, 0, 10, false, true) == 0);
    const auto circle = layout(466, 466, true, true);
    EXPECT(&s, circle.round() && circle.x > 0 && circle.y > 0);
    const auto circle_card = circle.item_box(0, 10, false, true);
    EXPECT(&s, circle.row_at(circle_card.x - 1, circle_card.y, 0, 10, false, true) == -1);
    EXPECT(&s, circle.row_at(circle_card.x, circle_card.y, 0, 10, false, true) == 0);
    EXPECT(&s, circle.items.header + circle.items.count * circle.items.row + circle.items.footer <= circle.height);
    PointerGestures touch;
    EXPECT(&s, touch.Update({50, 70, true}, 0).action == PointerAction::None);
    auto e = touch.Update({0, 0, false}, 50000);
    EXPECT(&s, e.action == PointerAction::Tap && e.x == 50 && e.y == 70);
    touch.Update({50, 120, true}, 100000); touch.Update({50, 60, true}, 150000);
    EXPECT(&s, touch.Update({}, 200000).action == PointerAction::Next);
    EXPECT(&s, touch.Update({}, 250000).action == PointerAction::None);
    touch.Update({50, 60, true}, 300000); touch.Update({50, 120, true}, 350000);
    EXPECT(&s, touch.Update({}, 400000).action == PointerAction::Previous);
    touch.Update({10, 80, true}, 500000); touch.Update({70, 80, true}, 550000);
    EXPECT(&s, touch.Update({}, 600000).action == PointerAction::Back);
    touch.Update({50, 70, true}, 700000); touch.Cancel();
    EXPECT(&s, touch.Update({}, 800000).action == PointerAction::None);
    touch.Update({50, 70, true}, 900000);
    EXPECT(&s, touch.Update({50, 70, true}, 3900000).action == PointerAction::Settings);
    EXPECT(&s, touch.Update({}, 4000000).action == PointerAction::None);
    touch.Update({50, 70, true}, 4100000); touch.Update({65, 70, true}, 4150000);
    EXPECT(&s, touch.Update({}, 4200000).action == PointerAction::None);
    touch.Update({50, 70, true}, 4300000);
    EXPECT(&s, touch.Update({}, 4310000).action == PointerAction::None);
    const auto swipe = [](int dx, int dy, bool pages, bool setup = false) {
        PointerGestures gesture;
        gesture.Update({80, 80, true}, 0, setup, pages);
        gesture.Update({80 + dx, 80 + dy, true}, 100000, setup, pages);
        return gesture.Update({}, setup ? 3100000 : 200000, setup, pages).action;
    };
    EXPECT(&s, swipe(-36, 0, true) == PointerAction::NextColumn);
    EXPECT(&s, swipe(36, 0, true) == PointerAction::PreviousColumn);
    EXPECT(&s, swipe(-35, 0, true) == PointerAction::None);
    EXPECT(&s, swipe(0, -24, true) == PointerAction::Next);
    EXPECT(&s, swipe(37, 40, true) == PointerAction::Previous);
    EXPECT(&s, swipe(36, 0, false) == PointerAction::Back);
    EXPECT(&s, swipe(-36, 0, false) == PointerAction::None);
    EXPECT(&s, swipe(-36, 0, true, true) == PointerAction::NextColumn);
    EXPECT(&s, swipe(0, 0, true, true) == PointerAction::Settings);
    for (auto dims : {std::pair{128, 32}, {128,64}, {128,128}, {128,160}, {240,135}, {240,240}, {240,284}, {320,240}, {480,320}}) {
        for (bool pointer : {false, true}) {
            if (pointer && dims.second < 100) continue;
            const auto m = metrics(dims.second, pointer);
            EXPECT(&s, m.count >= 1 && m.header + m.count * m.row + m.footer <= dims.second);
            Layout l{0,0,dims.first,dims.second,m,false};
            const auto item = l.item_box(0, 96, false, pointer);
            EXPECT(&s, l.row_at(item.x,item.y,4,100,false,pointer) == 4);
            EXPECT(&s, l.row_at(1,m.header-1,4,100,false,pointer) == -1);
            EXPECT(&s, l.row_at(1,m.header+m.count*m.row,4,100,false,pointer) == -1);
            EXPECT(&s, l.row_at(dims.first,m.header,4,100,false,pointer) == -1);
            EXPECT(&s, l.row_at(1,m.header+m.row,4,5,false,pointer) == -1);
        }
    }
    std::printf("board navigation: %d passed, %d failed\n", s.passed, s.failed);
    return s.failed;
}
