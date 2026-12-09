#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <vector>
#include <algorithm>
using esp_err_t=int;using i2c_port_num_t=int;using i2s_mclk_multiple_t=int;using i2s_tdm_slot_mask_t=int;using i2s_data_bit_width_t=int;using i2s_pdm_slot_mask_t=int;using i2c_master_dev_handle_t=void*;using i2s_std_slot_mask_t=int;using gpio_num_t=int;using i2s_chan_handle_t=void*;using i2c_master_bus_handle_t=void*;using esp_codec_dev_handle_t=void*;
constexpr int ESP_ERR_INVALID_ARG=-2,ESP_ERR_INVALID_STATE=-3,I2C_ADDR_BIT_LEN_7=0,ESP_CODEC_DEV_WORK_MODE_DAC=1,ESP_OK=0,I2S_NUM_0=0,I2S_NUM_1=1,I2C_NUM_0=0,I2S_ROLE_MASTER=0,I2S_CLK_SRC_DEFAULT=0,I2S_DATA_BIT_WIDTH_16BIT=16,I2S_DATA_BIT_WIDTH_32BIT=32,I2S_SLOT_MODE_MONO=1,I2S_SLOT_MODE_STEREO=2,I2S_STD_SLOT_LEFT=1,I2S_GPIO_UNUSED=-1,GPIO_MODE_OUTPUT=1,I2C_CLK_SRC_DEFAULT=0,ESP_CODEC_DEV_OK=0,ESP_CODEC_DEV_WORK_MODE_BOTH=0,ESP_CODEC_DEV_TYPE_IN=1,ESP_CODEC_DEV_TYPE_OUT=2,ESP_CODEC_DEV_TYPE_IN_OUT=3;
#define SOC_HP_I2C_NUM 2
#define SOC_I2S_SUPPORTS_TDM 1
#define SOC_I2S_SUPPORTS_PDM_RX 1
#ifndef SOC_I2S_NUM
#define SOC_I2S_NUM 2
#endif
#define I2S_CHANNEL_DEFAULT_CONFIG(a,b) i2s_chan_config_t{a}
#define I2S_STD_CLK_DEFAULT_CONFIG(a) clk_t{a}
#define I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(a,b) slot_t{a,b}
#define pdMS_TO_TICKS(a) a
inline void vTaskDelay(int){}
struct i2s_chan_config_t{int id;int dma_desc_num=0,dma_frame_num=0;bool auto_clear=false;};
struct clk_t{uint32_t sample_rate_hz;int mclk_multiple=256;};struct slot_t{int data_bit_width,slot_mode,slot_mask=0;};struct pins_t{int mclk,bclk,ws,dout,din;};
struct i2s_std_config_t{clk_t clk_cfg{};slot_t slot_cfg{};pins_t gpio_cfg{};};
struct i2c_master_bus_config_t{int i2c_port,sda_io_num,scl_io_num,clk_source,glitch_ignore_cnt;struct{bool enable_internal_pullup;}flags;};
inline i2s_std_config_t configured[2];inline int codec_calls=0,write_count=0;inline bool fail_write=false;
inline int i2s_new_channel(const i2s_chan_config_t*c,void**tx,void**rx){if(c->id<0 || c->id>=SOC_I2S_NUM)return -1;if(tx)*tx=(void*)(intptr_t)(c->id+1);if(rx)*rx=(void*)(intptr_t)(c->id+1);return 0;}
inline int i2s_channel_init_std_mode(void*h,const i2s_std_config_t*c){configured[(intptr_t)h-1]=*c;return 0;}
inline int i2s_channel_enable(void*){return 0;}inline int i2s_channel_disable(void*){return 0;}inline int i2s_del_channel(void*){return 0;}
inline int i2s_channel_read(void*,void*p,size_t n,size_t*got,int timeout){if(!timeout){*got=0;return 0;}int32_t pattern[]={INT32_MIN,-4096,0,4096,INT32_MAX};n=n<20?n:20;std::memcpy(p,pattern,n);*got=n;return 0;}
inline int i2s_channel_write(void*,const void*p,size_t n,size_t*written,int){if(fail_write){*written=0;return -1;}if(n>640)return -1;const auto*raw=(const int32_t*)p;for(size_t i=0;i<n/4;i++)if(raw[i]!=-536870912)return -1;*written=n;++write_count;return 0;}
inline int gpio_set_direction(int,int){return 0;}inline int gpio_set_level(int,int){return 0;}
// NATIVE_BUS_STUB_BEGIN
inline bool codec_enabled=false;inline void *native_buses[2]={};inline int bus_creates=0;
inline int i2c_master_get_bus_handle(int port,void **out){++codec_calls;*out=native_buses[port];return *out?0:-1;}
inline int i2c_new_master_bus(const i2c_master_bus_config_t*c,void**out){if(!codec_enabled || native_buses[c->i2c_port])return -1;*out=native_buses[c->i2c_port]=reinterpret_cast<void*>(intptr_t(c->i2c_port+1));++bus_creates;return 0;}
inline int i2c_del_master_bus(void*h){for(auto &b:native_buses)if(b==h)b=nullptr;return 0;}
// NATIVE_BUS_STUB_END
struct audio_codec_data_if_t{};struct audio_codec_gpio_if_t{};struct audio_codec_if_t{};
struct audio_codec_ctrl_if_t{int(*write_reg)(const audio_codec_ctrl_if_t*,int,int,void*,int);};
struct audio_codec_i2s_cfg_t{int port;void*rx_handle;void*tx_handle;};struct audio_codec_i2c_cfg_t{int port,addr;void*bus_handle;};
struct codec_cfg{const audio_codec_ctrl_if_t*ctrl_if;const audio_codec_gpio_if_t*gpio_if;int codec_mode,pa_pin,mclk_div=256,reset_pin=-1,mic_selected=15;bool use_mclk,pa_reverted,master_mode;struct{float pa_voltage,codec_dac_voltage,pa_gain;}hw_gain;};using es8311_codec_cfg_t=codec_cfg;using es8389_codec_cfg_t=codec_cfg;
struct esp_codec_dev_cfg_t{int dev_type;const audio_codec_if_t*codec_if;const audio_codec_data_if_t*data_if;};struct esp_codec_dev_sample_info_t{int bits_per_sample,channel,sample_rate,channel_mask=0,mclk_multiple=256;};

inline int factory_step=0,fail_factory=-1,live_data=0,live_control=0,live_gpio=0,live_codec=0,live_device=0;
inline bool fail_codec_read=false,fail_codec_write=false;inline float captured_gain=0;
inline bool factory_fail(){return !codec_enabled || factory_step++==fail_factory;}
inline std::vector<int> control_addresses,opened_channels,opened_masks,opened_bits;
inline codec_cfg output_config{},input_config{};inline std::vector<uint8_t> codec_write;
inline int reg_write(const audio_codec_ctrl_if_t*,int,int,void*,int){return 0;}
inline const audio_codec_data_if_t*audio_codec_new_i2s_data(const audio_codec_i2s_cfg_t*){if(factory_fail())return nullptr;static audio_codec_data_if_t data;++live_data;return &data;}
inline const audio_codec_ctrl_if_t*audio_codec_new_i2c_ctrl(const audio_codec_i2c_cfg_t*c){if(factory_fail())return nullptr;control_addresses.push_back(c->addr);static audio_codec_ctrl_if_t ctrl{reg_write};++live_control;return &ctrl;}
inline const audio_codec_gpio_if_t*audio_codec_new_gpio(){if(factory_fail())return nullptr;static audio_codec_gpio_if_t gpio;++live_gpio;return &gpio;}
inline const audio_codec_if_t*make_codec(const codec_cfg*c,bool input=false){if(factory_fail())return nullptr;(input?input_config:output_config)=*c;static audio_codec_if_t codec;++live_codec;return &codec;}
inline const audio_codec_if_t*es8311_codec_new(const codec_cfg*c){return make_codec(c);}inline const audio_codec_if_t*es8389_codec_new(const codec_cfg*c){return make_codec(c);}
struct FakeDevice{int type;};
inline void*esp_codec_dev_new(const esp_codec_dev_cfg_t*c){if(factory_fail())return nullptr;++live_device;return new FakeDevice{c->dev_type};}
inline int esp_codec_dev_close(void*){return 0;}inline void esp_codec_dev_delete(void*p){--live_device;delete static_cast<FakeDevice*>(p);}
inline void audio_codec_delete_codec_if(const audio_codec_if_t*){--live_codec;}inline void audio_codec_delete_ctrl_if(const audio_codec_ctrl_if_t*){--live_control;}inline void audio_codec_delete_gpio_if(const audio_codec_gpio_if_t*){--live_gpio;}inline void audio_codec_delete_data_if(const audio_codec_data_if_t*){--live_data;}
inline int esp_codec_dev_open(void*,const esp_codec_dev_sample_info_t*c){opened_channels.push_back(c->channel);opened_masks.push_back(c->channel_mask);opened_bits.push_back(c->bits_per_sample);return 0;}inline void esp_codec_set_disable_when_closed(void*,bool){}
inline int esp_codec_dev_set_in_gain(void*,float gain){captured_gain=gain;return 0;}inline int esp_codec_dev_set_out_vol(void*,int){return 0;}inline int esp_codec_dev_set_out_mute(void*,bool){return 0;}
inline int esp_codec_dev_read(void*,void*p,int n){if(fail_codec_read)return -1;std::memset(p,0,n);return 0;}
inline int esp_codec_dev_write(void*,void*p,int n){if(fail_codec_write)return -1;codec_write.assign(static_cast<uint8_t*>(p),static_cast<uint8_t*>(p)+n);return 0;}
using es8388_codec_cfg_t=codec_cfg;using es8374_codec_cfg_t=codec_cfg;using es8156_codec_cfg_t=codec_cfg;using aw88298_codec_cfg_t=codec_cfg;using es7210_codec_cfg_t=codec_cfg;using es7243e_codec_cfg_t=codec_cfg;
#define ESP_CODEC_DEV_MAKE_CHANNEL_MASK(x) (1<<(x))
inline const audio_codec_if_t*es8388_codec_new(const codec_cfg*c){return make_codec(c);}inline const audio_codec_if_t*es8374_codec_new(const codec_cfg*c){return make_codec(c);}
inline const audio_codec_if_t*es8156_codec_new(const codec_cfg*c){return make_codec(c);}inline const audio_codec_if_t*aw88298_codec_new(const codec_cfg*c){return make_codec(c);}
inline const audio_codec_if_t*es7210_codec_new(const codec_cfg*c){return make_codec(c,true);}inline const audio_codec_if_t*es7243e_codec_new(const codec_cfg*c){return make_codec(c,true);}
struct i2c_device_config_t{int dev_addr_length,device_address,scl_speed_hz;};
inline int i2c_master_bus_add_device(void*,const i2c_device_config_t*,void**){return -1;}
inline int i2c_master_bus_rm_device(void*){return 0;}
inline int i2c_master_transmit_receive(void*,const uint8_t*,size_t,void*,size_t,int){return -1;}
inline int i2c_master_transmit(void*,const uint8_t*,size_t,int){return -1;}
using i2s_tdm_config_t=i2s_std_config_t;
#define I2S_TDM_CLK_DEFAULT_CONFIG(a) I2S_STD_CLK_DEFAULT_CONFIG(a)
#define I2S_TDM_PHILIPS_SLOT_DEFAULT_CONFIG(a,b,c) slot_t{a,b,c}
inline int i2s_channel_init_tdm_mode(void*h,const i2s_tdm_config_t*c){return i2s_channel_init_std_mode(h,c);}
struct pdm_pins_t{int clk,din;};struct i2s_pdm_rx_config_t{clk_t clk_cfg;slot_t slot_cfg;pdm_pins_t gpio_cfg;};
#define I2S_PDM_RX_CLK_DEFAULT_CONFIG(a) I2S_STD_CLK_DEFAULT_CONFIG(a)
#define I2S_PDM_RX_SLOT_DEFAULT_CONFIG(a,b) I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(a,b)
inline int i2s_channel_init_pdm_rx_mode(void*,const i2s_pdm_rx_config_t*){return 0;}
