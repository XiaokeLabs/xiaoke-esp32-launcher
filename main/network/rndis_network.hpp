#pragma once

#include "esp_event.h"
#include "esp_netif.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "iot_eth.h"
#include "iot_eth_netif_glue.h"
#include "iot_usbh_rndis.h"

// 独立的 Base 原生网络传输。重试复用一个接口；不导入上游聊天/音频业务。
class RndisNetwork {
public:
  RndisNetwork() = default;
  RndisNetwork(const RndisNetwork &) = delete;
  RndisNetwork &operator=(const RndisNetwork &) = delete;
  bool Start();
  bool Connected() const;

private:
  bool Initialize();
  void Cleanup();
  static void Event(void *, esp_event_base_t, int32_t, void *);
  EventGroupHandle_t events_ = nullptr;
  esp_event_handler_instance_t eth_event_ = nullptr, ip_event_ = nullptr;
  esp_netif_t *netif_ = nullptr;
  iot_eth_driver_t *driver_ = nullptr;
  iot_eth_handle_t eth_ = nullptr;
  iot_eth_netif_glue_handle_t glue_ = nullptr;
  bool cdc_installed_ = false, started_ = false;
  // 原生 CDC 会保存指针，不能使用函数局部数组或临时 calloc 后遗失所有权。
  usb_device_match_id_t matches_[2]{};
};
