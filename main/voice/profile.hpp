#pragma once
#include <cstdint>
#include <array>

struct VoiceAudioConfig {
  enum class Codec { Es8311, Es8389, I2sSimplex, I2sDuplex, Es8388, Es8374,
                     Es8156, Aw88298, Pdm, Cardputer, AdcPdm, RawSpeaker } codec = Codec::Es8311;
  int sda = -1, scl = -1, mclk = -1, bclk = -1, ws = -1, dout = -1, din = -1,
      pa = -1;
  uint8_t address = 0x30;
  bool use_mclk = true;
  bool pa_inverted = false;
  int mic_bclk = -1, mic_ws = -1;
  int speaker_slot_mask = 1, microphone_slot_mask = 1;
  enum class InputCodec { Same, Es7210, Es7243e } input_codec = InputCodec::Same;
  uint8_t input_address = 0x80, mic_selected = 15;
  int i2c_port = 0, input_slots = 1, input_slot = 0, mclk_multiple = 256;
  int input_rate = 16000;
  float input_gain = 24, pa_voltage = 5;
  int raw_bits = 32, raw_input_slots = 1, tx_port = 0, rx_port = 1;
  int rail_pin = -1; bool rail_active_high = true;
  int adc_channel = -1, pdm_negative = -1;
  float raw_mic_gain = 1;
  bool keep_pa = false, start_disabled = false;
  void *context = nullptr;
  bool (*power)(void *, bool) = nullptr;
  bool (*speaker)(void *, bool) = nullptr;
  struct RegisterSwitch {
    int sda=-1,scl=-1,address=-1;
    uint8_t reg=0,mask=0,on=0,off=0;
    bool speaker=false;
  };
  std::array<RegisterSwitch,8> switches{};
};
