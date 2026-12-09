#include "panel_board.hpp"

#include <algorithm>
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_ops.h"

namespace { constexpr int kStripeRows = 8; }

void PanelBoard::SetOutput(int pin, bool high) {
    if (pin < 0) return;
    ESP_ERROR_CHECK(GPIO_IS_VALID_OUTPUT_GPIO(pin) ? ESP_OK : ESP_ERR_INVALID_ARG);
    gpio_config_t gpio{};
    gpio.pin_bit_mask = 1ULL << pin;
    gpio.mode = GPIO_MODE_OUTPUT;
    // 先预置输出锁存，再使能输出，避免自保持电源/低有效背光在启动时
    // 因默认电平产生短脉冲。部分板的电源保持脚掉低会立即断电。
    ESP_ERROR_CHECK(gpio_set_level(static_cast<gpio_num_t>(pin), high));
    ESP_ERROR_CHECK(gpio_config(&gpio));
}

void PanelBoard::Initialize() {
    InitializePower();
    SetOutput(config_.backlight, config_.backlight_active_low);
    input_.Initialize();
    ESP_ERROR_CHECK(config_.width > 0 && config_.width <= 2048 && config_.height > 0 &&
                    config_.height <= 2048 ? ESP_OK : ESP_ERR_INVALID_ARG);
    const size_t stripe_bytes = size_t(config_.width) * kStripeRows * sizeof(uint16_t);
    stripe_ = static_cast<uint16_t *>(heap_caps_aligned_alloc(64, (stripe_bytes + 63) & ~size_t(63), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
    ESP_ERROR_CHECK(stripe_ ? ESP_OK : ESP_ERR_NO_MEM);
    done_ = xSemaphoreCreateBinaryStatic(&done_storage_);
    ESP_ERROR_CHECK(done_ ? ESP_OK : ESP_ERR_NO_MEM);

    io_ = InitializeTransport(stripe_bytes,
        [](esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t *, void *context) {
            BaseType_t wake = pdFALSE;
            xSemaphoreGiveFromISR(static_cast<PanelBoard *>(context)->done_, &wake);
            return wake == pdTRUE;
        }, this);
    ESP_ERROR_CHECK(io_ ? ESP_OK : ESP_ERR_INVALID_STATE);
    esp_lcd_panel_dev_config_t panel{};
    panel.reset_gpio_num = static_cast<gpio_num_t>(config_.reset);
    panel.bits_per_pixel = 16;
    panel.rgb_ele_order = config_.bgr ? LCD_RGB_ELEMENT_ORDER_BGR : LCD_RGB_ELEMENT_ORDER_RGB;
    panel.vendor_config = const_cast<void *>(PanelVendorConfig());
    ESP_ERROR_CHECK(factory_(io_, &panel, &panel_));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel_));
    PreparePanelInit();
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel_));
    ConfigurePanel();
    if (config_.apply_inversion) {
        ESP_ERROR_CHECK(esp_lcd_panel_invert_color(panel_, config_.invert));
    }
    if (config_.apply_orientation) {
        ESP_ERROR_CHECK(esp_lcd_panel_swap_xy(panel_, config_.swap_xy));
        ESP_ERROR_CHECK(esp_lcd_panel_mirror(panel_, config_.mirror_x, config_.mirror_y));
    } else {
        ESP_ERROR_CHECK(!config_.swap_xy && !config_.mirror_x && !config_.mirror_y ? ESP_OK : ESP_ERR_INVALID_ARG);
    }
    ESP_ERROR_CHECK(esp_lcd_panel_set_gap(panel_, config_.offset_x, config_.offset_y));
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(panel_, true));
    SetOutput(config_.backlight, !config_.backlight_active_low);
    InitializeInputs();
}

void PanelBoard::FlushDisplay(const uint16_t *pixels) {
    ESP_ERROR_CHECK(pixels && panel_ && stripe_ ? ESP_OK : ESP_ERR_INVALID_STATE);
    for (int y = 0; y < config_.height; y += kStripeRows) {
        // 支持 135/172/284 等不能被 8 整除的高度，最后一条不得越界读 framebuffer。
        const int rows = std::min(kStripeRows, config_.height - y);
        FlushDisplayRows(pixels + size_t(y) * config_.width, y, rows);
    }
}

void PanelBoard::FlushDisplayRows(const uint16_t *pixels, int y, int rows) {
    ESP_ERROR_CHECK(pixels && panel_ && stripe_ && y >= 0 && rows > 0 &&
                    y < config_.height && rows <= config_.height - y ? ESP_OK : ESP_ERR_INVALID_ARG);
    for (int first = 0; first < rows; first += kStripeRows) {
        const int count_rows = std::min(kStripeRows, rows - first);
        const size_t count = size_t(config_.width) * count_rows;
        for (size_t i = 0; i < count; ++i) {
            const uint16_t pixel = pixels[size_t(first) * config_.width + i];
            stripe_[i] = (pixel << 8) | (pixel >> 8);
        }
        ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(panel_, 0, y + first, config_.width, y + first + count_rows, stripe_));
        ESP_ERROR_CHECK(xSemaphoreTake(done_, pdMS_TO_TICKS(5000)) == pdTRUE ? ESP_OK : ESP_ERR_TIMEOUT);
    }
}

void PanelBoard::ReleasePanel() {
    if (panel_) { esp_lcd_panel_del(panel_); panel_ = nullptr; }
    if (io_) { esp_lcd_panel_io_del(io_); io_ = nullptr; }
}

PanelBoard::~PanelBoard() {
    ReleasePanel();
    if (stripe_) heap_caps_free(stripe_);
    if (done_) vSemaphoreDelete(done_);
}
