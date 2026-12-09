#pragma once
#include "board.h"
#include "navigation_input.hpp"
#include "i2c_bus.hpp"
#include "touch_input.hpp"
#include "framebuffer_transform.hpp"
#include "esp_lcd_mipi_dsi.h"
#include "esp_ldo_regulator.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

struct DsiBoardConfig {
    const char *type;
    esp_lcd_dpi_panel_config_t dpi;
    uint8_t lanes;
    float lane_mbps;
    int ldo_channel,ldo_mv,reset,backlight,action;
    bool mirror_x=false,mirror_y=false;
    bool apply_mirror=false,backlight_active_low=false;
};

// 原生 MIPI DSI 传输：拥有 LDO/DSI/DBI/面板及两个驱动帧缓冲。
// 像素保持 RGB565 原生顺序；切帧后等扫描边界，不把提交完成误作屏幕扫描完成。
class DsiBoard:public Board {
public:
    DsiBoard(const DsiBoardConfig &screen,const TouchConfig &touch,TouchInput::Factory factory,
             i2c_port_num_t i2c_port=I2C_NUM_0,FramebufferTransform transform={})
        :config_(screen),touch_config_(touch),touch_factory_(factory),input_(screen.action),
         transform_(transform),bus_(touch.sda,touch.scl,i2c_port){}
    DsiBoard(const DsiBoard &)=delete;
    DsiBoard &operator=(const DsiBoard &)=delete;
    ~DsiBoard() override;
    void Initialize() override;
    const char *name() const override{return XIAOKE_BOARD_NAME;}
    const char *type() const override{return config_.type;}
    int DisplayWidth() const override{return transform_.Width(config_.dpi.video_timing.h_size,config_.dpi.video_timing.v_size);}
    int DisplayHeight() const override{return transform_.Height(config_.dpi.video_timing.h_size,config_.dpi.video_timing.v_size);}
    bool HasPointer() const override{return touch_.Available();}
    bool ReadPointer(BoardPointer &p) override{return touch_.Read(p,DisplayWidth(),DisplayHeight());}
    const char *PhysicalNavigationHint() const override { return input_.Hint(); }
    const char *NavigationHint() const override{return HasPointer() ? "Tap: open; swipe: choose; swipe right: return" : input_.Hint();}
    bool ButtonRead(BoardButton b) override{return input_.Read(b);}
    bool ButtonPressed(BoardButton b) override{return input_.Pressed(b);}
    bool ButtonLongPress(BoardButton b,uint32_t ms) override{return input_.LongPress(b,ms);}
    void FlushDisplay(const uint16_t *pixels) override;
protected:
    virtual void InitializePower(){}
    // 同一产品存在多款原厂玻璃时，板目录在上电识别后选择精确时序和触控。
    virtual void ConfigureHardware(DsiBoardConfig &,TouchConfig &,TouchInput::Factory &){}
    virtual void ConfigurePanel(esp_lcd_panel_handle_t){}
    virtual void EnableBacklight(){SetOutput(config_.backlight,!config_.backlight_active_low);}
    virtual void ConfigureTouch(esp_lcd_touch_config_t &,uint8_t){}
    virtual esp_err_t CreatePanel(esp_lcd_panel_io_handle_t,esp_lcd_dsi_bus_handle_t,
                                 const esp_lcd_dpi_panel_config_t &,esp_lcd_panel_handle_t *)=0;
    i2c_master_bus_handle_t I2cBus(){return bus_.Get();}
    static void SetOutput(int pin,bool level);
private:
    static bool FrameComplete(esp_lcd_panel_handle_t,esp_lcd_dpi_panel_event_data_t *,void *);
    DsiBoardConfig config_;
    TouchConfig touch_config_;
    TouchInput::Factory touch_factory_;
    NavigationInput input_;
    FramebufferTransform transform_;
    BoardI2cBus bus_;
    TouchInput touch_;
    esp_ldo_channel_handle_t power_=nullptr;
    esp_lcd_dsi_bus_handle_t dsi_=nullptr;
    esp_lcd_panel_io_handle_t io_=nullptr;
    esp_lcd_panel_handle_t panel_=nullptr;
    void *frames_[2]{};
    unsigned front_=0;
    StaticSemaphore_t boundary_storage_{};
    SemaphoreHandle_t boundary_=nullptr;
};
