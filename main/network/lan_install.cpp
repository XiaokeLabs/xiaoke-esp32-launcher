#include "lan_install.h"

#include "AppManager.hpp"
#include "AppRegistry.hpp"
#include "PartitionImageDigest.hpp"
#include "board.h"
#include "config.h"
#include "http_client.h"
#include "wifi_manager.h"
#include "esp_attr.h"
#include "esp_flash.h"
#include "esp_http_server.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "lwip/sockets.h"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <new>
#include <strings.h>

extern const char index_start[] asm("_binary_index_html_gz_start");
extern const char index_end[] asm("_binary_index_html_gz_end");
extern const char style_start[] asm("_binary_style_css_gz_start");
extern const char style_end[] asm("_binary_style_css_gz_end");
extern const char script_start[] asm("_binary_install_js_gz_start");
extern const char script_end[] asm("_binary_install_js_gz_end");

namespace {
constexpr size_t kManifestLimit = 16 * 1024;
constexpr size_t kChunkLimit = 4096;
constexpr int64_t kIdleTimeout = 20 * 1000 * 1000;
constexpr uint32_t kLoginLife = 30 * 60;
constexpr uint32_t kResumeWindow = 90;
constexpr uint32_t kPinCount = 1000000;
constexpr EventBits_t kChunkReady = 1, kRebootSeen = 2;

enum class Phase { Idle, Queued, Verifying, Preparing, WritingApp, WritingData,
                   Read, Restart, Done, DoneRestart, Failed };

enum class ReplaceDecision { None, Confirm, Cancel };

struct Transfer {
    Phase phase = Phase::Idle;
    Phase active_stage = Phase::Idle;
    char token[33]{};
    const char *error = nullptr;
    uint8_t *destination = nullptr;
    uint32_t offset = 0;
    uint32_t sequence = 0;
    size_t length = 0;
    unsigned percent = 0;
    bool interrupted = false;
    bool display_only = false;
    ReplaceDecision decision = ReplaceDecision::None;
    int64_t queued_at = 0;
};
struct RebootLogin {
    uint32_t address;
    char token[33];
};
Transfer transfer;
ManifestApp upload_manifest{};
#if XIAOKE_CARD_ARTWORK
CardIcon upload_icon;
#endif
std::mutex transfer_mutex;
StaticEventGroup_t event_buffer;
EventGroupHandle_t events = nullptr;
std::atomic<uint32_t> sta_address{0}, sta_mask{0};
httpd_handle_t server = nullptr;
// The UI task owns the display buffers. The HTTP task changes the PIN under the mutex.
char address_text[16]{}, access_code[7]{};
uint32_t pin_number = kPinCount, display_pin = kPinCount;
uint32_t login_until = 0, next_attempt = 0;
#if CONFIG_SOC_RTC_FAST_MEM_SUPPORTED || CONFIG_SOC_RTC_SLOW_MEM_SUPPORTED
RTC_NOINIT_ATTR
#else
__NOINIT_ATTR
#endif
RebootLogin reboot_login;
char (&web_token)[33] = reboot_login.token;
int64_t retry_at = 0, next_sync = 0;
bool running = false;

bool terminal(Phase state) {
    return state == Phase::Idle || state == Phase::Done || state == Phase::Failed;
}

void format_pin(char (&output)[7]) {
    snprintf(output, sizeof(output), "%06lu", static_cast<unsigned long>(pin_number));
}

void rotate_pin() {
    const uint32_t next = esp_random() % (kPinCount - (pin_number < kPinCount));
    pin_number = next + (next >= pin_number);
}

bool sync_pin() {
    std::lock_guard<std::mutex> lock(transfer_mutex);
    if (!access_code[0]) rotate_pin();
    if (display_pin == pin_number) return false;
    display_pin = pin_number;
    format_pin(access_code);
    return true;
}

void restore_login(uint32_t now, uint32_t address) {
    if (now < kResumeWindow && reboot_login.address == address && esp_reset_reason() == ESP_RST_SW)
        login_until = kResumeWindow;
    else
        web_token[0] = 0;
    reboot_login.address = 0;
}

bool match_host(httpd_req_t *req, bool post) {
    char host[32], ip[16];
    const esp_ip4_addr_t local{sta_address.load()};
    if (!local.addr ||
        httpd_req_get_hdr_value_str(req, "Host", host, sizeof(host)) != ESP_OK) return false;
    snprintf(ip, sizeof(ip), IPSTR, IP2STR(&local));
    if (strcmp(host, ip)) return false;
    if (!post) return true;
    char origin[32], expected[32];
    snprintf(expected, sizeof(expected), "http://%s", ip);
    return httpd_req_get_hdr_value_str(req, "Origin", origin, sizeof(origin)) == ESP_OK &&
           !strcmp(origin, expected);
}

esp_err_t reply(httpd_req_t *req, const char *status, const char *body,
                const char *type = "application/json", size_t length = 0) {
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, type);
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "X-Content-Type-Options", "nosniff");
    httpd_resp_set_hdr(req, "Content-Security-Policy",
        "default-src 'none'; script-src 'self'; style-src 'self'; connect-src 'self'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'");
    return httpd_resp_send(req, body, length ? length : strlen(body));
}

esp_err_t problem(httpd_req_t *req, const char *status, const char *error) {
    char body[96];
    snprintf(body, sizeof(body), "{\"error\":\"%s\"}", error);
    return reply(req, status, body);
}

bool receive(httpd_req_t *req, uint8_t *buffer) {
    const int64_t deadline = esp_timer_get_time() + 6 * 1000 * 1000;
    for (size_t read = 0; read < req->content_len;) {
        const int n = httpd_req_recv(req, reinterpret_cast<char *>(buffer + read), req->content_len - read);
        if (n <= 0 || esp_timer_get_time() >= deadline) return false;
        read += n;
    }
    return true;
}

bool authorized(httpd_req_t *req, const char *credential) {
    char token[33];
    return credential[0] &&
           httpd_req_get_hdr_value_str(req, "X-Xiaoke-Session", token, sizeof(token)) == ESP_OK &&
           !strcmp(token, credential);
}

esp_err_t page(httpd_req_t *req) {
    if (!match_host(req, false)) return problem(req, "403 Forbidden", "origin");
    httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
    if (!strcmp(req->uri, "/style.css"))
        return reply(req, "200 OK", style_start, "text/css; charset=utf-8", style_end - style_start);
    if (!strcmp(req->uri, "/install.js"))
        return reply(req, "200 OK", script_start, "text/javascript; charset=utf-8", script_end - script_start);
    return reply(req, "200 OK", index_start, "text/html; charset=utf-8", index_end - index_start);
}

esp_err_t login(httpd_req_t *req) {
    if (!match_host(req, true)) return problem(req, "403 Forbidden", "origin");
    char pin[7];
    const bool submitted = httpd_req_get_hdr_value_str(req, "X-Xiaoke-PIN", pin, sizeof(pin)) == ESP_OK;
    const uint32_t now = esp_timer_get_time() / 1000000;
    char body[56]{};
    bool limited;
    {
        std::lock_guard<std::mutex> lock(transfer_mutex);
        char expected[7];
        format_pin(expected);
        limited = now < next_attempt;
        const bool valid = sta_address && pin_number < kPinCount && submitted &&
                           !strcmp(pin, expected) && req->content_len == 0;
        rotate_pin();
        if (!limited && valid) {
            uint32_t words[4];
            esp_fill_random(words, sizeof(words));
            for (size_t i = 0; i < 4; ++i)
                snprintf(web_token + i * 8, 9, "%08lx", static_cast<unsigned long>(words[i]));
            login_until = now + kLoginLife;
            snprintf(body, sizeof(body), "{\"session\":\"%s\"}", web_token);
        } else if (!limited) {
            next_attempt = now + 2;
        }
    }
    if (limited) return problem(req, "429 Too Many Requests", "rate");
    if (!body[0]) return problem(req, "403 Forbidden", "pin");
    return reply(req, "200 OK", body);
}

esp_err_t start(httpd_req_t *req) {
    const uint32_t address = sta_address.load();
    if (!match_host(req, true)) return problem(req, "403 Forbidden", "origin");
    {
        std::unique_lock<std::mutex> lock(transfer_mutex);
        const uint32_t seconds = esp_timer_get_time() / 1000000;
        if (!address || sta_address != address || seconds >= login_until || !authorized(req, web_token)) {
            lock.unlock();
            return problem(req, "401 Unauthorized", "session");
        }
    }
    const bool display_only = !strcmp(req->uri, "/install/display");
    ReplaceDecision decision = ReplaceDecision::None;
    if (httpd_req_get_hdr_value_len(req, "X-Xiaoke-Decision")) {
        char value[8];
        if (display_only || httpd_req_get_hdr_value_str(req, "X-Xiaoke-Decision", value, sizeof(value)) != ESP_OK)
            return problem(req, "400 Bad Request", "pending");
        if (!strcmp(value, "replace")) decision = ReplaceDecision::Confirm;
        else if (!strcmp(value, "cancel")) decision = ReplaceDecision::Cancel;
        else return problem(req, "400 Bad Request", "pending");
    }
    if (req->content_len == 0 || req->content_len > kManifestLimit)
        return problem(req, "413 Payload Too Large", "manifest");
    auto raw = std::unique_ptr<uint8_t[]>(new (std::nothrow) uint8_t[req->content_len + 1]);
    if (!raw) return problem(req, "503 Service Unavailable", "storage");
    if (!receive(req, raw.get()) || memchr(raw.get(), 0, req->content_len))
        return problem(req, "400 Bad Request", "transfer");
    raw[req->content_len] = 0;
    uint32_t flash_size = 0;
    if (esp_flash_get_size(nullptr, &flash_size) != ESP_OK)
        return problem(req, "503 Service Unavailable", "storage");

    {
        std::unique_lock<std::mutex> lock(transfer_mutex);
        // The request body may take several seconds to arrive. Keep it tied
        // to the address and session that authorized the original request.
        if (sta_address != address || esp_timer_get_time() / 1000000 >= login_until || !authorized(req, web_token)) {
            lock.unlock();
            return problem(req, "401 Unauthorized", "session");
        }
        if (running || !terminal(transfer.phase)) {
            lock.unlock();
            return problem(req, "409 Conflict", "busy");
        }
        const auto *json = reinterpret_cast<const char *>(raw.get());
        const auto *board = Board::GetInstance().name();
#if XIAOKE_CARD_ARTWORK
        CardIcon icon;
        const bool parsed = manifest_parse_local_app(json, flash_size, board, CONFIG_IDF_TARGET,
                                                     XIAOKE_LAYOUT_ID, &upload_manifest, icon, device_card_icon_side(), display_only);
#else
        const bool parsed = manifest_parse_local_app(json, flash_size, board, CONFIG_IDF_TARGET,
                                                     XIAOKE_LAYOUT_ID, &upload_manifest);
#endif
        if (!parsed) {
            lock.unlock();
            return problem(req, "400 Bad Request", "manifest");
        }
        const int64_t now = esp_timer_get_time();
        const uint32_t seconds = now / 1000000;
        if (sta_address != address || seconds >= login_until) {
            lock.unlock();
            return problem(req, "401 Unauthorized", "session");
        }
        transfer = Transfer{};
        transfer.display_only = display_only;
        transfer.decision = decision;
#if XIAOKE_CARD_ARTWORK
        upload_icon = std::move(icon);
#endif
        xEventGroupClearBits(events, kRebootSeen);
        memcpy(transfer.token, web_token, sizeof(transfer.token));
        login_until = seconds + kLoginLife;
        transfer.queued_at = now;
        transfer.phase = Phase::Queued;
    }
    return reply(req, "202 Accepted", "{}");
}

esp_err_t state(httpd_req_t *req) {
    if (!match_host(req, false)) return problem(req, "403 Forbidden", "origin");
    char body[192]{};
    bool rebooting = false;
    {
        std::lock_guard<std::mutex> lock(transfer_mutex);
        if (authorized(req, transfer.token)) {
            const auto phase = transfer.phase;
            const auto visible_phase = phase == Phase::DoneRestart ? Phase::Done : phase;
            snprintf(body, sizeof(body),
                "{\"phase\":%u,\"stage\":%u,\"percent\":%u,\"offset\":%lu,\"length\":%u,\"chunk\":%lu,\"error\":\"%s\"}",
                unsigned(visible_phase), unsigned(transfer.active_stage), transfer.percent,
                static_cast<unsigned long>(transfer.offset), static_cast<unsigned>(transfer.length),
                static_cast<unsigned long>(transfer.sequence), transfer.error ? transfer.error : "");
            rebooting = phase == Phase::Restart || phase == Phase::DoneRestart;
        }
    }
    if (!body[0]) return problem(req, "401 Unauthorized", "session");
    const esp_err_t sent = reply(req, "200 OK", body);
    if (rebooting && sent == ESP_OK) xEventGroupSetBits(events, kRebootSeen);
    return sent;
}

esp_err_t chunk(httpd_req_t *req) {
    if (!match_host(req, true)) return problem(req, "403 Forbidden", "origin");
    if (!req->content_len || req->content_len > kChunkLimit)
        return problem(req, "413 Payload Too Large", "range");
    char sequence[16], expected[16];
    if (httpd_req_get_hdr_value_str(req, "X-Xiaoke-Chunk", sequence, sizeof(sequence)) != ESP_OK)
        return problem(req, "400 Bad Request", "range");
    auto bytes = std::unique_ptr<uint8_t[]>(new (std::nothrow) uint8_t[req->content_len]);
    if (!bytes) return problem(req, "503 Service Unavailable", "storage");
    if (!receive(req, bytes.get())) return problem(req, "400 Bad Request", "transfer");
    bool access = false, matched = false;
    {
        std::lock_guard<std::mutex> lock(transfer_mutex);
        access = authorized(req, transfer.token);
        snprintf(expected, sizeof(expected), "%lu", static_cast<unsigned long>(transfer.sequence));
        matched = access && transfer.phase == Phase::Read && transfer.destination &&
                  transfer.length == req->content_len && !strcmp(sequence, expected);
        if (matched) {
            memcpy(transfer.destination, bytes.get(), req->content_len);
            transfer.destination = nullptr;
            transfer.length = 0;
            transfer.phase = transfer.active_stage;
            xEventGroupSetBits(events, kChunkReady);
        }
    }
    if (!access) return problem(req, "401 Unauthorized", "session");
    return matched ? reply(req, "200 OK", "{}") : problem(req, "409 Conflict", "range");
}

esp_err_t accept_lan(httpd_handle_t, int socket) {
    sockaddr_in local{}, peer{};
    socklen_t size = sizeof(local);
    if (getsockname(socket, reinterpret_cast<sockaddr *>(&local), &size) != 0 ||
        local.sin_family != AF_INET || local.sin_addr.s_addr != sta_address.load()) return ESP_FAIL;
    size = sizeof(peer);
    const uint32_t mask = sta_mask.load();
    if (!mask || getpeername(socket, reinterpret_cast<sockaddr *>(&peer), &size) != 0 ||
        peer.sin_family != AF_INET || ((peer.sin_addr.s_addr ^ local.sin_addr.s_addr) & mask)) return ESP_FAIL;
    return ESP_OK;
}

bool read_range(uint32_t offset, uint8_t *data, size_t length, void *) {
    std::unique_lock<std::mutex> lock(transfer_mutex);
    if (!sta_address || length > kChunkLimit) return false;
    xEventGroupClearBits(events, kChunkReady);
    ++transfer.sequence;
    transfer.offset = offset;
    transfer.length = length;
    transfer.destination = data;
    transfer.phase = Phase::Read;
    lock.unlock();
    xEventGroupWaitBits(events, kChunkReady, pdTRUE, pdFALSE, pdMS_TO_TICKS(20000));
    lock.lock();
    const bool received = transfer.destination == nullptr;
    transfer.destination = nullptr;
    transfer.length = 0;
    transfer.phase = transfer.active_stage;
    transfer.interrupted |= !received;
    return received;
}

struct ProgressObserver {
    InstallProgress notify;
    void *context;
};

void update_browser_progress(const char *stage, unsigned percent) {
    std::lock_guard<std::mutex> lock(transfer_mutex);
    Phase phase = Phase::Verifying;
    if (!strcmp(stage, "Prepare storage")) phase = Phase::Preparing;
    else if (!strcmp(stage, "Install app")) phase = Phase::WritingApp;
    else if (!strcmp(stage, "Install resources")) phase = Phase::WritingData;
    else if (!strcmp(stage, "Restart Core")) phase = Phase::Restart;
    else if (!strcmp(stage, "Installed / restart")) phase = Phase::DoneRestart;
    transfer.phase = transfer.active_stage = phase;
    transfer.percent = percent;
}

void progress(const char *stage, unsigned percent, void *context) {
    update_browser_progress(stage, percent);
    const auto &observer = *static_cast<const ProgressObserver *>(context);
    if (observer.notify) observer.notify(stage, percent, observer.context);
}

void finish(const char *error) {
    std::lock_guard<std::mutex> lock(transfer_mutex);
    transfer.error = error;
    transfer.phase = error ? Phase::Failed : Phase::Done;
    running = false;
}
} // namespace

void lan_install::stop() {
    sta_address = 0;
    sta_mask = 0;
    address_text[0] = 0;
    {
        std::lock_guard<std::mutex> lock(transfer_mutex);
        web_token[0] = access_code[0] = 0;
        display_pin = kPinCount;
        login_until = next_attempt = 0;
        transfer.token[0] = 0;
        if (transfer.phase == Phase::Queued) transfer = Transfer{};
#if XIAOKE_CARD_ARTWORK
        upload_icon = {};
#endif
        if (events) xEventGroupSetBits(events, kChunkReady | kRebootSeen);
    }
    if (server) {
        httpd_stop(server);
        server = nullptr;
    }
}

bool lan_install::sync() {
    const int64_t now = esp_timer_get_time();
    if (now < next_sync) return false;
    next_sync = now + 500000;
    esp_netif_ip_info_t info{};
    auto *netif = wifi_manager_is_connected() && !wifi_manager_portal_active()
        ? esp_netif_get_handle_from_ifkey("WIFI_STA_DEF") : nullptr;
    if (netif) esp_netif_get_ip_info(netif, &info);
    const uint32_t seconds = now / 1000000;
    if (info.ip.addr && server && info.ip.addr == sta_address && info.netmask.addr == sta_mask)
        return sync_pin();
    const bool changed_address = server != nullptr;
    if (server) stop();
    if (!info.ip.addr || !info.netmask.addr || now < retry_at) return changed_address;
    if (!events) events = xEventGroupCreateStatic(&event_buffer);
    restore_login(seconds, info.ip.addr);
    sync_pin();
    sta_address = info.ip.addr;
    sta_mask = info.netmask.addr;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 6144;
    config.max_uri_handlers = 8;
    config.max_open_sockets = 3;
    config.recv_wait_timeout = 2;
    config.send_wait_timeout = 2;
    config.lru_purge_enable = true;
    config.open_fn = accept_lan;
    if (httpd_start(&server, &config) == ESP_OK) {
        const auto route = [](const char *uri, httpd_method_t method, esp_err_t (*handler)(httpd_req_t *)) {
            httpd_uri_t result{};
            result.uri = uri;
            result.method = method;
            result.handler = handler;
            return result;
        };
        const httpd_uri_t routes[] = {
            route("/", HTTP_GET, page), route("/style.css", HTTP_GET, page),
            route("/install.js", HTTP_GET, page), route("/install/login", HTTP_POST, login),
            route("/install/start", HTTP_POST, start),
            route("/install/display", HTTP_POST, start),
            route("/install/state", HTTP_GET, state), route("/install/chunk", HTTP_POST, chunk),
        };
        bool ready = true;
        for (const auto &route : routes)
            if (httpd_register_uri_handler(server, &route) != ESP_OK) ready = false;
        if (ready) {
            snprintf(address_text, sizeof(address_text), IPSTR, IP2STR(&info.ip));
            return true;
        }
    }
    retry_at = now + 5000000;
    stop();
    return changed_address;
}

const char *lan_install::address() { return address_text; }
const char *lan_install::pin() { return address_text[0] ? access_code : ""; }

bool lan_install::queued() {
    std::lock_guard<std::mutex> lock(transfer_mutex);
    if (transfer.phase != Phase::Queued) return false;
    if (esp_timer_get_time() - transfer.queued_at > kIdleTimeout) {
        transfer.phase = Phase::Failed;
        transfer.error = "busy";
#if XIAOKE_CARD_ARTWORK
        upload_icon = {};
#endif
        return false;
    }
    return true;
}

bool lan_install::resume_window_open() {
    return esp_timer_get_time() / 1000000 < kResumeWindow;
}

bool lan_install::run(AppManager *manager, ManifestApp &app, InstallProgress notify, void *context,
                      bool &cancelled, const char *&error) {
    error = "App unavailable. Check installation";
    cancelled = false;
#if XIAOKE_CARD_ARTWORK
    CardIcon icon;
    const CardIcon *art = &icon;
#else
    const CardIcon *art = nullptr;
#endif
    bool display_only;
    ReplaceDecision decision;
    {
        std::lock_guard<std::mutex> lock(transfer_mutex);
        if (transfer.phase != Phase::Queued || !sta_address) return false;
        app = upload_manifest;
        display_only = transfer.display_only;
        decision = transfer.decision;
#if XIAOKE_CARD_ARTWORK
        icon = std::move(upload_icon);
#endif
        transfer.phase = transfer.active_stage = Phase::Verifying;
        running = true;
    }
    ManifestApp pending{};
    InstallTask task{};
    PendingLayout layout{};
    if (!manager->running_from_factory()) {
        finish("device");
        return false;
    }
    bool layout_absent, request_absent;
    const bool staged = manager->load_pending_layout(&layout, &layout_absent);
    const bool queued = manager->take_pending_install(&pending, &task, &request_absent);
    if ((!staged && !layout_absent) || (!queued && !request_absent)) {
        finish("storage");
        return false;
    }
    if ((queued && (!same_install_request(app, pending) || !same_install_owner(nullptr, task.user, task.device) || task.phase == InstallPhase::Cancelling)) ||
        (staged && (layout.version == PendingLayout::Removing || !same_install_owner(nullptr, layout.install_user, layout.install_device) ||
                    !same_install_release(app, layout.app_id, layout.release_version, layout.artifact_sha256)))) {
        finish("pending");
        return false;
    }
    if (display_only) {
        // The exact installed raw BIN may accept metadata outside an install transaction.
        if (queued || staged ||
            app.app_source_offset || app.size != app.app_image_size || strcasecmp(app.sha256, app.app_sha256)) {
            finish("pending");
            return false;
        }
        auto registry = std::unique_ptr<AppRegistry>(new (std::nothrow) AppRegistry{});
        const auto *record = registry && app_registry_load(registry.get()) ? app_registry_find(*registry, app.id) : nullptr;
        const auto *part = record ? manager->find_app_partition(record->label) : nullptr;
        char digest[65]{};
        if (!part || strcmp(record->version, app.version) || part->address != record->address ||
            part->size != record->size || part->subtype != record->subtype ||
            !partition_image_digest(part, app.app_image_size, digest) || strcasecmp(digest, app.app_sha256)) {
            finish("checksum");
            return false;
        }
        // A locally installed or retired release need not be in the online
        // catalog. Its original manifest can prove ownership without reinstalling.
        if (!http_reconcile_installed_tail(manager, *record, app)) {
            finish("storage");
            return false;
        }
        const bool has_display = app.description[0] || app.publisher[0] ||
                                 (art && art->state != CardIcon::Unspecified);
        const bool saved = !has_display ||
            app_registry_save_display(*record, app.description, app.publisher, art, app.app_image_size);
        finish(saved ? nullptr : "storage");
        return saved;
    }
    if (decision != ReplaceDecision::None) {
        // Only a matching paused local request can authorize reuse of the old slot.
        if (!queued || staged || task.phase != InstallPhase::Replace) {
            finish("pending");
            return false;
        }
        if (decision == ReplaceDecision::Cancel) {
            cancelled = manager->set_install_phase(InstallPhase::Cancelling) && http_cancel_install(manager);
            error = cancelled ? "Installation cancelled" : "Cannot cancel. Retry later";
            finish(cancelled ? "cancelled" : "storage");
            return cancelled;
        }
        task.replace = true;
    } else if (queued && task.phase == InstallPhase::Replace) {
        error = kInstallReplaceRequired;
        finish("replace");
        return false;
    }
    task.phase = InstallPhase::Waiting;
    if (!manager->queue_install(app, task)) {
        finish("storage");
        return false;
    }
    if (notify) notify("Downloading / verifying", 0, context);
    ProgressObserver observer{notify, context};
    const bool ok = local_install_artifact(app, manager, read_range, progress, &observer, art, task.replace);
    if (!ok) {
        error = http_install_error();
        const auto *status = http_handle_failed_install(app, manager, nullptr, error);
        if (!strcmp(status, "storage")) error = "Cannot save request";
        {
            std::lock_guard<std::mutex> lock(transfer_mutex);
            if (transfer.interrupted && !strcmp(status, "install")) status = "transfer";
        }
        finish(status);
        return false;
    }
    {
        std::unique_lock<std::mutex> lock(transfer_mutex);
        if (transfer.phase == Phase::Restart || transfer.phase == Phase::DoneRestart) {
            lock.unlock();
            xEventGroupWaitBits(events, kRebootSeen, pdTRUE, pdFALSE, pdMS_TO_TICKS(10000));
            vTaskDelay(pdMS_TO_TICKS(200));
            lock.lock();
            if (esp_timer_get_time() / 1000000 < login_until)
                reboot_login.address = sta_address;
            lock.unlock();
            esp_restart();
        }
    }
    finish(nullptr);
    return true;
}
