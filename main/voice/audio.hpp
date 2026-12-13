#pragma once
#include "driver/i2c_master.h"
#include "decimate.hpp"
#include "profile.hpp"
#include "driver/i2s_std.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <array>

// PCM voice capture uses no wake word, VAD, voiceprint, AEC or model memory.
class VoiceAudio {
public:
  ~VoiceAudio();
  bool Open(const VoiceAudioConfig &);
  void Recording(bool);
  int Read(int16_t *, size_t samples);
  bool Write(const int16_t *, size_t samples);

private:
  VoiceAudioConfig config_{};
  i2c_master_bus_handle_t bus_ = nullptr;
  bool own_bus_ = false;
  i2s_chan_handle_t tx_ = nullptr, rx_ = nullptr;
  const audio_codec_data_if_t *data_ = nullptr;
  const audio_codec_data_if_t *adc_data_ = nullptr;
  const audio_codec_ctrl_if_t *control_ = nullptr;
  const audio_codec_ctrl_if_t *input_control_ = nullptr;
  const audio_codec_gpio_if_t *gpio_ = nullptr;
  const audio_codec_if_t *codec_ = nullptr;
  const audio_codec_if_t *input_codec_ = nullptr;
  esp_codec_dev_handle_t device_ = nullptr, input_ = nullptr;
  bool muted_ = false, mute_initialized_ = false;
  bool powered_ = false, healthy_ = true;
  bool OpenRaw(bool recording);
  bool Raw() const;
  bool SwitchPower(bool speaker, bool on);
  VoiceDecimate2 decimate_;
};
