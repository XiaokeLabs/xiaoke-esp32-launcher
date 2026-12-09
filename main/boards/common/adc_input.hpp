#pragma once

#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_err.h"

// Base 内部有界 ADC 原始值采样。只在需要 ADC 的板级构建中链接 esp_adc。
// 本实例独占对应 ADC unit，不能和另一个 unit 所有者同时创建；短期板型检测
// 应使用局部实例，在屏幕/网络初始化前释放。阈值与标定策略属于具体板卡。
class AdcInput {
public:
    explicit AdcInput(int gpio) {
        ESP_ERROR_CHECK(adc_oneshot_io_to_channel(gpio, &unit_id_, &channel_));
        adc_oneshot_unit_init_cfg_t config{};
        config.unit_id = unit_id_;
        ESP_ERROR_CHECK(adc_oneshot_new_unit(&config, &unit_));
        adc_oneshot_chan_cfg_t channel{};
        channel.atten = ADC_ATTEN_DB_12;
        channel.bitwidth = ADC_BITWIDTH_12;
        ESP_ERROR_CHECK(adc_oneshot_config_channel(unit_, channel_, &channel));
    }
    ~AdcInput() {
#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
        if (calibration_) adc_cali_delete_scheme_curve_fitting(calibration_);
#elif ADC_CALI_SCHEME_LINE_FITTING_SUPPORTED
        if (calibration_) adc_cali_delete_scheme_line_fitting(calibration_);
#endif
        if (unit_) adc_oneshot_del_unit(unit_);
    }
    AdcInput(const AdcInput &) = delete;
    AdcInput &operator=(const AdcInput &) = delete;
    // 电阻键盘的阈值来自毫伏，必须使用芯片支持的 eFuse 标定方案。
    // 板型电阻识别可继续只用原始值；没有标定时不伪造线性电压。
    esp_err_t EnableCalibration() {
        if (calibration_) return ESP_OK;
#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
        adc_cali_curve_fitting_config_t config{};
        config.unit_id = unit_id_;
        config.chan = channel_;
        config.atten = ADC_ATTEN_DB_12;
        config.bitwidth = ADC_BITWIDTH_12;
        return adc_cali_create_scheme_curve_fitting(&config, &calibration_);
#elif ADC_CALI_SCHEME_LINE_FITTING_SUPPORTED
        adc_cali_line_fitting_config_t config{};
        config.unit_id = unit_id_;
        config.atten = ADC_ATTEN_DB_12;
        config.bitwidth = ADC_BITWIDTH_12;
        return adc_cali_create_scheme_line_fitting(&config, &calibration_);
#else
        return ESP_ERR_NOT_SUPPORTED;
#endif
    }
    bool ReadMillivolts(int &millivolts, unsigned samples = 4) {
        int raw = 0;
        return calibration_ && ReadAverage(raw, samples) &&
               adc_cali_raw_to_voltage(calibration_, raw, &millivolts) == ESP_OK;
    }
    bool ReadAverage(int &raw, unsigned samples = 1) {
        if (samples < 1 || samples > 64) return false;
        unsigned sum = 0;
        for (unsigned i = 0; i < samples; ++i) {
            int value = 0;
            if (adc_oneshot_read(unit_, channel_, &value) != ESP_OK || value < 0 || value > 4095) return false;
            sum += static_cast<unsigned>(value);
        }
        raw = static_cast<int>(sum / samples);
        return true;
    }
private:
    adc_oneshot_unit_handle_t unit_ = nullptr;
    adc_cali_handle_t calibration_ = nullptr;
    adc_unit_t unit_id_{};
    adc_channel_t channel_{};
};
