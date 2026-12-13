#include "audio.hpp"
#include "i2c_registry.hpp"
#include "driver/i2s_tdm.h"
#include "driver/i2s_pdm.h"
#include "esp_rom_gpio.h"
#include "soc/gpio_sig_map.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include <algorithm>
#include "soc/soc_caps.h"

VoiceAudio::~VoiceAudio() {
  if (device_) {
    esp_codec_dev_close(device_);
    esp_codec_dev_delete(device_);
  }
  if (input_) {
    esp_codec_dev_close(input_);
    esp_codec_dev_delete(input_);
  }
  if (input_codec_) audio_codec_delete_codec_if(input_codec_);
  if (input_control_) audio_codec_delete_ctrl_if(input_control_);
  if (codec_)
    audio_codec_delete_codec_if(codec_);
  if (control_)
    audio_codec_delete_ctrl_if(control_);
  if (gpio_)
    audio_codec_delete_gpio_if(gpio_);
  if (adc_data_) audio_codec_delete_data_if(adc_data_);
  if (data_)
    audio_codec_delete_data_if(data_);
  if (tx_) {
    i2s_channel_disable(tx_);
    i2s_del_channel(tx_);
  }
  if (rx_) {
    i2s_channel_disable(rx_);
    i2s_del_channel(rx_);
  }
  if (own_bus_ && bus_)
    base_i2c::Delete(bus_);
  SwitchPower(true,false);
  SwitchPower(false,false);
  if (config_.speaker) config_.speaker(config_.context, false);
  if (config_.pa >= 0 && !config_.keep_pa) gpio_set_level(static_cast<gpio_num_t>(config_.pa),config_.pa_inverted);
  if (powered_ && config_.rail_pin >= 0) gpio_set_level(static_cast<gpio_num_t>(config_.rail_pin),!config_.rail_active_high);
  if (powered_ && config_.power) config_.power(config_.context, false);
}
bool VoiceAudio::Open(const VoiceAudioConfig &c) {
  if (tx_ || rx_ || device_) return false;
  config_ = c;
  if (!SwitchPower(false,true) || !SwitchPower(true,false)) return false;
  if (c.power) { powered_ = true; if (!c.power(c.context, true)) return false; }
  if (c.rail_pin >= 0) {
    powered_=true;
    if (gpio_set_direction(static_cast<gpio_num_t>(c.rail_pin),GPIO_MODE_OUTPUT)!=ESP_OK ||
        gpio_set_level(static_cast<gpio_num_t>(c.rail_pin),c.rail_active_high)!=ESP_OK) return false;
    vTaskDelay(pdMS_TO_TICKS(10));
  }
  if (Raw()) {
    if (c.pa>=0 && gpio_set_direction(static_cast<gpio_num_t>(c.pa),GPIO_MODE_OUTPUT)!=ESP_OK) return false;
    if (c.codec!=VoiceAudioConfig::Codec::Cardputer && !OpenRaw(true)) return false;
    Recording(true); return healthy_;
  }
  int bus_port = c.i2c_port;
  if (!base_i2c::Acquire(c.sda, c.scl, c.i2c_port, bus_, bus_port, own_bus_))
    return false;
  i2s_chan_config_t channel =
      I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  channel.dma_desc_num = 4;
  channel.dma_frame_num = 160;
  channel.auto_clear = true;
  if (i2s_new_channel(&channel, &tx_, &rx_) != ESP_OK)
    return false;
  i2s_std_config_t i2s{};
  i2s.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(16000);
  i2s.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,
                                                     I2S_SLOT_MODE_STEREO);
  i2s.gpio_cfg.mclk = static_cast<gpio_num_t>(c.mclk);
  i2s.gpio_cfg.bclk = static_cast<gpio_num_t>(c.bclk);
  i2s.gpio_cfg.ws = static_cast<gpio_num_t>(c.ws);
  i2s.gpio_cfg.dout = static_cast<gpio_num_t>(c.dout);
  i2s.gpio_cfg.din = static_cast<gpio_num_t>(c.din);
  if (c.codec==VoiceAudioConfig::Codec::RawSpeaker) i2s.slot_cfg=I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT,I2S_SLOT_MODE_STEREO);
  i2s.clk_cfg.mclk_multiple = static_cast<i2s_mclk_multiple_t>(c.mclk_multiple);
  if (i2s_channel_init_std_mode(tx_, &i2s) != ESP_OK) return false;
  if (c.input_slots == 4) {
#if SOC_I2S_SUPPORTS_TDM
    i2s_tdm_config_t tdm{};
    tdm.clk_cfg = I2S_TDM_CLK_DEFAULT_CONFIG(16000);
    tdm.clk_cfg.mclk_multiple = static_cast<i2s_mclk_multiple_t>(c.mclk_multiple);
    tdm.slot_cfg = I2S_TDM_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO,
        static_cast<i2s_tdm_slot_mask_t>(15));
    tdm.gpio_cfg.mclk = static_cast<gpio_num_t>(c.mclk);
    tdm.gpio_cfg.bclk = static_cast<gpio_num_t>(c.bclk);
    tdm.gpio_cfg.ws = static_cast<gpio_num_t>(c.ws);
    tdm.gpio_cfg.dout = I2S_GPIO_UNUSED;
    tdm.gpio_cfg.din = static_cast<gpio_num_t>(c.din);
    if (i2s_channel_init_tdm_mode(rx_, &tdm) != ESP_OK) return false;
#else
    return false;
#endif
  } else if (i2s_channel_init_std_mode(rx_, &i2s) != ESP_OK) return false;
  if (i2s_channel_enable(tx_) != ESP_OK || i2s_channel_enable(rx_) != ESP_OK) return false;
  audio_codec_i2s_cfg_t data{};
  data.port = I2S_NUM_0;
  data.rx_handle = rx_;
  data.tx_handle = tx_;
  data_ = audio_codec_new_i2s_data(&data);
  audio_codec_i2c_cfg_t ctrl{};
  ctrl.port = bus_port;
  ctrl.addr = c.address;
  ctrl.bus_handle = bus_;
  control_ = audio_codec_new_i2c_ctrl(&ctrl);
  gpio_ = audio_codec_new_gpio();
  if (!data_ || !control_ || !gpio_)
    return false;
  if (c.codec == VoiceAudioConfig::Codec::Es8311) {
    uint8_t reset = 0x1f;
    if (control_->write_reg(control_, 0, 1, &reset, 1) != 0)
      return false;
    vTaskDelay(pdMS_TO_TICKS(5));
    es8311_codec_cfg_t cfg{};
    cfg.ctrl_if = control_;
    cfg.gpio_if = gpio_;
    cfg.codec_mode = c.input_codec == VoiceAudioConfig::InputCodec::Same ? ESP_CODEC_DEV_WORK_MODE_BOTH : ESP_CODEC_DEV_WORK_MODE_DAC;
    cfg.pa_pin = c.keep_pa ? -1 : c.pa;
    cfg.pa_reverted = c.pa_inverted;
    cfg.use_mclk = c.use_mclk;
    cfg.mclk_div = c.mclk_multiple;
    cfg.hw_gain.pa_voltage = c.pa_voltage;
    cfg.hw_gain.codec_dac_voltage = 3.3;
    codec_ = es8311_codec_new(&cfg);
  } else if (c.codec == VoiceAudioConfig::Codec::Es8389) {
    es8389_codec_cfg_t cfg{};
    cfg.ctrl_if = control_;
    cfg.gpio_if = gpio_;
    cfg.codec_mode = c.input_codec == VoiceAudioConfig::InputCodec::Same ? ESP_CODEC_DEV_WORK_MODE_BOTH : ESP_CODEC_DEV_WORK_MODE_DAC;
    cfg.pa_pin = c.keep_pa ? -1 : c.pa;
    cfg.pa_reverted = c.pa_inverted;
    cfg.use_mclk = c.use_mclk;
    cfg.hw_gain.pa_voltage = c.pa_voltage;
    cfg.hw_gain.codec_dac_voltage = 3.3;
    codec_ = es8389_codec_new(&cfg);
  }
  else if (c.codec == VoiceAudioConfig::Codec::Es8388) {
    es8388_codec_cfg_t cfg{}; cfg.ctrl_if=control_; cfg.gpio_if=gpio_;
    cfg.codec_mode=c.input_codec == VoiceAudioConfig::InputCodec::Same ? ESP_CODEC_DEV_WORK_MODE_BOTH : ESP_CODEC_DEV_WORK_MODE_DAC;
    cfg.master_mode=true; cfg.pa_pin=c.pa; cfg.pa_reverted=c.pa_inverted;
    cfg.hw_gain.pa_voltage=c.pa_voltage; cfg.hw_gain.codec_dac_voltage=3.3;
    codec_=es8388_codec_new(&cfg);
  } else if (c.codec == VoiceAudioConfig::Codec::Es8374) {
    es8374_codec_cfg_t cfg{}; cfg.ctrl_if=control_; cfg.gpio_if=gpio_;
    cfg.codec_mode=ESP_CODEC_DEV_WORK_MODE_BOTH; cfg.pa_pin=c.pa;
    codec_=es8374_codec_new(&cfg);
  } else if (c.codec == VoiceAudioConfig::Codec::Es8156) {
    es8156_codec_cfg_t cfg{}; cfg.ctrl_if=control_; cfg.gpio_if=gpio_; cfg.pa_pin=c.pa;
    cfg.hw_gain.pa_voltage=c.pa_voltage; cfg.hw_gain.codec_dac_voltage=3.3;
    codec_=es8156_codec_new(&cfg);
  } else if (c.codec == VoiceAudioConfig::Codec::Aw88298) {
    aw88298_codec_cfg_t cfg{}; cfg.ctrl_if=control_; cfg.gpio_if=gpio_; cfg.reset_pin=-1;
    cfg.hw_gain.pa_voltage=c.pa_voltage; cfg.hw_gain.codec_dac_voltage=3.3; cfg.hw_gain.pa_gain=1;
    codec_=aw88298_codec_new(&cfg);
  }
  if (!codec_ && c.codec!=VoiceAudioConfig::Codec::RawSpeaker)
    return false;
  if (c.input_codec != VoiceAudioConfig::InputCodec::Same) {
    ctrl.addr=c.input_address;
    input_control_=audio_codec_new_i2c_ctrl(&ctrl);
    if (!input_control_) return false;
    if (c.input_codec == VoiceAudioConfig::InputCodec::Es7210) {
      es7210_codec_cfg_t cfg{}; cfg.ctrl_if=input_control_; cfg.mic_selected=c.mic_selected;
      input_codec_=es7210_codec_new(&cfg);
    } else {
      es7243e_codec_cfg_t cfg{}; cfg.ctrl_if=input_control_;
      input_codec_=es7243e_codec_new(&cfg);
    }
    if (!input_codec_) return false;
  }
  if(c.start_disabled){i2s_channel_disable(tx_);i2s_channel_disable(rx_);}
  esp_codec_dev_cfg_t device{};
  device.dev_type=ESP_CODEC_DEV_TYPE_OUT; device.codec_if=codec_; device.data_if=data_;
  device_=esp_codec_dev_new(&device);
  if (!device_) return false;
  esp_codec_set_disable_when_closed(device_, false);
  esp_codec_dev_sample_info_t format{};
  format.bits_per_sample=c.codec==VoiceAudioConfig::Codec::RawSpeaker ? 32 : 16; format.channel=(c.codec==VoiceAudioConfig::Codec::Es8389 || c.codec==VoiceAudioConfig::Codec::RawSpeaker) ? 2 : 1;
  format.sample_rate=16000; format.mclk_multiple=c.mclk_multiple;
  if (esp_codec_dev_open(device_, &format)!=ESP_CODEC_DEV_OK) return false;
  device.dev_type=ESP_CODEC_DEV_TYPE_IN; device.codec_if=input_codec_ ? input_codec_ : codec_;
  input_=esp_codec_dev_new(&device);
  if (!input_) return false;
  esp_codec_set_disable_when_closed(input_, false);
  format.bits_per_sample=16; format.channel=c.input_slots; format.channel_mask=ESP_CODEC_DEV_MAKE_CHANNEL_MASK(c.input_slot);
  if (esp_codec_dev_open(input_, &format)!=ESP_CODEC_DEV_OK ||
      esp_codec_dev_set_in_gain(input_,c.input_gain)!=ESP_CODEC_DEV_OK ||
      esp_codec_dev_set_out_vol(device_,50)!=ESP_CODEC_DEV_OK) return false;
  if (c.codec == VoiceAudioConfig::Codec::Es8388) {
    uint8_t volume=30;
    for (int reg : {46,47,48,49}) if (control_->write_reg(control_,reg,1,&volume,1)!=0) return false;
  }
  Recording(true);
  return true;
}
void VoiceAudio::Recording(bool active) {
  if (mute_initialized_ && muted_==active) return;
  if (!SwitchPower(true,!active)) healthy_=false;
  if ((!mute_initialized_ || muted_!=active) && config_.codec==VoiceAudioConfig::Codec::Cardputer) {
    if (!OpenRaw(active)) healthy_=false;
  }
  if(active && (!mute_initialized_ || !muted_)) decimate_.Reset();
  if (!mute_initialized_ || muted_ != active) {
    if (device_)
      esp_codec_dev_set_out_mute(device_, active);
    muted_ = active;
    mute_initialized_ = true;
  }
  if (config_.speaker && !config_.speaker(config_.context, !active)) healthy_=false;
  if (config_.pa >= 0 && !config_.keep_pa)
    gpio_set_level(static_cast<gpio_num_t>(config_.pa), config_.pa_inverted ? (active ? 1 : 0) : (active ? 0 : 1));
  if (active && rx_) {
    // Discard old RX DMA (including previous playback echo) before recording.
    // This is bounded FIFO draining, not silence/VAD detection.
    uint8_t stale[512];
    size_t got = 0;
    for (int i = 0; i < 8; ++i) {
      if (i2s_channel_read(rx_, stale, sizeof(stale), &got, 0) != ESP_OK ||
          got == 0)
        break;
    }
  }
}
int VoiceAudio::Read(int16_t *p, size_t samples) {
  if (!healthy_) return -1;
  if (Raw()) {
    if (config_.codec == VoiceAudioConfig::Codec::AdcPdm)
      return input_ && esp_codec_dev_read(input_,p,samples*sizeof(int16_t))==ESP_CODEC_DEV_OK ? samples : -1;
    if (!rx_ || !muted_) return -1;
    const size_t wanted=std::min<size_t>(samples,320);
    const size_t multiplier=config_.input_rate==32000 ? 2 : 1;
    const size_t bytes_per_sample=config_.raw_bits/8;
    // PDM may need 32 kHz to meet its minimum physical clock. Read at most
    // 20 ms and decimate without dropping an incomplete sample or channel.
    alignas(4) uint8_t buffer[2560];
    const size_t request=std::min(sizeof(buffer),wanted*multiplier*bytes_per_sample*config_.raw_input_slots);
    size_t got=0;
    if (i2s_channel_read(rx_,buffer,request,&got,200)!=ESP_OK || got%(bytes_per_sample*config_.raw_input_slots)) return -1;
    size_t out=0;
    for(size_t i=0;i<got/(bytes_per_sample*config_.raw_input_slots);++i){
      int32_t value=config_.raw_bits==32 ? reinterpret_cast<int32_t*>(buffer)[i*config_.raw_input_slots]>>12 : reinterpret_cast<int16_t*>(buffer)[i*config_.raw_input_slots];
      const int16_t sample=static_cast<int16_t>(std::clamp<float>(value*config_.raw_mic_gain,-32768,32767));
      if(multiplier==1)p[out++]=sample;
      else if(decimate_.Push(sample,p[out]))++out;
    }
    return out;
  }

  return device_ && esp_codec_dev_read(input_ ? input_ : device_, p,
                                       samples * sizeof(int16_t)) ==
                        ESP_CODEC_DEV_OK
             ? static_cast<int>(samples)
             : -1;
}
bool VoiceAudio::Write(const int16_t *p, size_t samples) {
  if (!healthy_) return false;
  if (Raw()) {
    if (!tx_ || muted_) return false;
    int32_t buffer[160];
    for (size_t offset=0;offset<samples;) {
      const size_t n=std::min<size_t>(160,samples-offset);
      size_t bytes=n*(config_.raw_bits/8);
      if(config_.raw_bits==32) for(size_t i=0;i<n;++i)buffer[i]=int32_t(p[offset+i])*16384;
      else for(size_t i=0;i<n;++i)reinterpret_cast<int16_t*>(buffer)[i]=p[offset+i]/2;
      size_t written=0;
      if(i2s_channel_write(tx_,buffer,bytes,&written,200)!=ESP_OK || written!=bytes)return false;
      offset+=n;
    }
    return true;
  }

  if (!device_)
    return false;
  if (config_.codec==VoiceAudioConfig::Codec::RawSpeaker) {
    int32_t stereo[320];
    for(size_t offset=0;offset<samples;){
      const size_t n=std::min<size_t>(160,samples-offset);
      for(size_t i=0;i<n;++i)stereo[2*i]=stereo[2*i+1]=int32_t(p[offset+i])*16384;
      if(esp_codec_dev_write(device_,stereo,n*2*sizeof(int32_t))!=ESP_CODEC_DEV_OK)return false;
      offset+=n;
    }
    return true;
  }
  if (config_.codec == VoiceAudioConfig::Codec::Es8389) {
    int16_t stereo[320];
    for (size_t offset = 0; offset < samples;) {
      const size_t n = std::min<size_t>(160, samples - offset);
      for (size_t i = 0; i < n; ++i)
        stereo[2 * i] = stereo[2 * i + 1] = p[offset + i];
      if (esp_codec_dev_write(device_, stereo, n * 2 * sizeof(int16_t)) !=
          ESP_CODEC_DEV_OK)
        return false;
      offset += n;
    }
    return true;
  }
  return esp_codec_dev_write(device_, const_cast<int16_t *>(p),
                             samples * sizeof(int16_t)) == ESP_CODEC_DEV_OK;
}

bool VoiceAudio::Raw() const {
  using C=VoiceAudioConfig::Codec;
  return config_.codec==C::I2sSimplex || config_.codec==C::I2sDuplex || config_.codec==C::Pdm || config_.codec==C::Cardputer || config_.codec==C::AdcPdm;
}
bool VoiceAudio::OpenRaw(bool recording) {
  const auto &c=config_;using C=VoiceAudioConfig::Codec;
  const bool half=c.codec==C::Cardputer;
  if(half) {
    if(tx_){i2s_channel_disable(tx_);i2s_del_channel(tx_);tx_=nullptr;}
    if(rx_){i2s_channel_disable(rx_);i2s_del_channel(rx_);rx_=nullptr;}
  }
  if(c.codec==C::AdcPdm) {
#if CONFIG_CODEC_DATA_ADC_SUPPORT && SOC_I2S_SUPPORTS_PDM_TX
    audio_codec_adc_cfg_t cfg{};
    cfg.continuous_cfg.max_store_buf_size=2048;cfg.continuous_cfg.conv_frame_size=1024;
    cfg.continuous_cfg.sample_freq_hz=16000;cfg.continuous_cfg.conv_mode=ADC_CONV_SINGLE_UNIT_1;
    cfg.continuous_cfg.format=ADC_DIGI_OUTPUT_FORMAT_TYPE2;cfg.continuous_cfg.pattern_num=1;
    cfg.continuous_cfg.cfg_mode=AUDIO_CODEC_ADC_CFG_MODE_SINGLE_UNIT;
    auto &adc=cfg.continuous_cfg.cfg.single_unit;adc.unit_id=ADC_UNIT_1;adc.atten=ADC_ATTEN_DB_12;
    adc.bit_width=ADC_BITWIDTH_12;adc.channel_id[0]=c.adc_channel;
    adc_data_=audio_codec_new_adc_data(&cfg);if(!adc_data_)return false;
    esp_codec_dev_cfg_t dev{};dev.dev_type=ESP_CODEC_DEV_TYPE_IN;dev.data_if=adc_data_;
    input_=esp_codec_dev_new(&dev);if(!input_)return false;
    esp_codec_dev_sample_info_t fmt{};fmt.bits_per_sample=16;fmt.channel=1;fmt.sample_rate=16000;
    if(esp_codec_dev_open(input_,&fmt)!=ESP_CODEC_DEV_OK)return false;
    i2s_chan_config_t ch=I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0,I2S_ROLE_MASTER);ch.auto_clear=true;ch.dma_desc_num=4;ch.dma_frame_num=160;
    if(i2s_new_channel(&ch,&tx_,nullptr)!=ESP_OK)return false;
    i2s_pdm_tx_config_t pdm{};pdm.clk_cfg=I2S_PDM_TX_CLK_DEFAULT_CONFIG(16000);pdm.clk_cfg.up_sample_fs=441;
    pdm.slot_cfg=I2S_PDM_TX_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,I2S_SLOT_MODE_MONO);
    pdm.slot_cfg.sd_scale=pdm.slot_cfg.hp_scale=pdm.slot_cfg.lp_scale=pdm.slot_cfg.sinc_scale=I2S_PDM_SIG_SCALING_MUL_4;
    pdm.gpio_cfg.clk=I2S_GPIO_UNUSED;pdm.gpio_cfg.dout=static_cast<gpio_num_t>(c.dout);
    if(i2s_channel_init_pdm_tx_mode(tx_,&pdm)!=ESP_OK || i2s_channel_enable(tx_)!=ESP_OK)return false;
    gpio_set_drive_capability(static_cast<gpio_num_t>(c.dout),GPIO_DRIVE_CAP_0);
    if(c.pdm_negative>=0){
      const auto pin=static_cast<gpio_num_t>(c.pdm_negative);
      if(gpio_set_direction(pin,GPIO_MODE_OUTPUT)!=ESP_OK)return false;
      esp_rom_gpio_connect_out_signal(pin,I2SO_SD_OUT_IDX,true,false);gpio_set_drive_capability(pin,GPIO_DRIVE_CAP_0);
    }
    return true;
#else
    return false;
#endif
  }
  const bool pdm=c.codec==C::Pdm || half;
  const bool duplex=c.codec==C::I2sDuplex;
  i2s_chan_config_t channel=I2S_CHANNEL_DEFAULT_CONFIG(c.tx_port,I2S_ROLE_MASTER);
  channel.dma_desc_num=4;channel.dma_frame_num=160;channel.auto_clear=true;
  if(duplex) {if(i2s_new_channel(&channel,&tx_,&rx_)!=ESP_OK)return false;}
  else {
    if(!half || !recording)if(i2s_new_channel(&channel,&tx_,nullptr)!=ESP_OK)return false;
    channel.id=c.rx_port;
    if(!half || recording)if(i2s_new_channel(&channel,nullptr,&rx_)!=ESP_OK)return false;
  }
  i2s_std_config_t fmt{};fmt.clk_cfg=I2S_STD_CLK_DEFAULT_CONFIG(16000);
  fmt.slot_cfg=I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(static_cast<i2s_data_bit_width_t>(c.raw_bits),I2S_SLOT_MODE_MONO);
  fmt.slot_cfg.slot_mask=static_cast<i2s_std_slot_mask_t>(c.speaker_slot_mask);
  fmt.gpio_cfg.mclk=I2S_GPIO_UNUSED;fmt.gpio_cfg.bclk=static_cast<gpio_num_t>(c.bclk);
  fmt.gpio_cfg.ws=static_cast<gpio_num_t>(c.ws);fmt.gpio_cfg.dout=static_cast<gpio_num_t>(c.dout);
  fmt.gpio_cfg.din=I2S_GPIO_UNUSED;
  if(tx_ && (i2s_channel_init_std_mode(tx_,&fmt)!=ESP_OK || i2s_channel_enable(tx_)!=ESP_OK))return false;
  if(rx_) {
    if(pdm) {
#if SOC_I2S_SUPPORTS_PDM_RX
      i2s_pdm_rx_config_t mic{};mic.clk_cfg=I2S_PDM_RX_CLK_DEFAULT_CONFIG(static_cast<uint32_t>(c.input_rate));
      mic.slot_cfg=I2S_PDM_RX_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,I2S_SLOT_MODE_MONO);
      mic.slot_cfg.slot_mask=static_cast<i2s_pdm_slot_mask_t>(c.microphone_slot_mask);
      mic.gpio_cfg.clk=static_cast<gpio_num_t>(c.mic_ws);mic.gpio_cfg.din=static_cast<gpio_num_t>(c.din);
      if(i2s_channel_init_pdm_rx_mode(rx_,&mic)!=ESP_OK)return false;
#else
      return false;
#endif
    } else {
      fmt.clk_cfg=I2S_STD_CLK_DEFAULT_CONFIG(static_cast<uint32_t>(c.input_rate));
      fmt.slot_cfg.slot_mask=static_cast<i2s_std_slot_mask_t>(c.microphone_slot_mask);
      if(c.raw_input_slots==2)fmt.slot_cfg.slot_mode=I2S_SLOT_MODE_STEREO;
      fmt.gpio_cfg.bclk=static_cast<gpio_num_t>(duplex ? c.bclk : c.mic_bclk);
      fmt.gpio_cfg.ws=static_cast<gpio_num_t>(duplex ? c.ws : c.mic_ws);
      fmt.gpio_cfg.dout=I2S_GPIO_UNUSED;fmt.gpio_cfg.din=static_cast<gpio_num_t>(c.din);
      if(i2s_channel_init_std_mode(rx_,&fmt)!=ESP_OK)return false;
    }
    if(i2s_channel_enable(rx_)!=ESP_OK)return false;
  }
  return true;
}

bool VoiceAudio::SwitchPower(bool speaker,bool on) {
  bool success=true;
  std::lock_guard<std::mutex> guard(base_i2c::registers_mutex);
  for(const auto &s:config_.switches){
    if(s.address<0 || s.speaker!=speaker)continue;
    const auto bus=base_i2c::Find(s.sda,s.scl);
    if(!bus){success=false;continue;}
    i2c_device_config_t cfg{};cfg.dev_addr_length=I2C_ADDR_BIT_LEN_7;cfg.device_address=s.address;cfg.scl_speed_hz=100000;
    i2c_master_dev_handle_t dev=nullptr;
    if(i2c_master_bus_add_device(bus,&cfg,&dev)!=ESP_OK){success=false;continue;}
    uint8_t value=0;
    auto result=i2c_master_transmit_receive(dev,&s.reg,1,&value,1,100);
    if(result==ESP_OK){
      const uint8_t bytes[]={s.reg,static_cast<uint8_t>((value&~s.mask)|((on?s.on:s.off)&s.mask))};
      result=i2c_master_transmit(dev,bytes,2,100);
    }
    i2c_master_bus_rm_device(dev);if(result!=ESP_OK)success=false;
  }
  if(on && !speaker) vTaskDelay(pdMS_TO_TICKS(10));
  return success;
}
