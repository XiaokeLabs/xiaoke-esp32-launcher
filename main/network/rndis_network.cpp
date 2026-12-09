#include "list_renderer.hpp"
#include "rndis_network.hpp"

#include "esp_log.h"
#include "network_handoff.h"
#include <cstdlib>

namespace {
constexpr EventBits_t kIpReady = BIT0;
constexpr char kTag[] = "rndis_net";
} // namespace

bool RndisNetwork::Connected() const {
  if (!events_ || !(xEventGroupGetBits(events_) & kIpReady) || !netif_)
    return false;
  esp_netif_ip_info_t info{};
  return esp_netif_is_netif_up(netif_) &&
         esp_netif_get_ip_info(netif_, &info) == ESP_OK && info.ip.addr != 0;
}

void RndisNetwork::Event(void *arg, esp_event_base_t base, int32_t id,
                         void *data) {
  auto &self = *static_cast<RndisNetwork *>(arg);
  if (base == IP_EVENT && id == IP_EVENT_ETH_GOT_IP && data) {
    const auto *event = static_cast<const ip_event_got_ip_t *>(data);
    if (event->esp_netif == self.netif_ && event->ip_info.ip.addr != 0)
      xEventGroupSetBits(self.events_, kIpReady);
  } else if (base == IOT_ETH_EVENT && data &&
             *static_cast<iot_eth_handle_t *>(data) == self.eth_ &&
             (id == IOT_ETH_EVENT_DISCONNECTED || id == IOT_ETH_EVENT_STOP)) {
    xEventGroupClearBits(self.events_, kIpReady);
  }
}

bool RndisNetwork::Initialize() {
  if (esp_netif_init() != ESP_OK)
    return false;
  const auto loop = esp_event_loop_create_default();
  if (loop != ESP_OK && loop != ESP_ERR_INVALID_STATE)
    return false;
  events_ = xEventGroupCreate();
  if (!events_)
    return false;
  esp_netif_inherent_config_t base = ESP_NETIF_INHERENT_DEFAULT_ETH();
  base.if_key = "XIAOKE_RNDIS";
  base.if_desc = "USB RNDIS";
  esp_netif_config_t cfg{};
  cfg.base = &base;
  cfg.stack = ESP_NETIF_NETSTACK_DEFAULT_ETH;
  netif_ = esp_netif_new(&cfg);
  if (!netif_)
    return false;
  if (esp_event_handler_instance_register(IOT_ETH_EVENT, ESP_EVENT_ANY_ID,
                                          Event, this, &eth_event_) != ESP_OK ||
      esp_event_handler_instance_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, Event,
                                          this, &ip_event_) != ESP_OK)
    return false;
  usbh_cdc_driver_config_t cdc{};
  cdc.task_stack_size = 4096;
  cdc.task_priority = 5;
  cdc.task_coreid = 0;
  if (usbh_cdc_driver_install(&cdc) != ESP_OK)
    return false;
  cdc_installed_ = true;
  matches_[0].match_flags = USB_DEVICE_ID_MATCH_VID_PID;
  matches_[0].idVendor = USB_DEVICE_VENDOR_ANY;
  matches_[0].idProduct = USB_DEVICE_PRODUCT_ANY;
  const iot_usbh_rndis_config_t rndis{.match_id_list = matches_};
  if (iot_eth_new_usb_rndis(&rndis, &driver_) != ESP_OK)
    return false;
  iot_eth_config_t eth_cfg{};
  eth_cfg.driver = driver_;
  if (iot_eth_install(&eth_cfg, &eth_) != ESP_OK)
    return false;
  glue_ = iot_eth_new_netif_glue(eth_);
  if (!glue_ || esp_netif_attach(netif_, glue_) != ESP_OK)
    return false;
  if (iot_eth_start(eth_) != ESP_OK)
    return false;
  started_ = true;
  return true;
}

void RndisNetwork::Cleanup() {
  // 仅处理初始化失败。成功后资源与固件同寿命，拔插由原生驱动管理。
  if (eth_event_)
    esp_event_handler_instance_unregister(IOT_ETH_EVENT, ESP_EVENT_ANY_ID,
                                          eth_event_);
  if (ip_event_)
    esp_event_handler_instance_unregister(IP_EVENT, IP_EVENT_ETH_GOT_IP,
                                          ip_event_);
  eth_event_ = ip_event_ = nullptr;
  if (eth_) {
    (void)iot_eth_stop(eth_);
    if (glue_) {
      (void)iot_eth_del_netif_glue(glue_);
      glue_ = nullptr;
    }
    // 原生 RNDIS deinit 同时释放 driver；不能在这之后再 free(driver)。
    ESP_ERROR_CHECK(iot_eth_uninstall(eth_));
    eth_ = nullptr;
    driver_ = nullptr;
  } else {
    // install 失败已释放其 mediator，但 driver 的 init 已自行清理内部资源。
    std::free(driver_);
    driver_ = nullptr;
  }
  if (cdc_installed_) {
    ESP_ERROR_CHECK(usbh_cdc_driver_uninstall());
    cdc_installed_ = false;
  }
  if (netif_) {
    esp_netif_destroy(netif_);
    netif_ = nullptr;
  }
  if (events_) {
    vEventGroupDelete(events_);
    events_ = nullptr;
  }
  started_ = false;
}

bool RndisNetwork::Start() {
  base_ui::message(Board::GetInstance(), i18n_text("Mobile network"),
                   i18n_text("Connecting..."), "", "", "", false, true);
  if (!started_ && !Initialize()) {
    ESP_LOGE(kTag, "RNDIS initialization failed; retry from network settings");
    Cleanup();
    return false;
  }
  // 有限等待使拔掉网卡时仍可回菜单；重试不会叠加 USB 任务/接口。
  (void)xEventGroupWaitBits(events_, kIpReady, pdFALSE, pdFALSE,
                            pdMS_TO_TICKS(30000));
  if (!Connected())
    return false;
  // 网络栈不会跨重启存活；App 按本板原生 RNDIS 驱动重新枚举并获取 DHCP。
  return network_handoff_publish("rndis", "", "", "");
}
