// Test builds only: USB serial invokes the existing UI actions. No credential
// dump, storage-write shortcut or network listener is exposed here.
#include "esp_app_desc.h"
#include "esp_ota_ops.h"
#include "esp_random.h"
#include "esp_system.h"
#include "HubClock.hpp"
#include "base_display.h"
#include "i18n_strings.h"
#include "list_renderer.hpp"
#include "manager_ui.h"
#include <algorithm>
#include <cJSON.h>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <unistd.h>

#if defined(XIAOKE_LAB_NATIVE_USB) && defined(CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG)
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#endif

#ifdef CONFIG_BOARD_TYPE_XIAOKE_BREAD_ST7735_3KEY
#include "board_config.h"
#include "driver/gpio.h"
#include "esp_timer.h"

bool set_lab_st7735_scan_timing(bool faster);

namespace {
gpio_num_t test_direction_pin = GPIO_NUM_NC;
int64_t test_direction_release = 0;

bool start_direction_pulse(int key, int hold_ms) {
  const auto pin = static_cast<gpio_num_t>(key == 0 ? BOARD_BTN_UP_GPIO : BOARD_BTN_DOWN_GPIO);
  if (test_direction_pin != GPIO_NUM_NC || !gpio_get_level(pin) ||
      gpio_set_level(pin, 0) != ESP_OK || gpio_set_direction(pin, GPIO_MODE_INPUT_OUTPUT_OD) != ESP_OK)
    return false;
  test_direction_pin = pin;
  test_direction_release = esp_timer_get_time() + hold_ms * 1000;
  return true;
}
}
#endif

bool ManagerUI::lab_begin_transfer_frame(int header_end, int footer_start) {
  if (scroll_ != 0)
    return false;
  char expected[96];
  bool sample = !strcmp(status_, i18n_text("Downloading / verifying"));
  for (const char *stage : {"Verify package", "Install app"}) {
    snprintf(expected, sizeof(expected), "%s 100%%", i18n_text(stage));
    sample |= !strcmp(status_, expected);
  }
  if (sample)
    base_display_lab_begin_frame(header_end, footer_start);
  return sample;
}
void ManagerUI::lab_finish_transfer_frame() {
  uint32_t hashes[3]{};
  if (base_display_lab_finish_frame(hashes))
    printf("XKLAB_TRANSFER %08x %08x %08x %s\n",
           unsigned(hashes[0]), unsigned(hashes[1]), unsigned(hashes[2]), status_);
}

void ManagerUI::lab_poll() {
  static const uint32_t boot_session = esp_random();
#ifdef CONFIG_BOARD_TYPE_XIAOKE_BREAD_ST7735_3KEY
  if (test_direction_pin != GPIO_NUM_NC && esp_timer_get_time() >= test_direction_release) {
    if (gpio_set_direction(test_direction_pin, GPIO_MODE_INPUT) == ESP_OK)
      test_direction_pin = GPIO_NUM_NC;
  }
#endif
  static bool initialized = false;
  static char line[512]{};
  static size_t used = 0;
  static bool overflow = false;
  if (!initialized) {
#if defined(XIAOKE_LAB_NATIVE_USB) && defined(CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG)
    if (!usb_serial_jtag_is_driver_installed()) {
      usb_serial_jtag_driver_config_t config = {
          .tx_buffer_size = 1024, .rx_buffer_size = 1024};
      ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&config));
    }
    usb_serial_jtag_vfs_use_driver();
#endif
    int flags = fcntl(STDIN_FILENO, F_GETFL, 0);
    if (flags >= 0)
      fcntl(STDIN_FILENO, F_SETFL, flags | O_NONBLOCK);
    initialized = true;
  }
  char ch;
  for (int consumed = 0; consumed < 512 && read(STDIN_FILENO, &ch, 1) == 1;
       ++consumed) {
    if (ch == '\r')
      continue;
    if (ch != '\n') {
      if (used + 1 < sizeof(line) && !overflow)
        line[used++] = ch;
      else
        overflow = true;
      continue;
    }
    line[used] = 0;
    cJSON *request = overflow ? nullptr : cJSON_Parse(line);
    used = 0;
    overflow = false;
    if (!request)
      continue;
    auto *cmd = cJSON_GetObjectItemCaseSensitive(request, "cmd");
    auto *number = cJSON_GetObjectItemCaseSensitive(request, "index");
    auto *rid = cJSON_GetObjectItemCaseSensitive(request, "request_id");
    const char *command = cJSON_IsString(cmd) ? cmd->valuestring : "";
    bool valid = true;
    if (!strcmp(command, "state")) {
    } else if (!strcmp(command, "up"))
      move(-1);
    else if (!strcmp(command, "down"))
      move(1);
    else if (!strcmp(command, "select") && cJSON_IsNumber(number) &&
             number->valuedouble == number->valueint && number->valueint >= 0 &&
             number->valueint < item_count())
      selected_ = number->valueint;
    else if (!strcmp(command, "ok"))
      choose();
    else if (!strcmp(command, "back"))
      back();
    else if (!strcmp(command, "pair"))
      pair_account();
    else if (!strcmp(command, "test_unset_clock")) {
      const timeval unset{};
      valid = settimeofday(&unset, nullptr) == 0;
      if (valid)
        hub_clock::synchronized = false;
#ifdef CONFIG_BOARD_TYPE_XIAOKE_BREAD_ST7735_3KEY
    } else if (!strcmp(command, "test_direction_gpio")) {
      const auto *hold = cJSON_GetObjectItemCaseSensitive(request, "hold_ms");
      valid = cJSON_IsNumber(number) && (number->valuedouble == 0 || number->valuedouble == 1) &&
              cJSON_IsNumber(hold) && (hold->valuedouble == 350 || hold->valuedouble == 1000) &&
              start_direction_pulse(number->valueint, hold->valueint);
    } else if (!strcmp(command, "test_panel_scan")) {
      valid = cJSON_IsNumber(number) && (number->valuedouble == 0 || number->valuedouble == 1) &&
              set_lab_st7735_scan_timing(number->valueint == 1);
#endif
    } else if (!strcmp(command, "refresh"))
      refresh_list();
    else if (!strcmp(command, "page_up"))
      switch_page(-1);
    else if (!strcmp(command, "page_down"))
      switch_page(1);
    else if (!strcmp(command, "voice_toggle") || !strcmp(command, "ptt_start"))
      voice_edge(voice_input::Edge::Begin);
    else if (!strcmp(command, "ptt_stop"))
      voice_edge(voice_input::Edge::End);
    else if (!strcmp(command, "favorite") && screen_ == Screen::App) {
      publish_context();
      valid = VoiceClient::Instance().Favorite(detail_.id, !detail_.favorited);
    } else if (!strcmp(command, "cancel"))
      voice_edge(voice_input::Edge::Cancel);
    else
      valid = false;
    if (valid && strcmp(command, "state")) {
      base_ui::reset_text_pages();
      redraw();
    }
    static const char *names[] = {"store",    "installed", "info",
                                  "app",      "remove",    "replace", "registration",
                                  "transfer"};
    static_assert(sizeof(names) / sizeof(names[0]) ==
                  static_cast<size_t>(Screen::Transfer) + 1);
    cJSON *reply = cJSON_CreateObject();
    if (!reply) {
      cJSON_Delete(request);
      continue;
    }
    cJSON_AddNumberToObject(reply, "request_id",
                            cJSON_IsNumber(rid) ? rid->valueint : 0);
    cJSON_AddBoolToObject(reply, "ok", valid);
    if (worker_task_)
      cJSON_AddNumberToObject(reply, "worker_stack_high_water_mark",
                              uxTaskGetStackHighWaterMark(worker_task_));
    if (worker_mutex_) {
      static constexpr const char* jobs[] = {"none", "network", "register", "watch",
                                             "catalog", "favorite", "install", "lan-install", "cancel", "remove"};
      static_assert(std::size(jobs) == static_cast<size_t>(Job::Remove) + 1);
      xSemaphoreTake(worker_mutex_, portMAX_DELAY);
      const auto active = active_, queued = queued_, finished = finished_;
      xSemaphoreGive(worker_mutex_);
      cJSON_AddStringToObject(reply, "job_active", jobs[static_cast<size_t>(active)]);
      cJSON_AddStringToObject(reply, "job_queued", jobs[static_cast<size_t>(queued)]);
      cJSON_AddStringToObject(reply, "job_finished", jobs[static_cast<size_t>(finished)]);
    }
    cJSON_AddStringToObject(reply, "screen", names[static_cast<int>(screen_)]);
    cJSON_AddStringToObject(reply, "language", i18n_current_lang());
    cJSON_AddStringToObject(reply, "version",
                            esp_app_get_description()->version);
    cJSON_AddNumberToObject(reply, "boot_session", boot_session);
    cJSON_AddBoolToObject(reply, "power_on_reset",
                          esp_reset_reason() == ESP_RST_POWERON);
    if (const auto *partition = esp_ota_get_running_partition())
      cJSON_AddNumberToObject(reply, "running_partition", partition->address);
    cJSON_AddBoolToObject(reply, "registered",
                          access_ == terminal::Access::Registered);
    cJSON_AddBoolToObject(reply, "reading", reading_);
    cJSON_AddNumberToObject(reply, "reading_offset", reading_offset_);
    cJSON_AddStringToObject(reply, "column", terminal::column_id(column_));
    cJSON_AddBoolToObject(reply, "voice_view", voice_view_);
    cJSON_AddNumberToObject(reply, "column_total",
                            screen_ == Screen::Installed ? installed_.count
                            : voice_view_                ? voice_.total
                                                         : index_.total);
    cJSON_AddNumberToObject(reply, "catalog_page", page_);
    cJSON_AddNumberToObject(reply, "result_page", voice_.page);
    cJSON_AddNumberToObject(reply, "view_generation", view_generation_);
    cJSON_AddNumberToObject(reply, "selected", selected_);
    const char *selected_store_id = screen_ == Screen::Store && selected_ >= 0 && selected_ < candidates()
        ? (voice_view_ ? voice_.entries[selected_].id : index_.apps[selected_].id) : nullptr;
    cJSON_AddBoolToObject(reply, "selected_app_installed",
                          selected_store_id && app_registry_find(installed_, selected_store_id));
    cJSON_AddNumberToObject(reply, "item_count", item_count());
    cJSON_AddStringToObject(reply, "status", status_);
    cJSON *inputs = cJSON_AddObjectToObject(reply, "inputs");
    cJSON_AddBoolToObject(inputs, "up",
                          Board::GetInstance().ButtonRead(BoardButton::Up));
    cJSON_AddBoolToObject(inputs, "down",
                          Board::GetInstance().ButtonRead(BoardButton::Down));
    cJSON_AddBoolToObject(inputs, "back",
                          Board::GetInstance().ButtonRead(BoardButton::Back));
    cJSON_AddBoolToObject(reply, "network",
                          Board::GetInstance().NetworkConnected());
    cJSON_AddNumberToObject(reply, "clock_sync", lab_clock_sync_.load());
    cJSON_AddBoolToObject(reply, "hub_clock_sync", hub_clock::synchronized.load());
    cJSON_AddNumberToObject(reply, "utc_epoch", std::time(nullptr));
    cJSON *items = cJSON_AddArrayToObject(reply, "items");
    for (int i = std::max(0, selected_ - 4);
         i < std::min(item_count(), selected_ + 12); ++i) {
      char title[160]{}, subtitle[256]{};
      item_text(i, title, sizeof(title), subtitle, sizeof(subtitle));
      cJSON *item = cJSON_CreateObject();
      if (!item)
        break;
      cJSON_AddNumberToObject(item, "index", i);
      cJSON_AddStringToObject(item, "title", title);
      cJSON_AddStringToObject(item, "subtitle", subtitle);
      cJSON_AddItemToArray(items, item);
    }
    if (screen_ == Screen::Registration && pair_code_[0])
      cJSON_AddStringToObject(reply, "pair_code", pair_code_);
    if (true) {
      VoiceSnapshot v;
      VoiceClient::Instance().Snapshot(v);
      cJSON_AddStringToObject(reply, "voice_status", v.status);
      cJSON_AddStringToObject(reply, "voice_text", v.text);
      cJSON_AddStringToObject(reply, "last_asr", v.last_asr);
      cJSON_AddNumberToObject(reply, "recorded_samples", v.recorded_samples);
      cJSON_AddNumberToObject(reply, "played_samples", v.played_samples);
      cJSON_AddNumberToObject(reply, "capture_peak", v.capture_peak);
      cJSON_AddNumberToObject(reply, "clipped_samples", v.clipped_samples);
      cJSON_AddBoolToObject(reply, "conversing",
                            VoiceClient::Instance().Conversing());
      cJSON_AddBoolToObject(reply, "reading", reading_);
      cJSON_AddBoolToObject(reply, "voice_ready", v.ready);
      cJSON_AddBoolToObject(reply, "listening", v.listening);
      cJSON_AddNumberToObject(reply, "revision", v.revision);
    }
    char *json = cJSON_PrintUnformatted(reply);
    if (json) {
      printf("\nXKLAB %s\n", json);
      fflush(stdout);
      cJSON_free(json);
    }
    cJSON_Delete(reply);
    cJSON_Delete(request);
  }
}
