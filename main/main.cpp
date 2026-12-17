#include "AppManager.hpp"
#include "BootScratch.hpp"
#include "CoreUpdate.hpp"
#include "NvsRecovery.hpp"
#include "board.h"
#include "config.h"
#include "http_client.h"
#include "i18n_strings.h"
#include "list_renderer.hpp"
#include "manager_ui.h"

#include "esp_err.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"
#include <cstdio>
#include <cstring>

#ifndef I18N_DEFAULT_LANG
#define I18N_DEFAULT_LANG "en"
#endif

static const char *TAG = "main";

static bool init_nvs() {
  esp_err_t err = nvs_flash_init();
  // NVS 还保存动态池注册表和网络交接。初始化异常时不能静默擦除，
  // 否则安装物会失去归属、私有市场凭据也会丢失；交由全量恢复入口处理。
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "nvs_flash_init failed: %s", esp_err_to_name(err));
    return false;
  }
  if (!finish_interrupted_nvs_purge())
    ESP_LOGW(TAG, "NVS purge incomplete, will recheck on next boot");
  return true;
}

static void save_app_language(const char *language) {
  nvs_handle_t handle;
  esp_err_t result = nvs_open("xiaoke_ui", NVS_READWRITE_PURGE, &handle);
  if (result == ESP_OK) {
    char previous[16]{};
    size_t size = sizeof(previous);
    if (nvs_get_str(handle, "language", previous, &size) != ESP_OK ||
        std::strcmp(previous, language) != 0) {
      result = nvs_set_str(handle, "language", language);
      if (result == ESP_OK)
        result = nvs_commit(handle);
    }
    nvs_close(handle);
  }
  if (result != ESP_OK)
    ESP_LOGW(TAG, "App language setting unavailable: %s", esp_err_to_name(result));
}

static void save_app_theme(const char *theme) {
  nvs_handle_t handle;
  esp_err_t result = nvs_open("xiaoke_ui", NVS_READWRITE_PURGE, &handle);
  if (result == ESP_OK) {
    char previous[16]{};
    size_t size = sizeof(previous);
    if (nvs_get_str(handle, "theme", previous, &size) != ESP_OK ||
        std::strcmp(previous, theme) != 0) {
      result = nvs_set_str(handle, "theme", theme);
      if (result == ESP_OK)
        result = nvs_commit(handle);
    }
    nvs_close(handle);
  }
  if (result != ESP_OK)
    ESP_LOGW(TAG, "App theme setting unavailable: %s", esp_err_to_name(result));
}

extern "C" void app_main(void) {
  ESP_LOGI(TAG, "xiaoke-esp32-launcher starting");

  const bool nvs_ready = init_nvs();

  bool core_ready = true;
  if (nvs_ready) {
    const auto action = core_update_resume(nullptr);
    if (action == CoreUpdateAction::Restart) {
      esp_restart();
      return;
    }
    core_ready = action != CoreUpdateAction::Failed;
    if (action == CoreUpdateAction::Reclaim) {
      AppManager cleanup_manager;
      core_ready = http_finish_core_update(&cleanup_manager);
    }
    if (action == CoreUpdateAction::Reclaim && core_ready) {
      esp_restart();
      return;
    }
  }

  Board::GetInstance().Initialize();
  i18n_set_lang(I18N_DEFAULT_LANG);
  if (nvs_ready && core_ready) {
    if (!native_boot::clear_retired())
      ESP_LOGW(TAG, "Boot snapshot retained, will recheck on next boot");
    save_app_language(i18n_current_lang());
    save_app_theme(http_ui_theme());
  }
  ESP_LOGI(TAG, "ui lang=%s (backup=%s)", i18n_current_lang(),
           I18N_BACKUP_LANG);

  Board::GetInstance().DisplayInit();

  if (!nvs_ready || !core_ready) {
    // 保留恢复提示而非反复重启；ROM 下载模式始终由用户通过 USB 进入。
    base_ui::reset_text_pages();
    for (;;) {
      base_ui::message(Board::GetInstance(), i18n_text("RECOVERY"),
                       core_ready ? i18n_text("Storage unavailable")
                                  : i18n_text("Core update paused"),
                       "xiaoke.click",
                       i18n_text("Restart to retry / USB recovery"),
                       i18n_text("Keep the staging image"), false, false, true,
                       core_ready ? base_ui::StatusTone::Failure : base_ui::StatusTone::Warning);
      for (int tick = 0; tick < 100; ++tick) {
        vTaskDelay(pdMS_TO_TICKS(20));
        base_ui::animate_footer(Board::GetInstance());
      }
    }
  }

  base_ui::message(Board::GetInstance(), i18n_text("XIAOKE"),
                   i18n_text("Starting Base..."), "", "", "", false, true);

  // Ordinary boot keeps the existing display-before-manager allocation
  // order. Only a pending Core update runs before peripheral/UI startup.
  AppManager mgr;
  const esp_partition_t *running = esp_ota_get_running_partition();
  ESP_LOGI(TAG, "running partition: %s subtype=%d",
           running ? running->label : "?", running ? running->subtype : -1);

  // ManagerUI 内含完整清单，也放到静态区，避免大对象压满 app_main 栈。
  static ManagerUI ui(&mgr);
  ui.run();
}
