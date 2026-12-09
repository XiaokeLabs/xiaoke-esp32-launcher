#include "touch_spi_board.hpp"

i2c_master_bus_handle_t TouchSpiBoard::I2cBus() { return bus_.Get(); }

void TouchSpiBoard::InitializeInputs() {
    InitializeTouch(touch_config_, touch_factory_);
}

void TouchSpiBoard::InitializeTouch(const TouchConfig &settings, TouchFactory factory) {
    touch_.Initialize(I2cBus(), settings, factory,
        [](void *context, esp_lcd_touch_config_t &config, uint8_t address) {
            static_cast<TouchSpiBoard *>(context)->ConfigureTouch(config, address);
        }, this);
}

bool TouchSpiBoard::ReadPointer(BoardPointer &point) {
    return touch_.Read(point, DisplayWidth(), DisplayHeight());
}
