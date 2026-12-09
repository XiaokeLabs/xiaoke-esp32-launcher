#pragma once
#include "board.h"
#include "navigation_input.hpp"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <cstring>

struct PackedSpiConfig {
    const char *type;
    int width,height,mosi,clock,cs,dc,reset,frequency,action;
    // 仅需要读取面板温度的三线 SPI 电子纸启用。发送/接收共用 MOSI，
    // 使用 IDF 半双工方向切换，不拆建总线或切换 GPIO matrix。
    bool bidirectional=false;
    spi_host_device_t host=XIAOKE_LCD_SPI_HOST;
};

// 反射屏/电子纸的原生 SPI 字节传输。位布局、波形、忙等待属于屏幕驱动，
// 不套用 RGB565 LCD 的 DMA 完成回调或额外创建显示任务。
class PackedSpiBoard : public Board {
public:
    explicit PackedSpiBoard(const PackedSpiConfig &config):config_(config),input_(config.action){}
    PackedSpiBoard(const PackedSpiBoard &)=delete;
    PackedSpiBoard &operator=(const PackedSpiBoard &)=delete;
    ~PackedSpiBoard() override {
        if(device_)spi_bus_remove_device(device_);
        if(bus_)spi_bus_free(config_.host);
        heap_caps_free(packed_);
    }
    void Initialize() override {
        InitializePower();
        input_.Initialize();
        ESP_ERROR_CHECK(config_.width>0 && config_.width<=2048 && config_.height>0 && config_.height<=2048 &&
            size_t(config_.width)*config_.height%8==0 && config_.frequency>0 &&
            GPIO_IS_VALID_OUTPUT_GPIO(config_.dc) && GPIO_IS_VALID_OUTPUT_GPIO(config_.reset) &&
            GPIO_IS_VALID_OUTPUT_GPIO(config_.mosi) && GPIO_IS_VALID_OUTPUT_GPIO(config_.clock) &&
            GPIO_IS_VALID_OUTPUT_GPIO(config_.cs) ? ESP_OK : ESP_ERR_INVALID_ARG);
        bytes_=size_t(config_.width)*config_.height/8;
        packed_=static_cast<uint8_t *>(heap_caps_malloc(bytes_,MALLOC_CAP_DMA|MALLOC_CAP_INTERNAL));
        ESP_ERROR_CHECK(packed_ ? ESP_OK : ESP_ERR_NO_MEM);
        std::memset(packed_,0xff,bytes_);
        gpio_config_t outputs{};
        outputs.pin_bit_mask=(1ULL<<config_.dc)|(1ULL<<config_.reset);
        outputs.mode=GPIO_MODE_OUTPUT;
        ESP_ERROR_CHECK(gpio_set_level(static_cast<gpio_num_t>(config_.reset),1));
        ESP_ERROR_CHECK(gpio_config(&outputs));
        spi_bus_config_t bus{};
        bus.mosi_io_num=config_.mosi;bus.miso_io_num=-1;bus.sclk_io_num=config_.clock;
        bus.quadwp_io_num=-1;bus.quadhd_io_num=-1;
        bus.max_transfer_sz=bytes_;
        ESP_ERROR_CHECK(spi_bus_initialize(config_.host,&bus,SPI_DMA_CH_AUTO));bus_=true;
        spi_device_interface_config_t device{};
        device.spics_io_num=config_.cs;device.clock_speed_hz=config_.frequency;
        device.queue_size=1;
        if(config_.bidirectional)device.flags=SPI_DEVICE_3WIRE|SPI_DEVICE_HALFDUPLEX;
        ESP_ERROR_CHECK(spi_bus_add_device(config_.host,&device,&device_));
        InitializePanel();
    }
    const char *name() const override{return XIAOKE_BOARD_NAME;}
    const char *type() const override{return config_.type;}
    int DisplayWidth() const override{return config_.width;}
    int DisplayHeight() const override{return config_.height;}
    bool MonochromeDisplay() const override{return true;}
    const char *NavigationHint() const override{return input_.Hint();}
    bool ButtonRead(BoardButton b) override{return input_.Read(b);}
    bool ButtonPressed(BoardButton b) override{return input_.Pressed(b);}
    bool ButtonLongPress(BoardButton b,uint32_t ms) override{return input_.LongPress(b,ms);}
    void FlushDisplay(const uint16_t *pixels) override {
        ESP_ERROR_CHECK(pixels && packed_ ? ESP_OK : ESP_ERR_INVALID_STATE);
        PackFrame(packed_,pixels);
        WriteFrame(packed_,bytes_); // 同步 SPI 完成才返回，缓存不会被提前复用。
    }
protected:
    virtual void InitializePower(){}
    virtual void InitializePanel()=0;
    virtual void PackFrame(uint8_t *,const uint16_t *)=0;
    virtual void WriteFrame(const uint8_t *,size_t)=0;
    void Reset(bool high){ESP_ERROR_CHECK(gpio_set_level(static_cast<gpio_num_t>(config_.reset),high));}
    void Command(uint8_t command,const void *parameters=nullptr,size_t size=0){
        ESP_ERROR_CHECK(!size || (parameters && size<=bytes_) ? ESP_OK : ESP_ERR_INVALID_ARG);
        Transfer(false,&command,1);
        if(size)Transfer(true,parameters,size);
    }
    void Data(const void *data,size_t size){Transfer(true,data,size);}
    uint8_t ReadDataByte(){
        ESP_ERROR_CHECK(config_.bidirectional && device_ ? ESP_OK : ESP_ERR_INVALID_STATE);
        ESP_ERROR_CHECK(gpio_set_level(static_cast<gpio_num_t>(config_.dc),1));
        spi_transaction_t transaction{};
        transaction.flags=SPI_TRANS_USE_RXDATA;
        transaction.rxlength=8;
        transaction.override_freq_hz=8000000;
        ESP_ERROR_CHECK(spi_device_polling_transmit(device_,&transaction));
        return transaction.rx_data[0];
    }
private:
    void Transfer(bool data,const void *buffer,size_t size){
        ESP_ERROR_CHECK(buffer && size && size<=bytes_ ? ESP_OK : ESP_ERR_INVALID_ARG);
        ESP_ERROR_CHECK(gpio_set_level(static_cast<gpio_num_t>(config_.dc),data));
        spi_transaction_t transaction{};
        transaction.length=size*8;transaction.tx_buffer=buffer;
        // 读取可能临时使用较慢时钟；后续写入恢复本板指定速度。
        if(config_.bidirectional)transaction.override_freq_hz=config_.frequency;
        ESP_ERROR_CHECK(spi_device_polling_transmit(device_,&transaction));
    }
    PackedSpiConfig config_;
    NavigationInput input_;
    spi_device_handle_t device_=nullptr;
    bool bus_=false;
    uint8_t *packed_=nullptr;
    size_t bytes_=0;
};
