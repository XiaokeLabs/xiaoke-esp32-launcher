#pragma once

#include "panel_board.hpp"
#include "driver/spi_master.h"

struct SpiBoardConfig {
    const char *type;
    int width, height;
    int mosi, sclk, cs, dc, reset, backlight;
    int spi_mode, clock_hz, offset_x, offset_y;
    bool mirror_x, mirror_y, swap_xy, invert, bgr, backlight_active_low;
    int action, up, down;
    bool sio_mode = false;
    int back = -1;
    // 某些 GC9A01/GC9107 面板需要厂商初始化命令；空指针表示使用
    // ESP-IDF 驱动的默认序列。指针指向板级静态常量，不涉及运行时分配。
    const void *vendor_config = nullptr;
    // 普通 SPI 与四线 QSPI 共用条带缓冲/刷新/输入，避免每个 AMOLED
    // 端口重复一套传输代码。mosi 是 D0，其余三根线只在 quad_mode 时使用。
    bool quad_mode = false;
    int data1 = -1, data2 = -1, data3 = -1;
    // SH8601 不实现 swap_xy；其 MADCTL 由板级 ConfigurePanel 精确设置。
    // 禁用时不能同时请求公共层旋转，否则属于错误的板级配置。
    bool apply_orientation = true;
    bool direct_confirm = false;
    int primary_alias = -1;
    bool apply_inversion = true;
    spi_host_device_t spi_host = XIAOKE_LCD_SPI_HOST;
    int queue_depth = 1;
};

// SPI/QSPI 只管理总线与探测；屏幕生命周期和刷新由 PanelBoard 共用。
class SpiBoard : public PanelBoard {
public:
    SpiBoard(const SpiBoardConfig &config, PanelFactory factory)
        : PanelBoard({config.type, config.width, config.height, config.reset, config.backlight,
                      config.offset_x, config.offset_y, config.mirror_x, config.mirror_y,
                      config.swap_xy, config.invert, config.bgr, config.backlight_active_low,
                      config.action, config.up, config.down, config.back, config.vendor_config,
                      config.apply_orientation, config.direct_confirm, config.primary_alias, config.apply_inversion},
                     factory), config_(config) {}
    ~SpiBoard() override;
protected:
    spi_host_device_t SpiHost() const { return config_.spi_host; }
    // 临时探测 IO 在返回前释放；禁止同一个 CS 留下两个句柄。
    virtual void ProbePanel(const esp_lcd_panel_io_spi_config_t &) {}
    esp_lcd_panel_io_handle_t InitializeTransport(
        size_t max_transfer_bytes, esp_lcd_panel_io_color_trans_done_cb_t callback, void *context) override;
private:
    SpiBoardConfig config_;
    bool bus_started_ = false;
};
