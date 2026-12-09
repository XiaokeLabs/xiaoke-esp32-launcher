#include "dsi_board.hpp"
#include "esp_attr.h"
#include "esp_lcd_panel_ops.h"

void DsiBoard::SetOutput(int pin,bool level){
    if(pin<0)return;
    ESP_ERROR_CHECK(GPIO_IS_VALID_OUTPUT_GPIO(pin) ? ESP_OK : ESP_ERR_INVALID_ARG);
    gpio_config_t output{};output.mode=GPIO_MODE_OUTPUT;output.pin_bit_mask=1ULL<<pin;
    ESP_ERROR_CHECK(gpio_set_level(static_cast<gpio_num_t>(pin),level));
    ESP_ERROR_CHECK(gpio_config(&output));
}

bool IRAM_ATTR DsiBoard::FrameComplete(esp_lcd_panel_handle_t,esp_lcd_dpi_panel_event_data_t *,void *context){
    BaseType_t wake=pdFALSE;
    xSemaphoreGiveFromISR(static_cast<DsiBoard *>(context)->boundary_,&wake);
    return wake==pdTRUE;
}

void DsiBoard::Initialize(){
    InitializePower();
    ConfigureHardware(config_,touch_config_,touch_factory_);
    const auto &timing=config_.dpi.video_timing;
    ESP_ERROR_CHECK(timing.h_size>0 && timing.h_size<=2048 && timing.v_size>0 && timing.v_size<=2048 &&
        config_.dpi.num_fbs==2 && config_.dpi.in_color_format==LCD_COLOR_FMT_RGB565 &&
        config_.lanes>0 && config_.lanes<=2 ? ESP_OK : ESP_ERR_INVALID_ARG);
    SetOutput(config_.backlight,config_.backlight_active_low);input_.Initialize();
    boundary_=xSemaphoreCreateBinaryStatic(&boundary_storage_);
    ESP_ERROR_CHECK(boundary_ ? ESP_OK : ESP_ERR_NO_MEM);
    esp_ldo_channel_config_t power{};power.chan_id=config_.ldo_channel;power.voltage_mv=config_.ldo_mv;
    ESP_ERROR_CHECK(esp_ldo_acquire_channel(&power,&power_));
    esp_lcd_dsi_bus_config_t bus{};bus.bus_id=0;bus.num_data_lanes=config_.lanes;bus.lane_bit_rate_mbps=config_.lane_mbps;
    ESP_ERROR_CHECK(esp_lcd_new_dsi_bus(&bus,&dsi_));
    esp_lcd_dbi_io_config_t dbi{};dbi.virtual_channel=0;dbi.lcd_cmd_bits=8;dbi.lcd_param_bits=8;
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_dbi(dsi_,&dbi,&io_));
    ESP_ERROR_CHECK(CreatePanel(io_,dsi_,config_.dpi,&panel_));
    ESP_ERROR_CHECK(esp_lcd_dpi_panel_get_frame_buffer(panel_,2,&frames_[0],&frames_[1]));
    esp_lcd_dpi_panel_event_callbacks_t callbacks{};callbacks.on_refresh_done=FrameComplete;
    ESP_ERROR_CHECK(esp_lcd_dpi_panel_register_event_callbacks(panel_,&callbacks,this));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel_));ESP_ERROR_CHECK(esp_lcd_panel_init(panel_));
    if(config_.apply_mirror)ESP_ERROR_CHECK(esp_lcd_panel_mirror(panel_,config_.mirror_x,config_.mirror_y));
    ConfigurePanel(panel_);
    if(touch_factory_)touch_.Initialize(I2cBus(),touch_config_,touch_factory_,
        [](void *ctx,esp_lcd_touch_config_t &settings,uint8_t address){
            static_cast<DsiBoard *>(ctx)->ConfigureTouch(settings,address);
        },this);
    ESP_ERROR_CHECK(touch_.Available() || config_.action>=0 ? ESP_OK : ESP_ERR_NOT_FOUND);
    EnableBacklight();
}

void DsiBoard::FlushDisplay(const uint16_t *pixels){
    ESP_ERROR_CHECK(pixels && panel_ && boundary_ ? ESP_OK : ESP_ERR_INVALID_STATE);
    const unsigned next=front_^1;
    const auto &timing=config_.dpi.video_timing;
    transform_.Copy(static_cast<uint16_t *>(frames_[next]),pixels,timing.h_size,timing.v_size);
    // IDF 6 对自己的帧缓冲只做 cache writeback 并切换索引，不启动额外 DMA2D 拷贝。
    ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(panel_,0,0,timing.h_size,timing.v_size,frames_[next]));
    (void)xSemaphoreTake(boundary_,0);
    for(int i=0;i<2;++i)
        ESP_ERROR_CHECK(xSemaphoreTake(boundary_,pdMS_TO_TICKS(1000))==pdTRUE ? ESP_OK : ESP_ERR_TIMEOUT);
    front_=next;
}

DsiBoard::~DsiBoard(){
    // 先停止扫描/ISR，之后释放命令 IO、DSI 与 LDO；帧缓冲归原生驱动释放。
    if(panel_)esp_lcd_panel_del(panel_);
    if(io_)esp_lcd_panel_io_del(io_);
    if(dsi_)esp_lcd_del_dsi_bus(dsi_);
    if(power_)esp_ldo_release_channel(power_);
    if(boundary_)vSemaphoreDelete(boundary_);
}
