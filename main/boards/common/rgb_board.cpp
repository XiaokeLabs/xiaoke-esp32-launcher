#include "rgb_board.hpp"

#include <cstring>
#include "esp_attr.h"
#include "esp_lcd_panel_ops.h"

void RgbBoard::SetOutput(int pin, bool level) {
    if (pin < 0) return;
    ESP_ERROR_CHECK(GPIO_IS_VALID_OUTPUT_GPIO(pin) ? ESP_OK : ESP_ERR_INVALID_ARG);
    gpio_config_t config{};
    config.pin_bit_mask = 1ULL << pin;
    config.mode = GPIO_MODE_OUTPUT;
    ESP_ERROR_CHECK(gpio_set_level(static_cast<gpio_num_t>(pin), level));
    ESP_ERROR_CHECK(gpio_config(&config));
}

bool IRAM_ATTR RgbBoard::FrameComplete(esp_lcd_panel_handle_t, const esp_lcd_rgb_panel_event_data_t *, void *context) {
    auto *board = static_cast<RgbBoard *>(context);
    BaseType_t wake = pdFALSE;
    xSemaphoreGiveFromISR(board->boundary_, &wake);
    return wake == pdTRUE;
}

void RgbBoard::Initialize() {
    const int width = DisplayWidth(), height = DisplayHeight();
    // 当前公共实现只接受双帧缓冲 + bounce，不能静默退化成覆盖扫描中的缓冲。
    ESP_ERROR_CHECK(width > 0 && width <= 2048 && height > 0 && height <= 2048 &&
                    config_.data_width == 16 && config_.num_fbs == 2 &&
                    config_.bounce_buffer_size_px > 0 &&
                    (size_t(width) * height) % config_.bounce_buffer_size_px == 0 ? ESP_OK : ESP_ERR_INVALID_ARG);
    InitializePower();
    input_.Initialize();
    boundary_ = xSemaphoreCreateBinaryStatic(&boundary_storage_);
    ESP_ERROR_CHECK(boundary_ ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(CreatePanel(config_, &panel_));
    ESP_ERROR_CHECK(esp_lcd_rgb_panel_get_frame_buffer(panel_, 2, &frames_[0], &frames_[1]));
    esp_lcd_rgb_panel_event_callbacks_t callbacks{};
    callbacks.on_frame_buf_complete = FrameComplete;
    ESP_ERROR_CHECK(esp_lcd_rgb_panel_register_event_callbacks(panel_, &callbacks, this));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel_));
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel_));
    if (touch_factory_) touch_.Initialize(I2cBus(), touch_config_, touch_factory_,
        [](void *context, esp_lcd_touch_config_t &config, uint8_t address) {
            static_cast<RgbBoard *>(context)->ConfigureTouch(config, address);
        }, this);
    // 无按键 RGB 板必须成功初始化触控，否则不能进入不可操作的商店。
    ESP_ERROR_CHECK(touch_.Available() || has_button_ ? ESP_OK : ESP_ERR_NOT_FOUND);
    EnableBacklight();
}

void RgbBoard::FlushDisplay(const uint16_t *pixels) {
    ESP_ERROR_CHECK(pixels && panel_ && boundary_ ? ESP_OK : ESP_ERR_INVALID_STATE);
    const unsigned next = front_ ^ 1;
    // RGB565 内存顺序与 RGB DMA 一致；不能使用 SPI 的逐像素高低字节交换。
    transform_.Copy(static_cast<uint16_t *>(frames_[next]), pixels, config_.timings.h_res, config_.timings.v_res);
    ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(panel_, 0, 0, config_.timings.h_res, config_.timings.v_res, frames_[next]));
    // draw_bitmap 只更新期望帧索引。排空旧通知后再等两个 bounce 帧完成边界，
    // 确保驱动已切换到新帧，旧帧才允许下一次写入。ISR 只通知，不访问 UI。
    (void)xSemaphoreTake(boundary_, 0);
    for (int i = 0; i < 2; ++i)
        ESP_ERROR_CHECK(xSemaphoreTake(boundary_, pdMS_TO_TICKS(1000)) == pdTRUE ? ESP_OK : ESP_ERR_TIMEOUT);
    front_ = next;
}

RgbBoard::~RgbBoard() {
    // 停止扫描/ISR 后才能销毁通知；两个帧缓冲归 RGB 驱动所有。
    if (panel_) esp_lcd_panel_del(panel_);
    if (boundary_) vSemaphoreDelete(boundary_);
}
