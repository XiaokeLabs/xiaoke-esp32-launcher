#pragma once
#include "manifest_parser.h"
#include <atomic>
#include "InstallTask.hpp"
class AppManager;
struct CardIcon;
namespace title_glyphs { struct Request; struct Reply; }

bool http_fetch_manifest(const char *url, ManifestIndex *out,
                         const char *body = nullptr);
bool http_search_manifest(const char *filter, unsigned page, uint64_t epoch,
                          ManifestIndex *out, unsigned page_size = 5);
bool http_fetch_title_glyphs(const title_glyphs::Request &request, title_glyphs::Reply &reply);
// 仅设备接口明确返回 401 时为真；网络/TLS/服务端错误不撤销本机凭据。
bool http_manifest_account_required();
bool http_check_ota(ManifestApp *ota, const InstallTask *task = nullptr);
bool http_manifest_catalog_changed();
const char *market_index_url();
const char *http_ui_theme();
const char *http_base_code();
bool http_refresh_artifact(ManifestApp *artifact, CardIcon *icon = nullptr,
                           const InstallTask *task = nullptr);
uint8_t http_wifi_share_notice(const ManifestNVS &rule);
/*
 * 从一个 Launcher 合并镜像 URL 按 Range 安装 app 和 data。安装失败时不切换
 * OTA 指针；若动态分区表已经写入失败，界面提示使用 Web Serial full.bin。
 * app_committed 表示本次固件已写入安装注册表，可与 restart 同时为真。
 */
using InstallProgress = void (*)(const char *stage, unsigned percent,
                                 void *context);
constexpr char kInstallReplaceRequired[] = "The old version may be lost if the update fails";
constexpr char kInstallDownloadFailed[] = "Download failed. Retry";
constexpr char kInstallVerificationFailed[] = "Package verification failed";
constexpr char kInstallChecksumMismatch[] = "Package checksum mismatch";
bool http_install_artifact(const ManifestApp &app, AppManager *manager, bool &restart,
                           InstallProgress progress = nullptr,
                           void *context = nullptr,
                           const std::atomic<bool> *cancel = nullptr,
                           bool replace = false, const InstallTask *task = nullptr,
                           bool *app_committed = nullptr, const CardIcon *install_icon = nullptr);
using LocalInstallRead = bool (*)(uint32_t offset, uint8_t *data, size_t size, void *context);
bool local_install_artifact(const ManifestApp &app, AppManager *manager, LocalInstallRead read,
                            InstallProgress progress, void *context, const CardIcon *icon = nullptr, bool replace = false);
const char *http_install_error();
// Called between flash operations, including during the scan (-1). Erase
// progress can repeat and is capped at 99 until the table and journal commit.
// On success the caller must restart before using the new table.
using RemovalProgress = void (*)(int percent, void *context);
bool http_uninstall_artifact(const char *app_id, AppManager *manager,
                             RemovalProgress progress = nullptr, void *context = nullptr);
bool http_cancel_install(AppManager *manager, bool *completed = nullptr);
// Park recoverable requests or roll back the matching transaction. The returned
// code is also used by the device web page.
const char *http_handle_failed_install(const ManifestApp &app, AppManager *manager, const InstallTask *task,
                                       const char *error);
struct InstalledAppRecord;
bool http_reconcile_installed_tail(AppManager *manager, const InstalledAppRecord &record, const ManifestApp &app);
// Resume local cleanup before starting the network worker.
void http_recover_committed_install(AppManager *manager);
// Called before the UI starts, only after the new factory has been verified.
bool http_finish_core_update(AppManager *manager);
