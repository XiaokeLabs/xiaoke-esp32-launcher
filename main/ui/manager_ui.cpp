#include "manager_ui.h"
#include "HubClock.hpp"
#include "primary_input_boundary.hpp"
#include "QueryValue.hpp"
#include "ReleaseVersion.hpp"
#include "cJSON.h"
#include "config.h"
#include "esp_app_desc.h"
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#include "esp_random.h"
#endif
#include "esp_flash.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "http_client.h"
#if defined(ESP_PLATFORM) || defined(XIAOKE_PREVIEW_DEVICE_FIXTURES)
#include "lan_install.h"
#endif
#include "i18n_strings.h"
#include "list_renderer.hpp"
#include "market_auth.h"
#include "wifi_manager.h"
#include "screen_profile.hpp"
#include "title_glyphs.hpp"
#include <algorithm>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <new>
#include <string>

namespace {
constexpr int64_t kDirectionPageHoldUs = 450000;
constexpr int kAutoOpenSeconds = 15;
constexpr int64_t kSecondUs = 1000000;
#if XIAOKE_CARD_ARTWORK
void fill_missing_icons(ManifestIndex &page, const ManifestIndex &reply) {
  for (int i = 0; i < page.count; ++i) {
    if (page.card_icons[i].state != CardIcon::Unspecified)
      continue;
    for (int j = 0; j < reply.count; ++j) {
      if (same_install_release(page.apps[i], reply.apps[j])) {
        page.card_icons[i] = reply.card_icons[j];
        break;
      }
    }
  }
}
#endif

constexpr BoardButton kAutoOpenKeys[] = {BoardButton::Ok, BoardButton::Back, BoardButton::Up,
                                        BoardButton::Down, BoardButton::Left, BoardButton::Right};

// UI handoff only. The persisted install phase and device binding still
// decide whether the installer may resume.
#ifdef ESP_PLATFORM
RTC_NOINIT_ATTR
#endif
uint32_t visible_install_task;

struct LANInstallCommit {
  uint32_t task;
  char app_id[sizeof(ManifestApp::id)];
};
#ifdef ESP_PLATFORM
RTC_NOINIT_ATTR
#endif
LANInstallCommit visible_lan_commit;

uint32_t install_task_key(const ManifestApp &app) {
  uint32_t key = 2166136261u;
  for (const char *field : {app.id, app.version, app.sha256}) {
    const bool digest = field == app.sha256;
    for (; *field; ++field) {
      const uint8_t byte = *field;
      key = (key ^ (digest && byte >= 'A' && byte <= 'F' ? byte + ('a' - 'A') : byte)) * 16777619u;
    }
    key *= 16777619u;
  }
  return key ? key : 1;
}

bool same_settings_destination(const ManifestNVS &a, const ManifestNVS &b) {
  return !strcmp(a.partition, b.partition) && !strcmp(a.name_space, b.name_space) &&
         !strcmp(a.ssid_key, b.ssid_key) && !strcmp(a.password_key, b.password_key) &&
         !strcmp(a.language_key, b.language_key) && !strcmp(a.theme_key, b.theme_key);
}

// Text buffers are measured in bytes. Keep a complete UTF-8 prefix when a
// translated label, server message or formatted status reaches its capacity.
void format_display(char *output, size_t capacity, const char *format, ...)
    __attribute__((format(printf, 3, 4)));
void format_display(char *output, size_t capacity, const char *format, ...) {
  if (!output || !capacity)
    return;
  va_list arguments;
  va_start(arguments, format);
  std::vsnprintf(output, capacity, format, arguments);
  va_end(arguments);
  text_metrics::trim_invalid_tail(output);
}
void share_labels(uint8_t fields, bool compact, int columns, char (&first)[160], char (&second)[160]) {
  struct Label { uint8_t field; const char *key; };
  unsigned count = 0;
  for (const auto &item : {Label{kShareWifiName, "Wi-Fi name"}, {kShareWifiPassword, "Wi-Fi password"},
                          {kShareLanguage, "Language"}, {kShareTheme, "Theme"}}) {
    if (!(fields & item.field)) continue;
    auto &line = int(count++) < columns ? first : second;
    const size_t used = strlen(line);
    const char *label = i18n_text(item.key);
    format_display(line + used, sizeof(line) - used, "%s%s",
                   used ? compact ? "·" : " · " : "", compact ? i18n_compact(label) : label);
  }
}
} // namespace

#if XIAOKE_CARD_ARTWORK
unsigned device_card_icon_side() {
  const auto layout = base_ui::layout(Board::GetInstance());
  const int detail = base_ui::wide_detail(layout) ? 112
      : base_ui::detail_cover(layout, {0, 0, layout.width, layout.height});
  const int largest = std::max(detail, std::max(32, layout.type().control));
  for (unsigned side : CardIcon::sizes)
    if (int(side) >= largest) return side;
  return 0;
}
#endif

void ManagerUI::CachedPage::save(const ManifestIndex &s, bool retry) {
  retry_icons = retry;
#if XIAOKE_CARD_ARTWORK
  for (int i = s.count; i < MANIFEST_MAX_APPS; ++i)
    card_icons[i] = {};
#endif
  page = s.page;
  epoch = s.epoch;
  total = s.total;
  count = s.count;
  more = s.has_more;
  for (int i = 0; i < count; ++i) {
#if XIAOKE_CARD_ARTWORK
    card_icons[i] = s.card_icons[i];
#endif
    auto &d = apps[i];
    const auto &a = s.apps[i];
    d.favorited = a.favorited;
    snprintf(d.id, sizeof(d.id), "%s", a.id);
    snprintf(d.name, sizeof(d.name), "%s", a.name);
    snprintf(d.version, sizeof(d.version), "%s", a.version);
    snprintf(d.description, sizeof(d.description), "%s", a.description);
    snprintf(d.publisher, sizeof(d.publisher), "%s", a.publisher);
    snprintf(d.sha, sizeof(d.sha), "%s", a.sha256);
  }
}
void ManagerUI::CachedPage::load(ManifestIndex &s) const {
  // Adjacent pages keep only display/identity fields; installation always
  // resolves the exact release again. No signed download URLs survive in this
  // cache.
#if XIAOKE_CARD_ARTWORK
  for (int i = count; i < MANIFEST_MAX_APPS; ++i)
    s.card_icons[i] = {};
#endif
  s.count = count;
  s.page = page;
  s.epoch = epoch;
  s.total = total;
  s.has_more = more;
  for (int i = 0; i < count; ++i) {
#if XIAOKE_CARD_ARTWORK
    s.card_icons[i] = card_icons[i];
#endif
    auto &a = s.apps[i];
    a = ManifestApp{};
    const auto &d = apps[i];
    a.favorited = d.favorited;
    snprintf(a.id, sizeof(a.id), "%s", d.id);
    snprintf(a.name, sizeof(a.name), "%s", d.name);
    snprintf(a.version, sizeof(a.version), "%s", d.version);
    snprintf(a.description, sizeof(a.description), "%s", d.description);
    snprintf(a.publisher, sizeof(a.publisher), "%s", d.publisher);
    snprintf(a.sha256, sizeof(a.sha256), "%s", d.sha);
    snprintf(a.board, sizeof(a.board), "%s", Board::GetInstance().name());
  }
}
void ManagerUI::publish_context() {
  const char *focus = "";
  if (screen_ == Screen::App || reading_)
    focus = detail_.id;
  else if (screen_ == Screen::Store && selected_ >= 0 &&
           selected_ < candidates())
    focus = voice_view_ ? voice_.entries[selected_].id
                        : index_.apps[selected_].id;
  else if (screen_ == Screen::Installed && selected_ >= 0 &&
           selected_ < int(installed_.count))
    focus = installed_.apps[selected_].id;
  const char *name = "", *version = "", *sha = "";
  if (screen_ == Screen::App || reading_) {
    name = detail_.name;
    version = detail_.version;
    sha = detail_.sha256;
  } else if (focus[0]) {
    if (voice_view_) {
      for (int i = 0; i < voice_.count; i++)
        if (!strcmp(focus, voice_.entries[i].id)) {
          name = voice_.entries[i].name;
          version = voice_.entries[i].version;
          sha = voice_.entries[i].sha;
          break;
        }
    } else if (screen_ == Screen::Installed) {
      for (uint32_t i = 0; i < installed_.count; i++)
        if (!strcmp(focus, installed_.apps[i].id)) {
          name = installed_.apps[i].name;
          version = installed_.apps[i].version;
          break;
        }
    } else
      for (int i = 0; i < index_.count; i++)
        if (!strcmp(focus, index_.apps[i].id)) {
          name = index_.apps[i].name;
          version = index_.apps[i].version;
          sha = index_.apps[i].sha256;
          break;
        }
  }
  const bool result_list = voice_view_ && screen_ == Screen::Store && !reading_ &&
                           scroll_ >= 0 && scroll_ < voice_.count;
  VoiceClient::Instance().View(
      terminal::column_id(column_), view_generation_, root_view() && !network_after_job_, focus,
      voice_view_ && voice_.filter[0] ? voice_.filter : nullptr,
      voice_view_ ? voice_.page : 0, voice_view_ ? voice_.epoch : 0,
      voice_view_ ? voice_.external_revision : 0,
      voice_view_ ? voice_.entries : nullptr, voice_view_ ? voice_.count : 0,
      name, version, sha, screen_ == Screen::App && focus[0],
      result_list ? scroll_ + 1 : 0,
      result_list ? std::min(scroll_ + list_rows_, voice_.count) : 0);
}
void ManagerUI::leave_results() {
  if (!voice_view_)
    return;
  network_after_job_ = false;
  voice_view_ = false;
  advance_view();
  const auto root = column_ == terminal::Column::Installed ? Screen::Installed
                   : column_ == terminal::Column::System  ? Screen::Info
                                                          : Screen::Store;
  // Keep the local flow on screen and redirect its Back link to the original list.
  if (cleanup_ || screen_ == Screen::Transfer || screen_ == Screen::Replace) {
    transfer_origin_ = root;
    transfer_selection_ = result_origin_selected_;
    transfer_focus_ = {};
  } else if (reading_ || screen_ == Screen::Remove) {
    origin_ = root;
    app_origin_selected_ = result_origin_selected_;
  } else {
    screen_ = root;
    selected_ = result_origin_selected_;
    scroll_ = 0;
  }
  publish_context();
}
void ManagerUI::advance_view() {
  if (worker_mutex_)
    xSemaphoreTake(worker_mutex_, portMAX_DELAY);
  ++view_generation_;
  // Requests already on the wire retain their own inputs until completion.
  if (queued_ == Job::Catalog || queued_ == Job::CatalogIcons) {
    // A detail or voice overlay can return to this list. Preserve its
    // foreground refresh until a column change or sign-out replaces it.
    if (queued_ == Job::Catalog && request_display_ && !request_result_)
      catalog_needed_ = true;
    queued_ = Job::None;
    catalog_loading_ = false;
  }
  icon_retry_pending_ = false;
  if (worker_mutex_)
    xSemaphoreGive(worker_mutex_);
}

void ManagerUI::clear_adjacent_pages() {
  failed_prefetch_page_ = 0;
  for (auto &cached : adjacent_) {
    cached.~CachedPage();
    ::new (static_cast<void *>(&cached)) CachedPage{};
  }
}

void ManagerUI::select_column(terminal::Column c) {
  if (local_only() && c != terminal::Column::Installed)
    return;
#ifdef XIAOKE_CATALOG_TIMING
  column_started_ = esp_timer_get_time();
#endif
  network_after_job_ = false;
  column_ = c;
  advance_view();
  catalog_needed_ = false;
  voice_view_ = false;
  cleanup_ = false;
  page_ = desired_page_ = 1;
  catalog_refreshing_ = false;
  clear_adjacent_pages();
  manifest_clear(&index_);
  total_known_ = false;
  if (c == terminal::Column::Installed) {
    if (!installed_registry_loaded_)
      refresh_installed();
    navigate(Screen::Installed);
    status_[0] = 0;
    if (market_ready() && !local_only()) {
      catalog_needed_ = true;
      refresh_list();
    }
  } else if (c == terminal::Column::System) {
    navigate(Screen::Info);
    status_[0] = 0;
  } else {
    navigate(Screen::Store);
    catalog_needed_ = true;
    if (market_ready())
      refresh_list();
    else
      status_[0] = 0;
  }
  publish_context();
}
void ManagerUI::invalidate_cloud() {
  voice_start_pending_ = false;
  advance_view();
  cloud_user_ = cloud_device_ = 0;
  auto_checked_ = false;
  idle_recheck_ = false;
  retry_ota_at_ = 0;
  ota_version_[0] = ota_sha_[0] = 0;
  ota_check_requested_ = ota_install_requested_ = false;
  ota_status_ = nullptr;
  voice_view_ = false;
  voice_.Reset();
  manifest_clear(&index_);
  total_known_ = false;
  catalog_needed_ = false;
  catalog_refreshing_ = false;
  detail_.favorited = false;
  clear_adjacent_pages();
  VoiceClient::Instance().Close();
  if (screen_ == Screen::App && !app_registry_find(installed_, detail_.id)) {
    reading_ = false;
    restore_flow(Screen::Installed, 0);
  }
  publish_context();
}
void ManagerUI::favorite_committed(const char *id, bool add) {
  if (!strcmp(detail_.id, id))
    detail_.favorited = add;
  for (int i = 0; i < index_.count; i++)
    if (!strcmp(index_.apps[i].id, id))
      index_.apps[i].favorited = add;
  for (int i = 0; i < voice_.count; i++)
    if (!strcmp(voice_.entries[i].id, id))
      voice_.entries[i].favorited = add;
  clear_adjacent_pages();
  favorites_changed_ = true;
}
void ManagerUI::fetch_page(unsigned target, bool display) {
  if (voice_view_ && voice_.installed_mode) {
    auto *filter = cJSON_Parse(voice_.filter);
    const char *text =
        filter ? cJSON_GetStringValue(
                     cJSON_GetObjectItemCaseSensitive(filter, "query"))
               : nullptr;
    std::string query = text ? text : "";
    if (filter)
      cJSON_Delete(filter);
    std::transform(query.begin(), query.end(), query.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    if (!installed_registry_loaded_)
      refresh_installed();
    voice_.count = 0;
    voice_.total = 0;
    const int page_size = static_cast<int>(voice_page_size());
    const int start = (target - 1) * page_size;
    for (uint32_t i = 0; i < installed_.count; i++) {
      const auto &a = installed_.apps[i];
      std::string name = std::string(a.name) + " " + installed_summaries_[i];
      std::transform(name.begin(), name.end(), name.begin(),
                     [](unsigned char c) { return std::tolower(c); });
      if (name.find(query) == std::string::npos)
        continue;
      const int ordinal = voice_.total++;
      if (ordinal < start || voice_.count >= page_size)
        continue;
      auto &v = voice_.entries[voice_.count++];
      v = VoiceEntry{};
      snprintf(v.id, sizeof(v.id), "%s", a.id);
      snprintf(v.name, sizeof(v.name), "%s", a.name);
      snprintf(v.version, sizeof(v.version), "%s", a.version);
      snprintf(v.summary, sizeof(v.summary), "%s", installed_summaries_[i]);
      snprintf(v.publisher, sizeof(v.publisher), "%s", installed_publishers_[i]);
    }
    voice_.page = target;
    voice_.has_more = voice_.total > int(target * page_size);
    voice_.external_revision = ++external_revision_;
    voice_.revision++;
    selected_ =
        previous_page_ ? std::max(0, voice_.count - 1) : 0;
    previous_page_ = false;
    scroll_ = 0;
    if (display)
      redraw();
    return;
  }
  if (!market_ready() || (!display && target == failed_prefetch_page_))
    return;
  for (auto &cached : adjacent_)
    if (display && !voice_view_ && screen_ == Screen::Store &&
        cached.page == target) {
      CachedPage old;
      old.save(index_, icon_retry_pending_);
      cached.load(index_);
      icon_retry_pending_ = cached.retry_icons;
      catalog_needed_ = false;
      cached = old;
      page_ = desired_page_ = target;
      selected_ =
          previous_page_ ? std::max(0, index_.count - 1) : 0;
      scroll_ = 0;
      previous_page_ = false;
      total_known_ = true;
      status_[0] = 0;
      return;
    }
  desired_page_ = display ? target : desired_page_;
  if (voice_view_ && display && catalog_loading_ && request_result_ &&
      request_generation_ == view_generation_ && request_page_ == target &&
      request_epoch_ == voice_.epoch && !strcmp(request_filter_, voice_.filter)) {
    catalog_needed_ = false;
    return;
  }
  if (Board::GetInstance().NeedsHttpTransport() &&
      VoiceClient::Instance().Conversing()) {
    if (voice_view_) {
      VoiceClient::Instance().Browse(target);
      return;
    }
    catalog_needed_ = true;
    set_status(i18n_text("Ask by voice; lists load after conversation"));
    return;
  }
  if (submit(Job::Catalog, nullptr, target, display)) {
    catalog_needed_ = false;
    if (display && screen_ == Screen::Store)
      set_status(i18n_text("Loading apps"));
  } else if (display)
    catalog_needed_ = true;
}
bool ManagerUI::market_ready() const {
  return terminal::market(access_, Board::GetInstance().NetworkConnected());
}
bool ManagerUI::input_in_progress() const {
  return primary_click_.InProgress() || pointer_.InProgress() || voice_contact_.Down() ||
         up_press_.InProgress() || down_press_.InProgress() || back_press_.InProgress() ||
         voice_start_pending_;
}
bool ManagerUI::idle_for_launcher_update() const {
  return !starting_ && root_view() && !cleanup_ && !auto_open_seconds_ && !pending_valid_ &&
         !install_running_ && !voice_held_ && !VoiceClient::Instance().Conversing() &&
         !input_in_progress() && !open_after_job_[0] &&
         esp_timer_get_time() - last_input_ >= 30 * kSecondUs;
}

const char *ManagerUI::access_status(bool connected) const {
  if (!connected)
    return network_starting_ ? "Connecting..." : "Offline";
  switch (access_) {
  case terminal::Access::Registered: return "Registered";
  case terminal::Access::Unregistered: return "Unregistered";
  case terminal::Access::Unavailable: return "Market unavailable";
  // The link may come up before the worker accepts the registration check.
  default: return "Checking registration";
  }
}

void ManagerUI::finish_startup() {
  // No press originating on the startup screen belongs to the next page.
  discard_navigation_input();
  auto &board = Board::GetInstance();
  auto_open_carried_keys_ = 0;
  for (auto key : kAutoOpenKeys) {
    board.ButtonPressed(key);
    if (board.ButtonRead(key))
      auto_open_carried_keys_ |= 1u << static_cast<unsigned>(key);
  }
  starting_ = false;
  last_input_ = esp_timer_get_time();
  auto_open_at_ = last_input_ + kAutoOpenSeconds * kSecondUs;
}

void ManagerUI::show_launcher_update(bool prompt) {
  ota_origin_ = screen_;
  ota_selection_ = selected_;
  ota_focus_ = current_focus();
  navigate(Screen::LauncherUpdate);
  ota_prompt_ = prompt;
  if (prompt)
    selected_ = 1; // Back is the safe default on physical controls.
  else
    request_launcher_update(false);
}

void ManagerUI::request_launcher_update(bool install) {
  if (ota_check_requested_)
    return;
  if (pending_valid_ || install_running_) {
    ota_status_ = i18n_text("Finish or cancel the current installation");
    return;
  }
  if (!market_ready()) {
    ota_status_ = i18n_text(access_status(Board::GetInstance().NetworkConnected()));
    return;
  }
  ota_check_requested_ = true;
  ota_install_requested_ = install;
  ota_status_ = i18n_text("Please wait");
}
bool ManagerUI::single_key() const {
  return base_ui::single_primary_key(Board::GetInstance());
}
bool ManagerUI::local_only() const {
  return !base_ui::has_column_pages(Board::GetInstance());
}
bool ManagerUI::root_view() const {
  return !reading_ && !cleanup_ && !voice_view_ &&
         (screen_ == Screen::Installed || screen_ == Screen::Store || screen_ == Screen::Info);
}
int ManagerUI::candidates() const {
  return voice_view_ ? voice_.count : index_.count;
}
unsigned ManagerUI::catalog_page_size() const {
  // The catalog response must contain at least one complete viewport.  Keep
  // the established eight-item minimum for compact boards, while allowing a
  // tall panel to receive enough entries to fill its first page.  The parser
  // bound is the final guard for boards with unusually large displays.
  const auto &board = Board::GetInstance();
  const int visible = base_ui::catalog_layout(base_ui::layout(board), board, nullptr, true).capacity();
  return std::min<unsigned>(MANIFEST_MAX_APPS,
                            std::max<unsigned>(8, std::max(1, visible)));
}
unsigned ManagerUI::voice_page_size() const {
  // Match the Hub voice result batch for absolute ordinals and HTTP continuation.
  return 5;
}
void ManagerUI::navigate(Screen screen) {
  voice_start_pending_ = false;
  if (local_only() && ((screen == Screen::Store && !voice_view_) ||
                       screen == Screen::Info))
    screen = Screen::Installed;
  if (screen != screen_) {
    detail_refresh_pending_ = false;
    auto_open_seconds_ = 0;
    if (screen_ == Screen::LauncherUpdate) {
      ota_check_requested_ = ota_install_requested_ = false;
      ota_prompt_ = false;
    }
    if (screen_ == Screen::Registration)
      VoiceClient::Instance().AnnounceRegistrationCode(nullptr);
    network_after_job_ = false;
    open_after_job_[0] = 0;
    if (screen == Screen::Remove)
      status_[0] = 0;
  }
  primary_click_.Cancel();
  up_press_.Cancel();
  down_press_.Cancel();
  back_press_.Cancel();
  reading_ = false;
  screen_ = screen;
  if (screen != Screen::Transfer)
    visible_install_task = 0;
  scroll_ = 0;
  selected_ = screen == Screen::App ? 2 : 0;
  base_ui::reset_text_pages();
}

ManagerUI::Focus ManagerUI::current_focus() const {
  Focus focus;
  focus.action = action(selected_);
  if (focus.action == Action::App) {
    const auto *id = screen_ == Screen::Installed ? installed_.apps[selected_].id
                     : voice_view_ ? voice_.entries[selected_].id : index_.apps[selected_].id;
    snprintf(focus.app, sizeof(focus.app), "%s", id);
  }
  return focus;
}

void ManagerUI::restore_flow(Screen screen, int selection, const Focus *focus) {
  navigate(screen);
  selected_ = std::clamp(selection, 0, item_count() - 1);
  if (focus && focus->action != Action::None) {
    for (int i = 0; i < item_count(); ++i) {
      if (action(i) != focus->action) continue;
      if (focus->action == Action::App) {
        const auto *id = screen_ == Screen::Installed ? installed_.apps[i].id
                         : voice_view_ ? voice_.entries[i].id : index_.apps[i].id;
        if (strcmp(focus->app, id)) continue;
      }
      selected_ = i;
      break;
    }
  }
  status_[0] = 0;
}

void ManagerUI::show_registration() {
  registration_shown_ = true;
  registration_origin_ = screen_;
  registration_selection_ = selected_;
  registration_focus_ = current_focus();
  navigate(Screen::Registration);
  if (pair_code_[0])
    VoiceClient::Instance().AnnounceRegistrationCode(pair_code_);
  status_[0] = 0;
}

void ManagerUI::show_wifi_setup() {
  wifi_setup_pending_ = false;
  const bool configured = wifi_manager_show_setup();
  discard_navigation_input();
  base_ui::reset_text_pages();
  if (configured && Board::GetInstance().NetworkConnected() && root_view()) {
    pair_account();
    starting_ = pair_checking_;
  }
  redraw();
}

// A press or touch on the previous screen must not select a newly visible action.
void ManagerUI::discard_navigation_input() {
  pointer_.Cancel();
  auto &board = Board::GetInstance();
  base_ui::discard_primary_input(board, primary_click_);
  input_target_ = 0;
  const auto secondary = base_ui::swaps_primary_key(board) ? BoardButton::Ok : BoardButton::Back;
  back_press_.Discard(board.ButtonRead(secondary));
  PrimaryButtonInput up, down;
  if (!board.TakeDirectionButtonInput(up, down)) {
    board.DiscardDirectionEdges();
    up.down = board.ButtonRead(BoardButton::Up);
    down.down = board.ButtonRead(BoardButton::Down);
  }
  up_press_.Discard(up.down);
  down_press_.Discard(down.down);
  up_repeat_.Discard(up.down);
  down_repeat_.Discard(down.down);
  if (board.HasPointer()) {
    BoardPointer sample{};
    const bool valid = board.ReadPointer(sample);
    voice_contact_.Update(valid, sample.down, false);
    voice_touch_.Reset();
    if (valid && !sample.down)
      pointer_.Update(sample, esp_timer_get_time());
  }
}

void ManagerUI::enter_transfer() {
  if (screen_ != Screen::Transfer) {
    transfer_origin_ = screen_;
    transfer_selection_ = selected_;
    transfer_focus_ = current_focus();
    navigate(Screen::Transfer);
    selected_ = first_action();
    if (pending_valid_)
      visible_install_task = install_task_key(pending_);
  }
}
bool ManagerUI::resuming_install() const {
  return (resume_install_ || lan_waiting_) && install_task_.phase == InstallPhase::Waiting;
}
bool ManagerUI::awaiting_share_choice() const {
  return pending_valid_ && install_task_.phase == InstallPhase::ShareSettings && market_ready() &&
         !install_running_ && !cancel_pending_ && !install_binding_changed_;
}
const char *ManagerUI::installation_state() const {
  return completed_valid_ ? "Installed"
      : cancel_pending_ ? "Cancelling installation"
      : install_running_ ? "Installing"
      : resuming_install() ? "Waiting to resume installation"
      : "Installation paused";
}
void ManagerUI::installation_summary(char *output, size_t size, bool show_name) const {
  const char *state = i18n_text(installation_state());
  const char *name = show_name ? pending_.name : "";
  const char *separator = *name ? " · " : "";
  if (install_running_ && !cancel_pending_ && displayed_percent_ >= 0)
    format_display(output, size, "%s %d%%%s%s", state, displayed_percent_, separator, name);
  else
    format_display(output, size, "%s%s%s", state, separator, name);
}
void ManagerUI::refresh_installed(bool reconcile_display) {
  memset(installed_summaries_, 0, sizeof(installed_summaries_));
  memset(installed_publishers_, 0, sizeof(installed_publishers_));
#if XIAOKE_CARD_ARTWORK
  for (auto &icon : installed_icons_)
    icon = {};
#endif
  installed_registry_loaded_ = app_registry_load(&installed_);
  if (!installed_registry_loaded_) {
    installed_ = AppRegistry{};
    set_status(i18n_text("Storage unavailable"), base_ui::StatusTone::Failure);
  }
  for (uint32_t i = 0; i < installed_.count; i++) {
    InstalledDisplay display;
    app_registry_display(installed_.apps[i], display, reconcile_display);
    snprintf(installed_summaries_[i], sizeof(installed_summaries_[i]), "%s", display.description);
    snprintf(installed_publishers_[i], sizeof(installed_publishers_[i]), "%s", display.publisher);
#if XIAOKE_CARD_ARTWORK
    installed_icons_[i] = std::move(display.icon);
#endif
  }
}
void ManagerUI::apply_installed_display(const ManifestIndex &index) {
  // A full NVS partition must not hide data already fetched for the current session.
  for (int i = 0; i < index.count; ++i) {
    const auto &app = index.apps[i];
    const auto *local = app_registry_find(installed_, app.id);
    if (!local)
      continue;
    const auto slot = local - installed_.apps;
    if (app.description[0])
      format_display(installed_summaries_[slot], sizeof(installed_summaries_[slot]), "%s", app.description);
    if (app.publisher[0] && !strcmp(local->version, app.version))
      format_display(installed_publishers_[slot], sizeof(installed_publishers_[slot]), "%s", app.publisher);
#if XIAOKE_CARD_ARTWORK
    const auto &icon = index.card_icons[i];
    if (icon.state != CardIcon::Unspecified &&
        (installed_icons_[slot].state != CardIcon::Available ||
         (icon.state == CardIcon::Available && !strcmp(local->version, app.version))))
      installed_icons_[slot] = icon;
#endif
  }
}
#if XIAOKE_CARD_ARTWORK
const CardIcon *ManagerUI::list_icon(int item) const {
  if (screen_ == Screen::Installed) return &installed_icons_[item];
  if (!voice_view_) return &index_.card_icons[item];
  const auto &entry = voice_.entries[item];
  if (entry.card_icon.state != CardIcon::Unspecified) return &entry.card_icon;
  const auto *local = app_registry_find(installed_, entry.id);
  return local ? &installed_icons_[local - installed_.apps] : nullptr;
}
#endif
bool ManagerUI::stop_voice() {
  voice_start_pending_ = false;
  voice_contact_.Cancel();
  voice_touch_.Reset();
  voice_held_ = false;
  return VoiceClient::Instance().CloseAndWait();
}
bool ManagerUI::submit(Job job, const ManifestApp *app, unsigned page,
                       bool display, const InstallTask *task) {
  if (!worker_mutex_)
    return false;
  xSemaphoreTake(worker_mutex_, portMAX_DELAY);
  const bool idle = (active_ == Job::None || active_ == Job::Watch) &&
                    finished_ == Job::None;
  // A foreground page takes precedence over work that can be requested
  // again on the next idle tick. Leave explicit updates and installs alone.
  if (job == Job::Catalog && display &&
      ((queued_ == Job::Catalog && !request_display_) || queued_ == Job::TitleGlyphs ||
       (queued_ == Job::CheckOTA && !ota_check_requested_)))
    queued_ = Job::None;
  if (queued_ == Job::CatalogIcons && job != Job::CatalogIcons &&
      job != Job::TitleGlyphs && (job != Job::Catalog || display)) {
    queued_ = Job::None;
    icon_retry_pending_ = true;
  }
  // These background jobs do not consume request_. A confirmed local
  // removal can wait for their completion without overwriting another action.
  const auto allows_removal = [](Job background) {
    return background == Job::Network || background == Job::Register ||
           background == Job::Watch || background == Job::Catalog ||
           background == Job::CatalogIcons || background == Job::TitleGlyphs ||
           background == Job::CheckOTA;
  };
  // The worker waits for the UI to consume its reply before starting the
  // next job. Icon searches use request_filter_, leaving the install input free.
  const Job preceding = active_ == Job::None ? finished_ : active_;
  const bool can_wait = ((job == Job::Remove || job == Job::Cancel) && allows_removal(preceding)) ||
                        (job == Job::Install && preceding == Job::CatalogIcons) ||
                        (job != Job::TitleGlyphs && preceding == Job::TitleGlyphs);
  const bool accepted = queued_ == Job::None && (idle || can_wait);
  if (accepted) {
    if (app)
      request_ = *app;
    if (task)
      request_install_task_ = *task;
    if (job == Job::Cancel)
      manager_->set_install_phase(InstallPhase::Cancelling);
    queued_ = job;
    if (job == Job::Network || job == Job::Register)
      registration_interrupted_ = false;
    if (job == Job::Network)
      network_starting_ = !wifi_manager_retry_pending();
    if (job == Job::AppDetail)
      request_generation_ = view_generation_;
#ifdef ESP_PLATFORM
    if (job == Job::TitleGlyphs)
      request_title_glyphs_ = title_glyphs::cache.pending();
#endif
    if (job == Job::CatalogIcons) {
      request_generation_ = view_generation_;
      request_column_ = column_;
      request_page_ = page_;
      request_epoch_ = index_.epoch;
    }
    if (job == Job::Catalog) {
      catalog_loading_ = true;
      request_page_ = page ? page : desired_page_;
      request_generation_ = view_generation_;
      request_column_ = column_;
      request_result_ = voice_view_ && voice_.filter[0];
      request_epoch_ = request_result_ ? voice_.epoch : index_.epoch;
      snprintf(request_filter_, sizeof(request_filter_), "%s",
               request_result_ ? voice_.filter : "");
      if (!request_result_ && column_ == terminal::Column::Installed) {
        auto *query = cJSON_CreateObject();
        auto *ids = query ? cJSON_AddArrayToObject(query, "ids") : nullptr;
        if (ids) {
          for (uint32_t i = 0; i < installed_.count; i++)
            cJSON_AddItemToArray(ids,
                                 cJSON_CreateString(installed_.apps[i].id));
          if (!installed_.count)
            cJSON_AddItemToArray(ids, cJSON_CreateString("installed-none"));
        }
        char *raw = query ? cJSON_PrintUnformatted(query) : nullptr;
        snprintf(request_filter_, sizeof(request_filter_), "%s",
                 raw && strlen(raw) < sizeof(request_filter_)
                     ? raw
                     : "{\"ids\":[\"installed-none\"]}");
        if (raw)
          cJSON_free(raw);
        if (query)
          cJSON_Delete(query);
      }
      request_display_ = display;
    }
    interrupt_watch_ = true;
    if (job == Job::Install) {
      cancel_install_ = false;
      pending_percent_ = -1;
      pending_wifi_share_ = 0;
      progress_dirty_ = false;
    } else if (job == Job::Remove) {
      removal_frame_ = kNoRemovalFrame;
      next_removal_frame_ = 0;
      removal_percent_ = -1;
    } else if (job == Job::Cancel) {
      cancel_pending_ = true;
    }
    watch_enabled_ = false;
  }
  xSemaphoreGive(worker_mutex_);
#ifdef ESP_PLATFORM
  if (accepted && worker_task_)
    xTaskNotifyGive(worker_task_);
#endif
  if (!accepted && job != Job::CatalogIcons && !(job == Job::Catalog && screen_ == Screen::Store && !voice_view_))
    set_status(i18n_text("Please wait"));
  return accepted;
}
void ManagerUI::pair_account() {
  if (!Board::GetInstance().NetworkConnected())
    return;
  if (pair_checking_)
    return;
  if (!stop_voice())
    return;
  if (submit(Job::Register)) {
    pair_checking_ = true;
    if (access_ != terminal::Access::Unregistered)
      access_ = terminal::Access::Checking;
  }
}
void ManagerUI::refresh_list() {
  if (!market_ready())
    return;
  fetch_page(desired_page_, true);
}
#if XIAOKE_CARD_ARTWORK
bool ManagerUI::retry_catalog_icons() {
  // Called only on an idle worker, after the page has been drawn. Reuse the
  // authenticated search and request only the IDs with transient misses.
  icon_retry_pending_ = false;
  const char *ids[MANIFEST_MAX_APPS];
  int count = 0;
  for (int i = 0; i < index_.count; ++i)
    if (index_.card_icons[i].state == CardIcon::Unspecified)
      ids[count++] = index_.apps[i].id;
  if (!count)
    return false;
  auto *query = cJSON_CreateObject();
  auto *list = cJSON_CreateStringArray(ids, count);
  if (!query || !list || !cJSON_AddItemToObject(query, "ids", list)) {
    cJSON_Delete(list);
    cJSON_Delete(query);
    return false;
  }
  const bool ready = cJSON_PrintPreallocated(query, request_filter_, sizeof(request_filter_), false);
  cJSON_Delete(query);
  return ready && submit(Job::CatalogIcons);
}
#endif
void ManagerUI::install(const ManifestApp &app, bool replace, bool background, uint8_t share_choice) {
  if (!market_ready()) {
    pair_account();
    return;
  }
  if (pending_valid_ && !same_install_request(pending_, app)) {
    enter_transfer();
    format_display(transfer_status_, sizeof(transfer_status_), "%s",
             i18n_text("Finish or cancel the current installation"));
    return;
  }
  if (install_running_) {
    enter_transfer();
    return;
  }
  uint64_t user = 0, device = 0;
  if (!market_auth_binding(user, device) ||
      (pending_valid_ && (install_task_.phase == InstallPhase::Cancelling ||
                         !install_task_.belongs_to(user, device)))) {
    install_binding_changed_ = pending_valid_;
    if (pending_valid_ && !background) enter_transfer();
    const auto *notice = i18n_text("Registration changed. Cancel installation");
    if (pending_valid_)
      format_display(transfer_status_, sizeof(transfer_status_), "%s", notice);
    else
      set_status(notice, base_ui::StatusTone::Warning);
    return;
  }
  const bool prior_replace = pending_valid_ && install_task_.replace;
  if (!replace && !prior_replace && pending_valid_ && install_task_.phase == InstallPhase::Replace) {
    detail_ = app;
    navigate(Screen::Replace);
    return;
  }
  if (!stop_voice()) {
    if (pending_valid_)
      format_display(transfer_status_, sizeof(transfer_status_), "%s", i18n_text("Please wait"));
    else
      set_status(i18n_text("Please wait"));
    redraw();
    return;
  }
  const uint8_t prior_share_choice = pending_valid_ ? install_task_.settings_share : 0;
  const InstallTask task{user, device, InstallPhase::Waiting, replace || prior_replace,
                         share_choice ? share_choice : prior_share_choice};
  if (submit(Job::Install, &app, 0, true, &task)) {
    pending_ = app;
    pending_valid_ = true;
    completed_valid_ = false;
    install_running_ = true;
    wifi_share_notice_ = 0;
    displayed_percent_ = -1;
    needs_space_ = false;
    resume_install_ = false;
    install_task_ = task;
    install_binding_changed_ = false;
    format_display(transfer_status_, sizeof(transfer_status_), "%s",
                   i18n_text(background ? "Verify package" : "Prepare storage"));
    if (!background)
      enter_transfer();
  }
}

void ManagerUI::cancel_install() {
  xSemaphoreTake(worker_mutex_, portMAX_DELAY);
  if (cancel_pending_ || install_handoff_ || lan_waiting_ ||
      active_ == Job::LANInstall || queued_ == Job::LANInstall) {
    xSemaphoreGive(worker_mutex_);
    return;
  }
  const bool downloading = active_ == Job::Install || queued_ == Job::Install;
  if (downloading) {
    cancel_install_ = true;
    manager_->set_install_phase(InstallPhase::Cancelling);
    cancel_pending_ = true;
  }
  xSemaphoreGive(worker_mutex_);
  resume_install_ = false;
  if (!downloading && pending_valid_ && stop_voice() && submit(Job::Cancel)) {
    install_task_.phase = InstallPhase::Cancelling;
  }
}

void ManagerUI::request_network() {
  if (!worker_mutex_ || !stop_voice())
    return;
  xSemaphoreTake(worker_mutex_, portMAX_DELAY);
  interrupt_watch_ = true;
  watch_enabled_ = false;
  xSemaphoreGive(worker_mutex_);
  network_after_job_ = true;
  redraw();
}
void ManagerUI::progress(const char *stage, unsigned percent, bool lan_started) {
  xSemaphoreTake(worker_mutex_, portMAX_DELAY);
  lan_started_ |= lan_started;
  const bool restarting = !strcmp(stage, "Restart Core");
  const bool committed = !strcmp(stage, "Installed / restart");
  const bool lan_reboot = active_ == Job::LANInstall && (restarting || committed);
  if (lan_reboot && committed) {
    memcpy(visible_lan_commit.app_id, reply_app_.id, sizeof(visible_lan_commit.app_id));
    visible_lan_commit.task = install_task_key(reply_app_);
  }
  if (restarting || committed) {
    install_handoff_ = true;
    format_display(progress_, sizeof(progress_), "%s",
                   i18n_text(committed ? "Installed" : "Waiting to resume installation"));
    pending_percent_ = -1;
  } else {
    format_display(progress_, sizeof(progress_), "%s %u%%", i18n_text(stage), percent);
    pending_percent_ = static_cast<int>(std::min(percent, 100u));
  }
  lan_reboot_frame_pending_ = lan_reboot;
  progress_dirty_ = true;
  xSemaphoreGive(worker_mutex_);
#ifdef ESP_PLATFORM
  if (lan_reboot) {
    // Let the UI finish its last frame before the installer can reset the LCD.
    const int64_t deadline = esp_timer_get_time() + 1000000;
    while (esp_timer_get_time() < deadline) {
      xSemaphoreTake(worker_mutex_, portMAX_DELAY);
      const bool pending = lan_reboot_frame_pending_;
      xSemaphoreGive(worker_mutex_);
      if (!pending) break;
      vTaskDelay(pdMS_TO_TICKS(20));
    }
  }
#endif
}
void ManagerUI::worker(void *context) {
  static_cast<ManagerUI *>(context)->work();
}
// Called on the worker with no UI or flash locks held. A one-tick yield
// alone can end before the UI wakes up, let alone finishes its SPI transfer.
void ManagerUI::removal_checkpoint(int percent) {
  const int64_t now = esp_timer_get_time();
  if (now < next_removal_frame_ || removal_frame_.load() != kNoRemovalFrame)
    return;
  next_removal_frame_ = now + (Board::GetInstance().AllowsTextAnimation() ? 125000 : 2000000);
  removal_frame_ = percent;
  // An unresponsive display must never block journal recovery or completion.
  while (removal_frame_.load() != kNoRemovalFrame && esp_timer_get_time() - now < 80000)
    vTaskDelay(1);
}
void ManagerUI::work() {
  for (;;) {
    xSemaphoreTake(worker_mutex_, portMAX_DELAY);
    Job job = Job::None;
    if (finished_ == Job::None) {
      job = queued_;
      queued_ = Job::None;
      if (job == Job::None && watch_enabled_) {
        job = Job::Watch;
        interrupt_watch_ = false;
      }
    }
    active_ = job;
    xSemaphoreGive(worker_mutex_);
    if (job == Job::None) {
#ifdef ESP_PLATFORM
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
#else
      vTaskDelay(pdMS_TO_TICKS(30));
#endif
      continue;
    }
    bool ok = false, cancelled = false, committed = false, restart = false;
    int registration = -1;
    LauncherUpdateHint update;
    uint32_t pair_valid_ms = 0, pair_expires_at = 0;
    char code[7] = {};
    const char *error = "Market unavailable";
    if (job == Job::Network) {
      auto &board = Board::GetInstance();
      ok = board.StartNetwork();
      // GOT_IP is authoritative even if saving the network handoff failed.
      // Continue on this worker, independently of local registry loading.
      if (board.NetworkConnected())
        job = Job::Register;
    }
    if (job == Job::Register) {
      registration = market_auth_pair(code, pair_valid_ms, &pair_expires_at, &update);
#ifdef CONFIG_XIAOKE_LAB_DIAGNOSTICS
      lab_clock_sync_ = std::time(nullptr) >= hub_clock::kFirstValidUtc ? 1 : -1;
#endif
      ok = registration >= 0;
    } else if (job == Job::Watch) {
      registration = market_auth_wait(code, watch_bound_, interrupt_watch_, &pair_valid_ms, &pair_expires_at, &update);
      ok = registration >= 0;
    } else if (job == Job::CheckOTA) {
      ok = http_check_ota(&reply_app_);
#ifdef ESP_PLATFORM
    } else if (job == Job::TitleGlyphs) {
      reply_title_glyphs_.reset(new (std::nothrow) title_glyphs::Reply{});
      ok = reply_title_glyphs_ && http_fetch_title_glyphs(request_title_glyphs_, *reply_title_glyphs_);
#endif
    } else if (job == Job::CatalogIcons) {
      reply_index_.reset(new (std::nothrow) ManifestIndex{});
      ok = reply_index_ && http_search_manifest(request_filter_, 1, 0, reply_index_.get(), catalog_page_size());
    } else if (job == Job::Catalog || job == Job::AppDetail) {
      reply_index_.reset(new (std::nothrow) ManifestIndex{});
      const auto fetch_page = [&](ManifestIndex *index) {
        if (job == Job::AppDetail) {
          // Match the installed App code independently of cached catalog pages.
          char filter[sizeof(request_.id) + 16];
          snprintf(filter, sizeof(filter), "{\"ids\":[\"%s\"]}", request_.id);
          return http_search_manifest(filter, 1, 0, index, 1) &&
                 (index->count == 0 || (index->count == 1 && !strcmp(index->apps[0].id, request_.id)));
        }
        if (request_result_ || request_column_ == terminal::Column::Installed)
          return http_search_manifest(request_filter_, request_page_, request_epoch_, index,
                                      request_result_ ? voice_page_size() : catalog_page_size());
        char url[MANIFEST_URL_LEN];
        const int n = snprintf(url, sizeof(url),
            "%s?board_type=%s&page=%u&page_size=%u&column=%s&language=%s&epoch=%llu&include_categories=0",
            market_index_url(), query_value::encode(Board::GetInstance().name()).c_str(),
            request_page_, catalog_page_size(), terminal::column_id(request_column_), i18n_current_lang(),
            static_cast<unsigned long long>(request_page_ > 1 ? request_epoch_ : 0));
        return n > 0 && size_t(n) < sizeof(url) && http_fetch_manifest(url, index);
      };
      ok = reply_index_ && fetch_page(reply_index_.get());
      const bool installed_display = job == Job::AppDetail ||
          (request_column_ == terminal::Column::Installed && !request_result_);
      const auto still_current = [&]() {
        xSemaphoreTake(worker_mutex_, portMAX_DELAY);
        const bool current = request_generation_ == view_generation_;
        xSemaphoreGive(worker_mutex_);
        return current;
      };
      const bool retried_request = installed_display && reply_index_ && !ok &&
          !http_manifest_account_required() && !http_manifest_catalog_changed() && still_current();
      if (retried_request)
        ok = fetch_page(reply_index_.get());
#if XIAOKE_CARD_ARTWORK
      if (ok && (installed_display || request_result_) && !retried_request && still_current() &&
          std::any_of(reply_index_->card_icons, reply_index_->card_icons + reply_index_->count,
                      [](const CardIcon &icon) { return icon.state == CardIcon::Unspecified; })) {
        // Retry a partial icon response once, keeping the original page and release identities.
        std::unique_ptr<ManifestIndex> retry(new (std::nothrow) ManifestIndex{});
        if (retry && fetch_page(retry.get()))
          fill_missing_icons(*reply_index_, *retry);
      }
      if (ok && http_manifest_account_required())
        ok = false;
#endif
      if (ok && installed_display) {
        AppRegistry local;
        if (app_registry_load(&local))
          for (int i = 0; i < reply_index_->count; i++) {
            const auto &app = reply_index_->apps[i];
            const auto *installed = app_registry_find(local, app.id);
            if (installed && !strcmp(installed->version, app.version)) {
              const CardIcon *icon = nullptr;
#if XIAOKE_CARD_ARTWORK
              icon = &reply_index_->card_icons[i];
#endif
              (void)http_reconcile_installed_tail(manager_, *installed, app);
              (void)app_registry_save_display(*installed, app.description, app.publisher, icon);
            }
          }
      }
    } else if (job == Job::Favorite) {
      registration = market_auth_favorite(request_.id, request_.favorited);
      ok = registration == 1;
#ifdef ESP_PLATFORM
    } else if (job == Job::LANInstall) {
      struct Observer { ManagerUI *ui; bool first; } observer{this, true};
      ok = lan_install::run(manager_, reply_app_,
          [](const char *stage, unsigned percent, void *context) {
            auto &observer = *static_cast<Observer *>(context);
            observer.ui->progress(stage, percent, observer.first);
            observer.first = false;
          }, &observer, cancelled, error);
#endif
    } else if (job == Job::Install) {
      // Revalidate the selected release and current ACL immediately before any
      // write.
      reply_app_ = request_;
      uint64_t user = 0, device = 0;
      xSemaphoreTake(worker_mutex_, portMAX_DELAY);
      auto task = request_install_task_;
      if (cancel_install_) task.phase = InstallPhase::Cancelling;
      const bool matches = market_auth_binding(user, device) && task.belongs_to(user, device);
      const bool saved = matches && manager_->queue_install(request_, task);
      xSemaphoreGive(worker_mutex_);
#if XIAOKE_CARD_ARTWORK
      CardIcon icon;
      CardIcon *const install_icon = &icon;
#else
      CardIcon *const install_icon = nullptr;
#endif
      ok = saved && !cancel_install_ && http_refresh_artifact(&reply_app_, install_icon, &task);
      if (ok) {
        const auto requested_settings = settings_share_fields(reply_app_.nvs);
        if (task.settings_share != InstallTask::kShareChoiceRecorded &&
            (!task.allows_sharing(requested_settings) ||
             !same_settings_destination(request_.nvs, reply_app_.nvs)))
          task.settings_share = 0;
        const bool authorized = task.allows_sharing(requested_settings);
        const uint8_t wifi_notice = authorized ? http_wifi_share_notice(reply_app_.nvs) : 0;
        xSemaphoreTake(worker_mutex_, portMAX_DELAY);
        if (cancel_install_) task.phase = InstallPhase::Cancelling;
        else if (requested_settings && !task.has_share_choice()) task.phase = InstallPhase::ShareSettings;
        ok = manager_->queue_install(reply_app_, task);
        if (ok && !cancel_install_)
          pending_wifi_share_ = wifi_notice;
        xSemaphoreGive(worker_mutex_);
        if (ok && task.phase == InstallPhase::ShareSettings) {
          ok = false;
          error = "";
        } else if (ok) {
          ok = http_install_artifact(
              reply_app_, manager_, restart,
              [](const char *stage, unsigned percent, void *ctx) {
                static_cast<ManagerUI *>(ctx)->progress(stage, percent);
              },
              this, &cancel_install_, task.replace, &task, nullptr, install_icon);
          error = http_install_error();
        } else {
          error = "Cannot save download request";
        }
      } else
        error = matches && !saved ? "Cannot save download request" : "App or permission changed / search again";
      if (!ok && cancel_install_) {
        cancelled = true;
        manager_->abort_write();
        ok = http_cancel_install(manager_, &committed);
        cancelled = !committed;
        error = ok ? (committed ? "Installed" : "Installation cancelled")
                   : "Cannot cancel. Retry later";
      } else if (!ok && matches && error[0]) {
        if (!strcmp(http_handle_failed_install(request_, manager_, &task, error), "storage"))
          error = "Cannot save request";
      }
    } else if (job == Job::Cancel) {
      ok = http_cancel_install(manager_, &committed);
      error = "Cannot cancel. Retry later";
    } else if (job == Job::Remove) {
      if (VoiceClient::Instance().CloseAndWait()) {
        removal_checkpoint(-1);  // Let the confirmation screen finish switching to busy.
        ok = http_uninstall_artifact(request_.id, manager_, [](int percent, void *context) {
          static_cast<ManagerUI *>(context)->removal_checkpoint(percent);
        }, this);
        error = "Cannot remove app";
      } else {
        error = "Please wait";
      }
    }
    xSemaphoreTake(worker_mutex_, portMAX_DELAY);
    active_ = Job::None;
    if (job != Job::Watch || registration != 2) {
      reply_ok_ = ok;
      reply_cancelled_ = cancelled;
      reply_committed_ = committed;
      reply_restart_ = restart;
      reply_auth_ = registration;
      reply_update_ = update;
      reply_pair_valid_ms_ = pair_valid_ms;
      reply_pair_expires_at_ = pair_expires_at;
      snprintf(reply_code_, sizeof(reply_code_), "%s", code);
      format_display(reply_error_, sizeof(reply_error_), "%s", i18n_text(error));
      finished_ = job;
      if (job == Job::Watch)
        watch_enabled_ = false;
    }
    xSemaphoreGive(worker_mutex_);
  }
}

uint32_t ManagerUI::free_bytes() const {
  uint32_t flash = 0;
  if (esp_flash_get_size(nullptr, &flash) != ESP_OK)
    return 0;
  const auto *factory = esp_partition_find_first(
      ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr);
  if (!factory)
    return 0;
  const uint64_t pool_begin = uint64_t(factory->address) + factory->size;
  if (pool_begin > flash)
    return 0;

  // The recovery layout contains a reusable app slot at the start of the
  // dynamic pool. A real install can reuse that same label and address.
  const esp_partition_t *empty_slot = nullptr;
  if (installed_registry_loaded_ && !install_running_ &&
      std::none_of(installed_.apps, installed_.apps + installed_.count,
                   [](const auto &app) {
                     return app.valid && !strcmp(app.label, APP_PARTITION_NAME);
                   })) {
    const auto *slot = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, APP_PARTITION_NAME);
    if (slot && slot->address == pool_begin) {
      PendingLayout reservation;
      if (!manager_->load_pending_layout(&reservation) || reservation.address != slot->address)
        empty_slot = slot;
    }
  }

  uint64_t used = pool_begin;
  auto iterator = esp_partition_find(ESP_PARTITION_TYPE_ANY,
                                     ESP_PARTITION_SUBTYPE_ANY, nullptr);
  while (iterator) {
    const auto *part = esp_partition_get(iterator);
    if (part != empty_slot && part->address >= pool_begin)
      used += part->size;
    iterator = esp_partition_next(iterator);
  }
  return used < flash ? flash - used : 0;
}
void ManagerUI::open_app(const char *id) {
  const auto *app = app_registry_find(installed_, id);
  if (!app)
    return;
  if (!stop_voice())
    return;
  xSemaphoreTake(worker_mutex_, portMAX_DELAY);
  const bool idle = active_ != Job::Install && active_ != Job::LANInstall &&
                    active_ != Job::Remove && active_ != Job::Cancel &&
                    queued_ != Job::Install && queued_ != Job::LANInstall &&
                    queued_ != Job::Remove && queued_ != Job::Cancel;
  const bool watching = active_ == Job::Watch && queued_ == Job::None;
  if (idle)
    watch_enabled_ = false;
  if (watching) {
    watch_enabled_ = false;
    interrupt_watch_ = true;
    snprintf(open_after_job_, sizeof(open_after_job_), "%s", id);
  }
  xSemaphoreGive(worker_mutex_);
  if (idle && !watching) {
    if (!manager_->switch_to_app(app->label, app->id))
      set_status(i18n_text("Cannot start app"), base_ui::StatusTone::Failure);
  } else if (!watching)
    set_status(i18n_text("Please wait"));
}
void ManagerUI::auto_open_button(BoardButton key, bool down, bool pressed) {
  if (!auto_open_seconds_)
    return;
  const unsigned mask = 1u << static_cast<unsigned>(key);
  if (auto_open_carried_keys_ & mask) {
    if (!down) {
      auto_open_carried_keys_ &= ~mask;
      if (!auto_open_carried_keys_)
        auto_open_at_ = esp_timer_get_time() + kAutoOpenSeconds * kSecondUs;
    }
  } else if (down || pressed) {
    auto_open_seconds_ = 0;
  }
}

void ManagerUI::auto_open_tick(int64_t now) {
  if (!auto_open_seconds_ || starting_)
    return;
  if (screen_ != Screen::Installed || action(selected_) != Action::App ||
      strcmp(installed_.apps[selected_].id, auto_open_app_) != 0 ||
      pending_valid_ || install_running_ || network_after_job_ ||
      wifi_manager_portal_active() || VoiceClient::Instance().Conversing()) {
    auto_open_seconds_ = 0;
    return;
  }
  if (auto_open_carried_keys_)
    auto_open_at_ = now + kAutoOpenSeconds * kSecondUs;
  if (now >= auto_open_at_) {
    auto_open_seconds_ = 0;
#ifdef ESP_PLATFORM
    if (lan_install::queued())
      return;
#endif
    open_app(auto_open_app_);
    return;
  }
  const int64_t step = Board::GetInstance().AllowsTextAnimation() ? 1 : 5;
  auto_open_seconds_ = int((auto_open_at_ - now + step * kSecondUs - 1)
                           / (step * kSecondUs) * step);
}

void ManagerUI::background_tick() {
  auto &board = Board::GetInstance();
  if (wifi_manager_finish_setup())
    wifi_setup_pending_ = false;
  if (pair_code_[0] && pair_expiry_ && esp_timer_get_time() >= pair_expiry_) {
    pair_code_[0] = 0;
    VoiceClient::Instance().AnnounceRegistrationCode(nullptr);
    if (access_ != terminal::Access::Registered)
      pair_account();
    if (screen_ == Screen::Registration || screen_ == Screen::Info || local_only())
      redraw();
  }
  xSemaphoreTake(worker_mutex_, portMAX_DELAY);
  Job done = finished_;
  finished_ = Job::None;
  const bool ok = reply_ok_;
  // A queued install can start its own HTTP request as soon as we unlock.
  const bool account_required = !ok && (done == Job::Install || done == Job::CheckOTA ||
      done == Job::AppDetail || done == Job::CatalogIcons) && http_manifest_account_required();
  const bool restart_install = done == Job::Install && ok && reply_restart_;
  const int auth = reply_auth_;
  const auto update = reply_update_;
  const uint32_t pair_valid_ms = reply_pair_valid_ms_;
  const uint32_t pair_expires_at = reply_pair_expires_at_;
  char reply_code[sizeof(reply_code_)];
  memcpy(reply_code, reply_code_, sizeof(reply_code));
  const bool idle = active_ == Job::None && queued_ == Job::None;
  const bool lan_started = lan_started_;
  lan_started_ = false;
  if (lan_started) {
    pending_ = reply_app_;
    pending_valid_ = true;
    completed_valid_ = false;
    needs_space_ = false;
    install_binding_changed_ = false;
    resume_install_ = false;
    install_task_ = {};
  }
  const bool reboot_frame = lan_reboot_frame_pending_;
  if (done == Job::Install && !restart_install)
    pending_wifi_share_ = 0;
  const bool changed_wifi_notice = wifi_share_notice_ != pending_wifi_share_;
  wifi_share_notice_ = pending_wifi_share_;
  const bool changed_progress =
      progress_dirty_ &&
      (reboot_frame || restart_install || board.AllowsTextAnimation() ||
       esp_timer_get_time() - background_draw_at_ >= 2000000);
  if (changed_progress) {
    background_draw_at_ = esp_timer_get_time();
    format_display(transfer_status_, sizeof(transfer_status_), "%s", progress_);
    displayed_percent_ = pending_percent_;
    progress_dirty_ = false;
    voice_dirty_ = true;
  }
  xSemaphoreGive(worker_mutex_);
  // Sample after collecting the reply. The worker may have acquired or lost
  // its link while the UI was waiting for the mutex.
  const bool connected = board.NetworkConnected();
  if (!connected && (network_was_up_ || done == Job::Network || done == Job::Register))
    retry_network_at_ = esp_timer_get_time() + 5000000;
  if (!connected && network_was_up_) {
    access_ = terminal::Access::Offline;
    registration_shown_ = false;
    pair_code_[0] = 0;
    expired_pair_code_[0] = 0;
    pair_expiry_ = 0;
    manifest_clear(&index_);
    voice_view_ = false;
    interrupt_watch_ = true;
    {
      xSemaphoreTake(worker_mutex_, portMAX_DELAY);
      // Network also performs registration on background reconnects, when
      // the foreground "Connecting" indicator is deliberately off.
      registration_interrupted_ = active_ == Job::Network || pair_checking_ ||
                                  active_ == Job::Watch || finished_ == Job::Watch;
      watch_enabled_ = false;
      xSemaphoreGive(worker_mutex_);
    }
    VoiceClient::Instance().Close();
    advance_view();
    clear_adjacent_pages();
    if (screen_ == Screen::Store) {
      column_ = terminal::Column::Installed;
      navigate(Screen::Installed);
      status_[0] = 0;
    } else if (screen_ == Screen::Registration) {
      restore_flow(registration_origin_, registration_selection_, &registration_focus_);
    }
    redraw();
  }
#ifdef ESP_PLATFORM
  // A queued job can only run once its predecessor's reply was consumed.
  if (done != Job::None && !idle)
    xTaskNotifyGive(worker_task_);
#endif
  const bool removed = done == Job::Remove && ok;
  if (restart_install || removed) {
    // The UI owns the reboot so the last SPI frame can finish on this task.
    if (removed) removal_percent_ = 100;
    else install_handoff_ = true;
    redraw();
#ifdef ESP_PLATFORM
    esp_restart();
#endif
    return;
  }
  if ((lan_started && !lan_waiting_) ||
      (screen_ == Screen::Transfer &&
       (done == Job::Install || done == Job::LANInstall || done == Job::Cancel)) ||
      (screen_ == Screen::Remove && done == Job::Remove))
    discard_navigation_input();
  if (lan_started) {
    if (!lan_waiting_) enter_transfer();
    lan_waiting_ = false;
  }
  // Acknowledge a requested frame only after the display transfer. Keep
  // removal progress independent of a paused installation.
  const int frame = remove_pending_ && done != Job::Remove ? removal_frame_.load() : kNoRemovalFrame;
  const bool changed_removal = frame != kNoRemovalFrame && frame != removal_percent_;
  if (changed_removal)
    removal_percent_ = frame;
  if (changed_progress || changed_removal || changed_wifi_notice || lan_started)
    redraw();
  if (frame != kNoRemovalFrame) {
    if (!changed_removal)
      base_ui::animate_footer(board);
    removal_frame_ = kNoRemovalFrame;
  }
  if (reboot_frame) {
    xSemaphoreTake(worker_mutex_, portMAX_DELAY);
    lan_reboot_frame_pending_ = false;
    xSemaphoreGive(worker_mutex_);
  }
  if (done == Job::Network || done == Job::Register)
    network_starting_ = false;
  if (done == Job::Network) {
    // StartNetwork may have opened the phone portal without a Wi-Fi connection.
    if (!connected)
      access_ = terminal::Access::Offline;
    wifi_setup_pending_ = wifi_manager_portal_active();
  } else if (done == Job::Register || done == Job::Watch) {
    if (done == Job::Register) pair_checking_ = false;
    uint64_t user = 0, device = 0;
    // A failed request on the lost link says nothing about the new link.
    // Leave it Offline so the next free worker immediately takes the retry.
    if (!connected || (registration_interrupted_ && auth == -1)) {
      access_ = terminal::Access::Offline;
    } else if (auth == 1 && market_auth_binding(user, device)) {
      retry_watch_at_ = 0;
      const bool changed = cloud_user_ && (cloud_user_ != user || cloud_device_ != device);
      const bool newly = changed || access_ != terminal::Access::Registered;
      if (changed) invalidate_cloud();
      cloud_user_ = user;
      cloud_device_ = device;
      access_ = terminal::Access::Registered;
      registration_shown_ = false;
      pair_code_[0] = 0;
      expired_pair_code_[0] = 0;
      pair_expiry_ = 0;
      const bool showing_code = screen_ == Screen::Registration;
      if (showing_code)
        restore_flow(registration_origin_, registration_selection_, &registration_focus_);
      if (starting_ || showing_code)
        idle_recheck_ = true;
      if (update.checked && !ota_check_requested_) {
        auto_checked_ = true;
        retry_ota_at_ = 0;
        snprintf(ota_version_, sizeof(ota_version_), "%s", update.version);
        snprintf(ota_sha_, sizeof(ota_sha_), "%s", update.sha256);
        ota_status_ = i18n_text(ota_version_[0] ? "Update available" : "Base is up to date");
        if (ota_version_[0] && strcmp(ota_version_, deferred_ota_version_) &&
            // finish_startup discards any press carried over from the app.
            (starting_ || (showing_code && !input_in_progress())) && root_view() &&
            !pending_valid_ && !install_running_ && !network_after_job_ && !open_after_job_[0] &&
            !VoiceClient::Instance().Conversing()) {
          if (!starting_) discard_navigation_input();
          show_launcher_update(true);
        }
      }
      if (newly && connected) {
        if (column_ != terminal::Column::System) {
          desired_page_ = 1;
          catalog_needed_ = !local_only();
          if (screen_ == Screen::App && origin_ == Screen::Installed)
            detail_refresh_pending_ = true;
          else if (!ota_prompt_)
            refresh_list();
        }
      }
    } else if (auth == 0 || auth == -2) {
      const bool changed = access_ != terminal::Access::Unregistered;
      access_ = terminal::Access::Unregistered;
      if (changed || auth == -2) invalidate_cloud();
      if (auth == -2) {
        // Invalid proof yields no activation code. Don't open an empty
        // registration screen or immediately start another rejected watch.
        retry_watch_at_ = esp_timer_get_time() + 5 * kSecondUs;
        if (screen_ == Screen::Registration)
          restore_flow(registration_origin_, registration_selection_, &registration_focus_);
        registration_shown_ = false;
        pair_code_[0] = 0;
        expired_pair_code_[0] = 0;
        pair_expiry_ = 0;
      } else if (reply_code[0] && strcmp(expired_pair_code_, reply_code)) {
        retry_watch_at_ = 0;
        snprintf(pair_code_, sizeof(pair_code_), "%s", reply_code);
        snprintf(expired_pair_code_, sizeof(expired_pair_code_), "%s", reply_code);
        pair_expires_at_ = pair_expires_at;
        pair_expiry_ = pair_valid_ms ?
            esp_timer_get_time() + int64_t(pair_valid_ms) * 1000 : 0;
        if (screen_ == Screen::Registration)
          VoiceClient::Instance().AnnounceRegistrationCode(pair_code_);
      }
      if (screen_ == Screen::Registration)
        status_[0] = 0;
    } else {
      access_ =
          connected ? terminal::Access::Unavailable : terminal::Access::Offline;
      if (screen_ == Screen::Registration)
        set_status(i18n_text(connected ? "Market unavailable" : "Offline"), base_ui::StatusTone::Warning);
      retry_watch_at_ = esp_timer_get_time() + 5000000;
    }
  } else if (done == Job::CheckOTA) {
    const bool manual = ota_check_requested_;
    const bool install_confirmed = manual && ota_install_requested_ && !strcmp(ota_version_, reply_app_.version) &&
                                   !strcmp(ota_sha_, reply_app_.sha256);
    ota_check_requested_ = ota_install_requested_ = false;
    const bool checked = ok && market_ready();
    retry_ota_at_ = esp_timer_get_time() + (checked ? 0 : 60 * kSecondUs);
    if (checked) {
      const bool newer = reply_app_.is_base && release_version::newer(reply_app_.version, esp_app_get_description()->version);
      auto_checked_ = true;
      idle_recheck_ = false;
      snprintf(ota_version_, sizeof(ota_version_), "%s", newer ? reply_app_.version : "");
      snprintf(ota_sha_, sizeof(ota_sha_), "%s", newer ? reply_app_.sha256 : "");
      ota_status_ = i18n_text(newer ? "Update available" : "Base is up to date");
      if (newer && idle && !pending_valid_ &&
                 (install_confirmed || (!manual && idle_for_launcher_update() &&
                                        strcmp(ota_version_, deferred_ota_version_)))) {
        retry_ota_at_ = esp_timer_get_time() + 60 * kSecondUs;
        install(reply_app_);
      }
    } else if (!pending_valid_) {
      ota_status_ = i18n_text(connected ? "Market unavailable" : "Offline");
    }
#ifdef ESP_PLATFORM
  } else if (done == Job::TitleGlyphs) {
    const bool cached = ok && reply_title_glyphs_ &&
                        title_glyphs::cache.apply(request_title_glyphs_, *reply_title_glyphs_);
    reply_title_glyphs_.reset();
    title_glyph_retry_at_ = esp_timer_get_time() + (cached ? 250000 : 5000000);
#endif
  } else if (done == Job::AppDetail) {
    if (ok && market_ready() && screen_ == Screen::App && origin_ == Screen::Installed &&
        request_generation_ == view_generation_ && reply_index_->count == 1 &&
        !strcmp(reply_index_->apps[0].id, detail_.id)) {
      const auto *local = app_registry_find(installed_, detail_.id);
      const auto &fresh = reply_index_->apps[0];
      if (local) {
        const auto slot = local - installed_.apps;
        const bool back_selected = action(selected_) == Action::Back;
        apply_installed_display(*reply_index_);
        if (release_version::newer(fresh.version, local->version))
          detail_ = fresh;
        if (!strcmp(local->version, detail_.version))
          snprintf(detail_.publisher, sizeof(detail_.publisher), "%s", installed_publishers_[slot]);
        snprintf(detail_.description, sizeof(detail_.description), "%s", installed_summaries_[slot]);
#if XIAOKE_CARD_ARTWORK
        detail_icon_ = installed_icons_[slot];
#endif
        if (back_selected)
          selected_ = item_count() - 1;
      }
    }
    reply_index_.reset();
  } else if (done == Job::CatalogIcons) {
#if XIAOKE_CARD_ARTWORK
    if (ok && market_ready() && !voice_view_ && request_generation_ == view_generation_ &&
        request_column_ == column_ && request_page_ == page_ && request_epoch_ == index_.epoch) {
      fill_missing_icons(index_, *reply_index_);
      if (screen_ == Screen::App && origin_ == Screen::Store && detail_icon_.state == CardIcon::Unspecified) {
        for (int i = 0; i < index_.count; ++i)
          if (same_install_release(detail_, index_.apps[i]))
            detail_icon_ = index_.card_icons[i];
      }
    }
#endif
    reply_index_.reset();
  } else if (done == Job::Catalog) {
    catalog_loading_ = false;
    if (request_generation_ != view_generation_) {
      // The new view may already be waiting for the worker, including
      // an installed-list refresh requested while a market page was in flight.
      if (screen_ == Screen::Store ||
          (request_column_ == terminal::Column::Installed && column_ == terminal::Column::Installed))
        catalog_needed_ = true;
    } else if (ok && connected && access_ == terminal::Access::Registered) {
      if (!request_result_ && failed_prefetch_page_ == request_page_)
        failed_prefetch_page_ = 0;
      if (request_result_ && screen_ != Screen::Store) {
        status_[0] = 0;
      } else if (request_result_) {
        voice_.count = reply_index_->count;
        voice_.page = reply_index_->page;
        voice_.total = reply_index_->total;
        voice_.has_more = reply_index_->has_more;
        voice_.epoch = reply_index_->epoch;
        voice_.external_revision = ++external_revision_;
        voice_.revision++;
        for (int i = 0; i < voice_.count; i++) {
          const auto &a = reply_index_->apps[i];
          auto &v = voice_.entries[i];
          snprintf(v.id, sizeof(v.id), "%s", a.id);
          snprintf(v.name, sizeof(v.name), "%s", a.name);
          snprintf(v.publisher, sizeof(v.publisher), "%s", a.publisher);
          snprintf(v.summary, sizeof(v.summary), "%s", a.description);
          snprintf(v.version, sizeof(v.version), "%s", a.version);
          snprintf(v.sha, sizeof(v.sha), "%s", a.sha256);
          v.favorited = a.favorited;
#if XIAOKE_CARD_ARTWORK
          v.card_icon = reply_index_->card_icons[i];
#endif
        }
        selected_ = previous_page_ ? std::max(0, voice_.count - 1) : 0;
        previous_page_ = false;
        scroll_ = 0;
        status_[0] = 0;
      } else if (column_ == terminal::Column::Installed) {
        if (!installed_registry_loaded_)
          refresh_installed();
        apply_installed_display(*reply_index_);
        index_.epoch = reply_index_->epoch;
        if (reply_index_->has_more && request_page_ < 2) {
          desired_page_ = request_page_ + 1;
          catalog_needed_ = true;
        }

        if (screen_ == Screen::Installed && !cleanup_)
          status_[0] = 0;
      } else if (request_display_ && screen_ == Screen::Store) {
        if (catalog_refreshing_ && !reply_index_->count && request_page_ > 1) {
          const unsigned size = std::max(1u, catalog_page_size());
          const unsigned last = reply_index_->total ? 1 + (reply_index_->total - 1) / size : 1;
          desired_page_ = last < request_page_ ? last : 1;
          catalog_needed_ = true;
        } else {
          const int last = std::max(0, reply_index_->count - 1);
          int focus = previous_page_ ? last : 0;
          if (catalog_refreshing_) {
            focus = std::clamp(selected_, 0, last);
            if (selected_ >= 0 && selected_ < index_.count)
              for (int i = 0; i < reply_index_->count; ++i)
                if (!strcmp(index_.apps[selected_].id, reply_index_->apps[i].id)) {
                  focus = i;
                  break;
                }
          } else if (index_.count) {
            adjacent_[page_ < request_page_ ? 0 : 1].save(index_, icon_retry_pending_);
          }
          index_ = *reply_index_;
          icon_retry_pending_ = true;
          page_ = desired_page_ = request_page_;
          total_known_ = true;
          selected_ = focus;
          scroll_ = 0;
          previous_page_ = false;
          catalog_refreshing_ = false;
          status_[0] = 0;
        }
      } else if (catalog_refreshing_) {
        catalog_needed_ = true;
      } else {
        adjacent_[request_page_ < page_ ? 0 : 1].save(*reply_index_);
      }
    } else if (http_manifest_catalog_changed()) {
      clear_adjacent_pages();
      catalog_refreshing_ = !request_result_ && screen_ == Screen::Store;
      desired_page_ = catalog_refreshing_ ? page_ : 1;
      index_.epoch = 0;
      catalog_needed_ = true;
      set_status(i18n_text("App changed / search again"), base_ui::StatusTone::Warning);
    } else if (http_manifest_account_required()) {
      access_ = terminal::Access::Unregistered;
      invalidate_cloud();
      pair_account();
    } else if (!request_result_ && screen_ == Screen::Store && !request_display_) {
      // A speculative read must not interrupt the visible page or monopolize
      // the worker. The direction key can still request this page explicitly.
      failed_prefetch_page_ = request_page_;
    } else {
      set_status(i18n_text("Market unavailable"), base_ui::StatusTone::Warning);
    }
    reply_index_.reset();
  } else if (done == Job::Favorite) {
    if (ok) {
      favorite_committed(request_.id, request_.favorited);
      set_status(i18n_text(request_.favorited ? "Saved" : "Removed from favorites"), base_ui::StatusTone::Success);
    } else if (auth == -2) {
      access_ = terminal::Access::Unregistered;
      invalidate_cloud();
      pair_account();
    } else
      set_status(i18n_text("Could not save favorites"), base_ui::StatusTone::Failure);
  } else if (done == Job::Install || done == Job::LANInstall) {
    install_handoff_ = false;
    install_running_ = false;
    cancel_pending_ = false;
    refresh_installed();
    if (ok && reply_cancelled_) {
      pending_valid_ = false;
      transfer_status_[0] = 0;
      if (screen_ == Screen::Transfer)
        select_column(terminal::Column::Installed);
      set_status(i18n_text("Installation cancelled"));
    } else if (ok) {
      pending_valid_ = false;
      transfer_status_[0] = 0;
      pending_ = reply_app_;
      completed_valid_ = app_registry_find(installed_, pending_.id) != nullptr;
      if (completed_valid_ && screen_ == Screen::Transfer && !network_after_job_) {
        select_column(terminal::Column::Installed);
        for (uint32_t i = 0; i < installed_.count; ++i)
          if (!strcmp(installed_.apps[i].id, pending_.id)) {
            selected_ = i;
            break;
          }
      } else if (!completed_valid_) {
        pending_valid_ = manager_->take_pending_install(&pending_, &install_task_);
        const auto *notice = i18n_text("App unavailable. Check installation");
        if (screen_ == Screen::Transfer)
          format_display(transfer_status_, sizeof(transfer_status_), "%s", notice);
        else
          set_status(notice, base_ui::StatusTone::Failure);
      }
    } else {
      pending_valid_ = manager_->take_pending_install(&pending_, &install_task_);
      if (done == Job::LANInstall && pending_valid_)
        install_binding_changed_ = is_local_install(pending_);
      needs_space_ = pending_valid_ && install_task_.phase == InstallPhase::Space;
      if (pending_valid_ || screen_ == Screen::Transfer)
        format_display(transfer_status_, sizeof(transfer_status_), "%s", reply_error_);
      else
        set_status(reply_error_, base_ui::StatusTone::Failure);
      if (screen_ == Screen::Transfer && awaiting_share_choice())
        selected_ = first_action();
      if (pending_valid_ && !is_local_install(pending_) && screen_ == Screen::Transfer && install_task_.phase == InstallPhase::Replace) {
        detail_ = pending_;
        navigate(Screen::Replace);
      }
    }
  } else if (done == Job::Cancel) {
    cancel_pending_ = false;
    refresh_installed();
    if (ok) {
      pending_valid_ = false;
      transfer_status_[0] = 0;
      completed_valid_ = reply_committed_ && app_registry_find(installed_, pending_.id);
      if (!completed_valid_ && screen_ == Screen::Transfer)
        select_column(terminal::Column::Installed);
    } else {
      install_task_.phase = InstallPhase::Cancelling;
      format_display(transfer_status_, sizeof(transfer_status_), "%s", reply_error_);
    }
  } else if (done == Job::Remove) {
    // Successful removal restarts above. A failed attempt remains recoverable.
    remove_pending_ = false;
    refresh_installed();
    if (screen_ == Screen::Remove && cleanup_ && pending_valid_)
      restore_flow(Screen::Installed, removal_selection_);
    set_status(reply_error_, base_ui::StatusTone::Failure);
  }
  if (account_required) {
    access_ = terminal::Access::Unregistered;
    invalidate_cloud();
    pair_account();
  }
  // Finish only on a real network/registration result, never on a frame
  // count or splash timer. No intermediate home frame before a prompt.
  if (starting_ && !pair_checking_ &&
      ((done == Job::Network && !connected) ||
       (done == Job::Register && (!connected || access_ != terminal::Access::Offline)))) {
    finish_startup();
    if (root_view() && wifi_setup_pending_ && wifi_manager_portal_active()) {
      show_wifi_setup();
      return;
    }
    if (root_view() && connected && access_ == terminal::Access::Unregistered && pair_code_[0])
      show_registration();
  }
  if (done != Job::None) {
    if ((done == Job::Install || done == Job::LANInstall || done == Job::Cancel || done == Job::Remove) &&
        column_ == terminal::Column::Installed && !local_only())
      catalog_needed_ = true;
    if (pending_valid_ && !install_running_) {
      uint64_t user = 0, device = 0;
      if (done == Job::Install || done == Job::Catalog || done == Job::CatalogIcons || done == Job::Register ||
          done == Job::Watch || done == Job::Favorite) {
        if (market_ready())
          install_binding_changed_ = !market_auth_binding(user, device) ||
                                     !install_task_.belongs_to(user, device);
        else if (access_ == terminal::Access::Unregistered)
          install_binding_changed_ = true;
      }
    }
    selected_ = std::min(selected_, std::max(0, item_count() - 1));
    redraw();
#ifdef XIAOKE_CATALOG_TIMING
    if (done == Job::Catalog && column_started_ && request_display_ && !request_result_ &&
        request_generation_ == view_generation_ && request_page_ == 1 &&
        screen_ == Screen::Store && !voice_view_ && !catalog_needed_) {
      printf("catalog column=%s ok=%d render_ms=%lld\n", terminal::column_id(column_), int(ok),
             static_cast<long long>((esp_timer_get_time() - column_started_) / 1000));
      column_started_ = 0;
    }
#endif
  }
  // A link can recover while an install or another worker job is still active.
  // Offline remains pending until the worker accepts the registration check.
  if (connected && access_ == terminal::Access::Offline && idle)
    pair_account();
  if (connected && !network_was_up_ && done == Job::None)
    redraw();
  network_was_up_ = connected;
  if (!idle || done != Job::None)
    return;
  const bool can_prompt = root_view() && !input_in_progress() && !open_after_job_[0];
  if (wifi_setup_pending_ && wifi_manager_portal_active() && can_prompt) {
    show_wifi_setup();
    return;
  }
  if (connected && access_ == terminal::Access::Unregistered && pair_code_[0] && !auto_open_seconds_ &&
      !registration_shown_ && can_prompt && screen_ != Screen::Info) {
    show_registration();
    redraw();
  }
  if (network_after_job_) {
    network_after_job_ = false;
    if (stop_voice()) {
#ifdef ESP_PLATFORM
      const int fields = system_field_count();
      lan_install::stop();
      adjust_system_focus(fields);
#endif
      const bool configured = board.ConfigureNetwork();
      primary_click_.DiscardPress();
      if (!configured)
        set_status(i18n_text("Network setup closed"));
      if (configured && wifi_manager_portal_active())
        show_wifi_setup();
      redraw();
    }
    return;
  }
  if (voice_start_pending_) {
    voice_start_pending_ = false;
    voice_edge(voice_input::Edge::Begin);
    return;
  }
  if (open_after_job_[0]) {
    char id[64];
    snprintf(id, sizeof(id), "%s", open_after_job_);
    open_after_job_[0] = 0;
    open_app(id);
    return;
  }
  if (!connected && !wifi_manager_portal_active() && retry_network_at_ &&
      (board.NeedsHttpTransport() || wifi_manager_retry_pending()) &&
      esp_timer_get_time() >= retry_network_at_ && submit(Job::Network)) {
    retry_network_at_ = 0;
    return;
  }
  if (pending_valid_ && install_task_.phase == InstallPhase::Cancelling && resume_install_) {
    resume_install_ = false;
    if (submit(Job::Cancel) && screen_ == Screen::Transfer)
      redraw();
    return;
  }
  if (market_ready() && pending_valid_ && !install_running_ && resume_install_) {
    uint64_t user = 0, device = 0;
    install_binding_changed_ = !market_auth_binding(user, device) ||
                               !install_task_.belongs_to(user, device);
    if (install_binding_changed_) {
      resume_install_ = false;
      redraw();
    } else {
      install(pending_, install_task_.replace, true);
      if (!resume_install_ && screen_ == Screen::Transfer)
        redraw();
    }
    return;
  }
  if (detail_refresh_pending_ && screen_ == Screen::App && market_ready() &&
      (!board.NeedsHttpTransport() || !VoiceClient::Instance().Conversing()) &&
      submit(Job::AppDetail, &detail_)) {
    detail_refresh_pending_ = false;
    return;
  }
  if (market_ready() && screen_ == Screen::Store && !voice_view_ && !ota_check_requested_) {
    if (catalog_needed_)
      return;
#if XIAOKE_CARD_ARTWORK
    if (icon_retry_pending_ && !pending_valid_ && !voice_held_ && !input_in_progress() &&
        !VoiceClient::Instance().Conversing() && retry_catalog_icons())
      return;
#endif
  }
  if (market_ready() && !pending_valid_ && !install_running_ && !wifi_manager_portal_active() &&
      !VoiceClient::Instance().Conversing() && !voice_held_ &&
      (ota_check_requested_ ||
       (esp_timer_get_time() >= retry_ota_at_ &&
        ((!auto_checked_ && !idle_recheck_ && root_view() && !cleanup_) ||
         ((idle_recheck_ || (ota_version_[0] && strcmp(ota_version_, deferred_ota_version_))) &&
          idle_for_launcher_update())))) &&
      submit(Job::CheckOTA)) {
    return;
  }
#ifdef ESP_PLATFORM
  const bool glyph_transport_available = !VoiceClient::Instance().Conversing() ||
      (!board.NeedsHttpTransport() && voice_.listening);
  if (market_ready() && !install_running_ && !resume_install_ && !voice_held_ &&
      glyph_transport_available && esp_timer_get_time() >= title_glyph_retry_at_ &&
      title_glyphs::cache.pending().count && submit(Job::TitleGlyphs)) {
    return;
  }
#endif
  if (connected && esp_timer_get_time() >= retry_watch_at_ &&
      (access_ == terminal::Access::Unavailable ||
       (access_ == terminal::Access::Unregistered && !pair_code_[0]))) {
    pair_account();
  } else if (connected && access_ == terminal::Access::Unregistered &&
             esp_timer_get_time() >= retry_watch_at_) {
    xSemaphoreTake(worker_mutex_, portMAX_DELAY);
    if (active_ == Job::None && queued_ == Job::None &&
        finished_ == Job::None) {
      watch_bound_ = false;
      // Avoid concurrent HTTP on AT-only modems while a voice transport is
      // leased.
      watch_enabled_ = !voice_view_ || !board.NeedsHttpTransport();
#ifdef ESP_PLATFORM
      if (watch_enabled_)
        xTaskNotifyGive(worker_task_);
#endif
    }
    xSemaphoreGive(worker_mutex_);
  }
}

int ManagerUI::system_field_count() const {
#if defined(ESP_PLATFORM) || defined(XIAOKE_PREVIEW_DEVICE_FIXTURES)
  if (*lan_install::address()) return 5;
#endif
  return 4;
}

void ManagerUI::adjust_system_focus(int previous_fields) {
  // Adding/removing the LAN PIN must not move focus between Update and Wi-Fi setup.
  const int change = system_field_count() - previous_fields;
  if (!change || (screen_ != Screen::Info &&
      !(screen_ == Screen::Installed && local_only() && !cleanup_))) return;
  const int first = item_count() - system_item_count() + previous_fields;
  if (selected_ >= first || (change < 0 && selected_ == first - 1))
    selected_ += change;
  if (pointer_.InProgress()) pointer_.Cancel();
}

int ManagerUI::system_item_count() const {
  return system_field_count() + int(pending_valid_ || completed_valid_) + 1 +
         int(Board::GetInstance().SupportsWifiSetup());
}

ManagerUI::Action ManagerUI::system_action(int item) const {
  int offset = item - system_field_count();
  if (pending_valid_ || completed_valid_) {
    if (offset == 0) return Action::Transfer;
    --offset;
  }
  if (offset == 0) return Action::LauncherUpdate;
  if (offset == 1 && Board::GetInstance().SupportsWifiSetup()) return Action::WifiSetup;
  return Action::None;
}

int ManagerUI::item_count() const {
  // Cleanup uses a footer Back control with the same index on every input.
  const bool touch_back = Board::GetInstance().HasPointer() && !single_key();
  switch (screen_) {
  case Screen::Store:
    return std::max(1, candidates());
  case Screen::Installed: {
    const int apps = std::max(1, int(installed_.count));
    if (cleanup_) return apps + 1;
    return local_only() ? apps + system_item_count() : apps;
  }
  case Screen::Info:
    return system_item_count();
  case Screen::LauncherUpdate:
    return touch_back && !ota_prompt_ ? 1 : 2;
  case Screen::Registration:
    return 1;
  case Screen::App: {
    const bool local = app_registry_find(installed_, detail_.id);
    return 2 + (touch_back ? 0 : 1) + (local ? 2 : 0) +
           (market_ready() && detail_.sha256[0] &&
                    (!local ||
                     release_version::newer(
                         detail_.version,
                         app_registry_find(installed_, detail_.id)->version))
                ? 1
                : 0);
  }
  case Screen::Remove:
    return remove_pending_ ? 0 : 2;
  case Screen::Replace:
    return 2;
  case Screen::Transfer:
    if (awaiting_share_choice())
      return 4;
    if (completed_valid_)
      return touch_back ? 2 : 3;
    if (install_handoff_ || ((install_running_ || lan_waiting_) && is_local_install(pending_)))
      return 2;
    if (cancel_pending_ || (!pending_valid_ && !install_running_))
      return touch_back ? 1 : 2;
    if (install_running_ || resuming_install())
      return 3;
    if (is_local_install(pending_) && needs_space_ && install_task_.phase == InstallPhase::Space)
      return touch_back ? 3 : 4;
    if (install_binding_changed_ || install_task_.phase == InstallPhase::Cancelling)
      return touch_back ? 2 : 3;
    return (needs_space_ ? 5 : 4) - (touch_back ? 1 : 0);
  }
  return 1;
}
int ManagerUI::first_action() const {
  switch (screen_) {
  case Screen::App: return detail_.id[0] || detail_.description[0] ? 1 : 2;
  case Screen::Info: return system_field_count();
  case Screen::Transfer:
    return pending_valid_ && !completed_valid_ && !cancel_pending_ && !install_running_ && !resuming_install() &&
           !install_binding_changed_ && install_task_.phase != InstallPhase::Cancelling &&
           !market_ready() ? 2 : 1;
  default: return 0;
  }
}
ManagerUI::Action ManagerUI::action(int item) const {
  if (screen_ == Screen::Store || screen_ == Screen::Installed) {
    if (item < 0)
      return Action::None;
    if (screen_ == Screen::Store)
      return item < candidates() ? Action::App : Action::None;
    if (item < int(installed_.count))
      return Action::App;
    int system = item - std::max(1, int(installed_.count));
    if (system < 0) return Action::None;
    if (cleanup_) return Action::Back;
    return local_only() ? system_action(system) : Action::None;
  }
  if (screen_ == Screen::Info)
    return system_action(item);
  if (screen_ == Screen::LauncherUpdate) {
    if (item == 0)
      return ota_version_[0] ? Action::ConfirmLauncherUpdate : Action::CheckLauncherUpdate;
    return item == 1 ? Action::Back : Action::None;
  }
  if (screen_ == Screen::Registration)
    return item == 0 ? Action::Back : Action::None;
  if (screen_ == Screen::Remove)
    return remove_pending_ ? Action::None : item == 0 ? Action::Keep : Action::ConfirmRemove;
  if (screen_ == Screen::Replace)
    return item == 0 ? Action::Back : Action::ConfirmReplace;
  if (screen_ == Screen::Transfer) {
    if (awaiting_share_choice()) {
      if (item == 1) return Action::InstallWithoutSharing;
      if (item == 2) return Action::InstallWithSharing;
      return item == 3 ? Action::Cancel : Action::None;
    }
    if (completed_valid_)
      return item == 1 ? Action::Open : item == 2 ? Action::Back : Action::None;
    if (!item)
      return Action::None;
    if (install_handoff_ || ((install_running_ || lan_waiting_) && is_local_install(pending_)))
      return item == 1 ? Action::Back : Action::None;
    if (cancel_pending_ || (!pending_valid_ && !install_running_))
      return item == 1 ? Action::Back : Action::None;
    if (install_running_ || resuming_install())
      return item == 1 ? Action::Cancel : Action::Back;
    if (is_local_install(pending_) && needs_space_ && install_task_.phase == InstallPhase::Space)
      return item == 1 ? Action::Clean : item == 2 ? Action::Cancel : Action::Back;
    if (install_binding_changed_ || install_task_.phase == InstallPhase::Cancelling)
      return item == 1 ? Action::Cancel : Action::Back;
    return item == 1                   ? (market_ready() ? Action::Retry : Action::None)
           : item == 2                 ? Action::Cancel
           : item == 3 && needs_space_ ? Action::Clean
                                       : Action::Back;
  }
  if (screen_ == Screen::App) {
    if (item < 2)
      return Action::None;
    int n = 2;
    const auto *local = app_registry_find(installed_, detail_.id);
    if (local) {
      if (item == n++)
        return Action::Open;
      if (item == n++)
        return Action::Remove;
    }
    if (market_ready() && detail_.sha256[0] &&
        (!local || release_version::newer(detail_.version, local->version))) {
      if (item == n++)
        return Action::Install;
    }
    return Action::Back;
  }
  return Action::None;
}
void ManagerUI::system_text(int field, char *title, size_t title_size,
                            char *subtitle, size_t subtitle_size) const {
#if defined(ESP_PLATFORM) || defined(XIAOKE_PREVIEW_DEVICE_FIXTURES)
  if (field == 4 || (field == 1 && *lan_install::address())) {
    format_display(title, title_size, "%s", field == 4 ? "PIN" : "IP");
    format_display(subtitle, subtitle_size, "%s", field == 4 ? lan_install::pin() : lan_install::address());
    return;
  }
#endif
  const char *label = field == 0 ? "Base version" : field == 1 ? "Network"
                      : field == 2 ? "Available space" : "Registration";
  format_display(title, title_size, "%s", i18n_text(label));
  if (field == 2) {
    format_display(subtitle, subtitle_size, "%.1f MiB", free_bytes() / 1048576.0);
    return;
  }
  const bool connected = Board::GetInstance().NetworkConnected();
  const char *value = field == 0 ? esp_app_get_description()->version
                      : field == 1 ? i18n_text(connected ? "Connected" :
                                             network_starting_ ? "Connecting..." : "Offline")
                      : connected && pair_code_[0] ? pair_code_
                      : i18n_text(access_status(connected));
  format_display(subtitle, subtitle_size, "%s", value);
}

void ManagerUI::item_text(int item, char *title, size_t title_size,
                          char *subtitle, size_t subtitle_size,
                          bool *localized_title) const {
  title[0] = subtitle[0] = 0;
  if (localized_title)
    *localized_title = false;
  auto set = [&](const char *name, const char *hint = "", bool localized = true) {
    format_display(title, title_size, "%s", localized ? i18n_text(name) : name);
    format_display(subtitle, subtitle_size, "%s", hint);
    if (localized_title)
      *localized_title = localized;
  };
  const auto a = action(item);
  if (a == Action::Transfer) {
    set("View installation");
    installation_summary(subtitle, subtitle_size);
  } else if (a == Action::LauncherUpdate) {
    set("Launcher update");
  } else if (a == Action::WifiSetup) {
    set("Change Wi-Fi");
  } else if (a == Action::CheckLauncherUpdate) {
    set("Check for updates");
  } else if (a == Action::ConfirmLauncherUpdate) {
    set("Update Base");
  } else if (a == Action::App) {
    if (screen_ == Screen::Installed) {
      const auto &app = installed_.apps[item];
      format_display(title, title_size, "%s", app.name[0] ? app.name : app.id);
      format_display(subtitle, subtitle_size, "%s",
                     pending_valid_ && !strcmp(app.id, pending_.id) &&
                             !manager_->app_startable(app.label)
                         ? i18n_text("App unavailable. Check installation")
                         : installed_summaries_[item]);
    } else if (voice_view_) {
      const auto &app = voice_.entries[item];
      format_display(title, title_size, "%d. %s", item + 1, app.name);
      if (app.publisher[0] && app.summary[0])
        format_display(subtitle, subtitle_size, "%s · %s", app.publisher, app.summary);
      else if (app.publisher[0])
        format_display(subtitle, subtitle_size, "%s", app.publisher);
      else
        format_display(subtitle, subtitle_size, "%s", app.summary);
    } else {
      const auto &app = index_.apps[item];
      format_display(title, title_size, "%s", app.name);
      if (app.publisher[0] && app.description[0])
        format_display(subtitle, subtitle_size, "%s · %s", app.publisher, app.description);
      else if (app.publisher[0])
        format_display(subtitle, subtitle_size, "%s", app.publisher);
      else
        format_display(subtitle, subtitle_size, "%s", app.description);
    }
  } else if (a == Action::Back)
    set("Back");
  else if (a == Action::Open)
    set("Open");
  else if (a == Action::Remove)
    set("Remove");
  else if (a == Action::Install) {
    if (app_registry_find(installed_, detail_.id))
      set("Update app", detail_.version);
    else
      set("Install app");
  } else if (a == Action::Keep)
    set("Keep app", remove_.name);
  else if (a == Action::ConfirmRemove)
    set("Confirm remove", remove_.name);
  else if (a == Action::ConfirmReplace)
    set("Update app", detail_.name);
  else if (a == Action::InstallWithoutSharing)
    set("Install without sharing");
  else if (a == Action::InstallWithSharing)
    set("Share and install");
  else if (a == Action::Retry)
    set(install_task_.phase == InstallPhase::Replace ? "Update app" : "Retry download",
        pending_.name);
  else if (a == Action::Cancel)
    set("Cancel installation", pending_.name);
  else if (a == Action::Clean)
    set("Free up space");
  else if (screen_ == Screen::App) {
    if (item == 0) {
      format_display(title, title_size, "%s", detail_.name);
      if (detail_.publisher[0])
        format_display(subtitle, subtitle_size, "%s · %s", detail_.version, detail_.publisher);
      else
        format_display(subtitle, subtitle_size, "%s", detail_.version);
    }
    else
      set("About this app",
          detail_.description[0] ? detail_.description : i18n_text("Installed"));
  } else if (screen_ == Screen::Transfer)
    set(pending_.name, transfer_status_, false);
  else if (screen_ == Screen::Installed && item >= std::max(1, int(installed_.count))) {
    system_text(item - std::max(1, int(installed_.count)), title, title_size, subtitle, subtitle_size);
  } else if (screen_ == Screen::Store || screen_ == Screen::Installed) {
    set(screen_ == Screen::Installed               ? (cleanup_ ? "No apps to remove" : "No installed apps")
        : voice_view_ || total_known_              ? "No matching apps"
        : !Board::GetInstance().NetworkConnected() ? (network_starting_ ? "Connecting..." : "Market offline")
        : access_ == terminal::Access::Unregistered ? "Register to use the market"
        : access_ != terminal::Access::Registered   ? access_status(true)
        : catalog_loading_ || catalog_needed_      ? "Loading apps"
                                                   : "Market unavailable");
  } else if (screen_ == Screen::Info)
    system_text(item, title, title_size, subtitle, subtitle_size);
  // A 32-pixel panel has two lines in total. Combine informational app /
  // status text, while preserving an action's exact translated label so the
  // renderer can choose its compact variant within the same selected row.
  if (base_ui::layout(Board::GetInstance()).height <= 40 && subtitle[0] &&
      a == Action::None && screen_ != Screen::Store) {
    const size_t used = strlen(title);
    if (used < title_size)
      format_display(title + used, title_size - used, ": %s", subtitle);
    subtitle[0] = 0;
    if (localized_title)
      *localized_title = false;
  }
  text_metrics::trim_invalid_tail(title);
  text_metrics::trim_invalid_tail(subtitle);
}
const char *ManagerUI::list_notice(const base_ui::Layout &layout) const {
  if (network_after_job_)
    return i18n_text("Waiting to open Wi-Fi setup. Back to cancel");
  if (screen_ == Screen::Installed && installed_.count && !Board::GetInstance().NetworkConnected())
    return i18n_text(network_starting_ ? "Connecting..." :
                     layout.width <= 72 ? "Offline" :
                     layout.height <= 90 ? "Available offline" : "Offline: installed apps");
  if (status_[0] && ((screen_ == Screen::Installed && installed_.count) ||
                     (screen_ == Screen::Store && candidates())))
    return status_;
  return nullptr;
}
const char *ManagerUI::list_header_notice(const base_ui::Layout &layout) const {
  const auto &board = Board::GetInstance();
  return board.HasPointer() && root_view() && (layout.height > 90 || !local_only()) && !network_after_job_
      ? nullptr : list_notice(layout);
}
void ManagerUI::set_status(const char *text, base_ui::StatusTone tone) {
  format_display(status_, sizeof(status_), "%s", text);
  status_tone_ = tone;
}
bool ManagerUI::update_install_notice() {
  auto &board = Board::GetInstance();
  const bool compact_core = pending_.is_base && board.DisplayWidth() <= 128 && board.DisplayHeight() <= 64;
  const bool compact_share = wifi_share_notice_ && (board.DisplayHeight() <= 40 || board.DisplayWidth() <= 72);
  if (screen_ != Screen::Transfer || !install_running_ || cancel_pending_ ||
      network_after_job_ || install_binding_changed_ ||
      (!compact_core && !compact_share)) {
    const bool changed = install_notice_ != InstallNotice::Inactive;
    install_notice_since_ = -1;
    install_notice_ = InstallNotice::Inactive;
    return changed;
  }
  const int64_t now = esp_timer_get_time();
  if (install_notice_since_ < 0)
    install_notice_since_ = now;
  const auto step = board.AllowsTextAnimation() ? (now - install_notice_since_) / 3000000 : 0;
  // Alternate copy in the same slot while keeping the controls in place.
  const InstallNotice core_notices[]{InstallNotice::Power, InstallNotice::Progress,
                                     InstallNotice::Apps, InstallNotice::Pairing};
  const auto next = compact_core ? core_notices[step % 4]
      : step % 2 ? InstallNotice::Progress : InstallNotice::Sharing;
  const bool changed = next != install_notice_;
  install_notice_ = next;
  return changed;
}

void ManagerUI::redraw() {
  title_glyphs::cache.clear_pending();
  visible_install_task = screen_ == Screen::Transfer && pending_valid_ ? install_task_key(pending_) : 0;
  base_ui::column_key_press_feedback = {};
  update_install_notice();
  auto &board = Board::GetInstance();
  // Preserve the transfer handoff frame, with input blocked like any other startup.
  if (starting_ && screen_ != Screen::Transfer) {
    base_ui::message(board, i18n_text("XIAOKE"),
                     i18n_text(!board.NetworkConnected() ? "Connecting..." :
                               ota_check_requested_ ? "Check for updates" : "Checking registration"),
                     "", "", "", false, true, true, base_ui::StatusTone::Notice, startup_motion_);
    return;
  }
  const bool can_speak = market_ready() && VoiceClient::Instance().Available();
  auto layout = base_ui::layout(board);
  layout.countdown_seconds = auto_open_seconds_;
  char auto_open_notice[96]{};
  const bool compact_auto_open = auto_open_seconds_ && layout.height <= 90;
  if (auto_open_seconds_) {
    const char *key = !compact_auto_open ? "Auto-open in %d s"
                      : layout.width > 90 ? "Open in %d s" : "%ds";
    format_display(auto_open_notice, sizeof(auto_open_notice),
                   i18n_text(key), auto_open_seconds_);
  }
  const bool status_footer = voice_status_footer();
  layout.touch_status = status_footer && board.HasPointer();
  const bool use_navigation_footer = root_view() && !network_after_job_ && !board.HasPointer() &&
      (status_footer || (screen_ == Screen::Installed && layout.height > 90));
  if (status_footer && voice_.status[0] &&
      (VoiceClient::Instance().Conversing() || voice_feedback_until_ > esp_timer_get_time())) {
    layout.footer_notice = voice_.text[0] ? voice_.text : i18n_text(voice_.status);
    layout.notice_replaces_navigation = use_navigation_footer;
    if (!use_navigation_footer && !layout.touch_status)
      layout.height -= base_ui::kNoticeFooterHeight;
  }
  if (reading_) {
    char body[320];
    app_detail_text(body, sizeof(body));
    const CardIcon *art = nullptr;
#if XIAOKE_CARD_ARTWORK
    art = &detail_icon_;
#endif
    base_ui::read_text(board, detail_.name, body, reading_offset_, can_speak, &layout, detail_.version, art);
    return;
  }
  selected_ = std::clamp(selected_, 0, std::max(0, item_count() - 1));
  const bool info = screen_ == Screen::Info && base_ui::action_screen_info(layout);
  const bool launcher_update = screen_ == Screen::LauncherUpdate;
  if (screen_ == Screen::App || screen_ == Screen::Remove || screen_ == Screen::Replace ||
      screen_ == Screen::Transfer || screen_ == Screen::Registration || info || launcher_update) {
    const bool app = screen_ == Screen::App, transfer = screen_ == Screen::Transfer;
    const bool resuming = transfer && resuming_install();
    const bool reader_link = app && first_action() == 1 && base_ui::detail_reader_link(layout);
    const int first = reader_link ? 2 : first_action();
    const int count = std::max(0, item_count() - first);
    if (transfer || (info && count))
      selected_ = std::max(first, selected_);
    base_ui::ActionLabel buttons[5];
    const bool share_choice = transfer && awaiting_share_choice();
    const bool replace = screen_ == Screen::Replace;
    const bool remove = screen_ == Screen::Remove || replace;
    const bool removing = screen_ == Screen::Remove && remove_pending_;
    const bool confirmation = (remove && !removing) || share_choice || (launcher_update && ota_prompt_);
    const bool busy = removing || (transfer && (install_running_ || cancel_pending_ || resuming));
    using Tone = base_ui::StatusTone;
    const auto installation_tone = completed_valid_ ? Tone::Success
        : install_running_ || cancel_pending_ || resuming ? Tone::Notice
        : needs_space_ || install_binding_changed_ || access_ != terminal::Access::Registered
          || !board.NetworkConnected() || !transfer_status_[0] ? Tone::Warning : Tone::Failure;
    const bool compact_share_choice = share_choice && (layout.width <= 96 || layout.height <= 40);
    char shared_fields[160]{}, remaining_fields[160]{};
    if (share_choice)
      share_labels(settings_share_fields(pending_.nvs), compact_share_choice,
                   layout.width <= 72 ? 2 : 4, shared_fields, remaining_fields);
    const char *title = app ? detail_.name
        : replace ? i18n_text("Update app") : remove ? i18n_text("Remove")
        : share_choice ? compact_share_choice ? shared_fields : i18n_text("Share Launcher settings?")
        : transfer ? i18n_text(completed_valid_ ? "Installed"
                                 : cancel_pending_ && layout.height > 90 ? "Cancelling installation"
                                 : busy ? (pending_.is_base ? "Update Base" : "Installing") : "Installation paused")
        : i18n_text(info ? "System information" : launcher_update ? "Launcher update" : "Register device");
    char target_label[112]{};
    const char *confirmation_summary = nullptr;
    if (share_choice && !compact_share_choice)
      confirmation_summary = pending_.name;
    else if (remove) {
      const char *name = replace ? detail_.name : remove_.name;
      const char *version = replace ? detail_.version : remove_.version;
      format_display(target_label, sizeof(target_label), "%s%s%s", name, *version ? " · " : "", version);
      if (replace)
        confirmation_summary = detail_.description;
      else if (const auto *installed = app_registry_find(installed_, remove_.id))
        confirmation_summary = installed_summaries_[installed - installed_.apps];
    }
    const char *first_line = launcher_update ? ota_version_
                            : app ? detail_.version : remove ? target_label
                            : share_choice ? compact_share_choice ? remaining_fields : shared_fields
                            : transfer ? pending_.name : info ? nullptr : pair_code_;
    const bool registering = screen_ == Screen::Registration;
    const bool checking = registering && pair_checking_ && !pair_code_[0];
    const char *action_status = launcher_update ? (ota_status_ ? ota_status_ : "")
        : removing ? i18n_text("Please wait")
        : network_after_job_ ? i18n_text("Waiting to open Wi-Fi setup. Back to cancel")
        : share_choice ? ""
        : info && count ? ""
        : replace ? i18n_text(kInstallReplaceRequired)
        : transfer && cancel_pending_ ? (layout.height <= 90 ? i18n_text("Cancelling installation") : "")
        : transfer && install_binding_changed_ && !completed_valid_ &&
              !is_local_install(pending_)
            ? i18n_text("Registration changed. Cancel installation")
        : transfer && first == 2
            ? i18n_text(access_status(board.NetworkConnected()))
        : resuming ? i18n_text("Waiting to resume installation")
        : registering && pair_checking_ ? i18n_text("Checking registration")
        : transfer ? transfer_status_ : status_;
    char app_identity[320]{};
    if (app)
      app_detail_text(app_identity, sizeof(app_identity));
    const char *wifi_notice = transfer && install_running_ && !cancel_pending_ &&
        !network_after_job_ && !install_binding_changed_ && wifi_share_notice_
        ? i18n_compact(i18n_text(wifi_share_notice_ == (kShareWifiName | kShareWifiPassword)
                             ? "Share Wi-Fi name and password" : wifi_share_notice_ == kShareWifiPassword
                             ? "Share Wi-Fi password" : "Share Wi-Fi name")) : nullptr;
    const bool compact_notice = install_notice_ != InstallNotice::Inactive;
    const char *second = app ? app_identity : confirmation ? confirmation_summary
        : wifi_notice && !compact_notice ? wifi_notice
        : !registering || !pair_code_[0] ? nullptr
        : i18n_text("Community > My devices > Register device");
    base_ui::InfoField information[6];
    int info_count = 0;
    if (info) {
      const int system_fields = system_field_count();
      for (; info_count < system_fields; ++info_count) {
        auto &field = information[info_count];
        item_text(info_count, field.label, sizeof(field.label), field.value, sizeof(field.value));
        // Build identifiers can be long. Fit the version in its own value
        // column without shrinking labels and actions across the screen.
        field.fit_value = info_count == 0;
#if defined(ESP_PLATFORM) || defined(XIAOKE_PREVIEW_DEVICE_FIXTURES)
        field.fit_value |= info_count == 1 && *lan_install::address();
#endif
      }
      if (pending_valid_ || completed_valid_) {
        auto &field = information[info_count++];
        format_display(field.label, sizeof(field.label), "%s", i18n_text("Current installation"));
        installation_summary(field.value, sizeof(field.value), false);
        field.supporting = pending_.name;
        field.tone = installation_tone;
      }
    }
    for (int i = 0; i < count; ++i) {
      char subtitle[128];
      item_text(first + i, buttons[i].text, sizeof(buttons[i].text), subtitle, sizeof(subtitle));
      using Style = base_ui::ActionStyle;
      const auto a = action(first + i);
      buttons[i].attention = a == Action::LauncherUpdate && ota_version_[0];
      buttons[i].style = a == Action::ConfirmRemove || a == Action::ConfirmReplace ? Style::ConfirmRemove
          : a == Action::Remove ? Style::Destructive
          : a == Action::Cancel ? Style::Cancel
          : a == Action::Back ? Style::Back
          : a == Action::Open || a == Action::Install || a == Action::ConfirmLauncherUpdate ||
            a == Action::Retry || a == Action::Keep || a == Action::InstallWithoutSharing
              ? Style::Primary : Style::Secondary;
    }
    const char *favorite = app && board.HasPointer() && market_ready() && layout.width >= 96
                           ? i18n_text(detail_.favorited ? "Unsave" : "Save") : nullptr;
    if (remove && confirmation && board.HasPointer() && base_ui::touch_toolbar(layout)) {
      base_ui::render_remove_dialog(board, title, first_line,
                                    *action_status ? action_status : confirmation_summary, buttons,
                                    physical_focus_ ? selected_ : -1,
                                    !*action_status ? Tone::Neutral : replace ? Tone::Warning : status_tone_);
      return;
    }
#ifdef CONFIG_XIAOKE_LAB_DIAGNOSTICS
    const bool capture = transfer && lab_begin_transfer_frame(
        layout.y + layout.items.header, layout.y + layout.height - layout.items.footer);
#endif
    const char *notice = install_notice_ == InstallNotice::Power ? i18n_text("Keep power on")
                        : install_notice_ == InstallNotice::Apps ? i18n_text("Apps kept")
                        : install_notice_ == InstallNotice::Pairing ? i18n_text("Pairing kept")
                        : install_notice_ == InstallNotice::Sharing ? wifi_notice : nullptr;
    char short_stage[96]{};
    const char *update_copy = notice ? notice : action_status;
    if (compact_notice && !notice) {
      if (displayed_percent_ < 0) {
        update_copy = i18n_compact(action_status);
      } else {
        for (const char *key : {"Downloading / verifying", "Verify package", "Prepare storage", "Install app"}) {
          const char *stage = i18n_text(key);
          const size_t length = strlen(stage);
          if (strncmp(action_status, stage, length) == 0 && action_status[length] == ' ') {
            format_display(short_stage, sizeof(short_stage), "%s %d%%", i18n_compact(stage), displayed_percent_);
            update_copy = short_stage;
            break;
          }
        }
      }
    }
    const bool copy_in_header = compact_notice && layout.height <= 40;
    const char *render_title = copy_in_header ? update_copy
        : compact_notice && pending_.is_base ? i18n_compact(i18n_text("Update Base")) : title;
    base_ui::render_actions(board, render_title,
                            compact_notice ? nullptr : first_line, second,
                            copy_in_header ? nullptr : update_copy, buttons, count,
                            board.HasPointer() && base_ui::touch_toolbar(layout) && !physical_focus_
                                ? -1 : selected_ - first,
                            can_speak && !removing, app, favorite,
                            removing ? removal_percent_ :
                                transfer && install_running_ && !cancel_pending_ && !notice ? displayed_percent_ : -1,
                            info ? information : nullptr, info_count,
                            busy ? base_ui::TaskView::Running : confirmation ? base_ui::TaskView::Confirmation
                                   : transfer ? base_ui::TaskView::Result
                                                                       : base_ui::TaskView::None,
                            checking,
#if XIAOKE_CARD_ARTWORK
                            app ? &detail_icon_ : nullptr,
#else
                            nullptr,
#endif
                            reader_link ? i18n_compact(i18n_text("About this app")) : nullptr,
                            reader_link && selected_ == 1 && (!board.HasPointer() || physical_focus_),
                            registering, root_view() && !network_after_job_, &layout,
                            transfer && install_running_ && install_handoff_ && !notice, -1,
                            transfer ? installation_tone : replace ? Tone::Warning : status_tone_,
                            registering && access_ == terminal::Access::Unregistered &&
                                board.NetworkConnected() && (!pair_expiry_ || esp_timer_get_time() < pair_expiry_)
                                ? PLATFORM_BASE_URL : nullptr, pair_expires_at_);
#ifdef CONFIG_XIAOKE_LAB_DIAGNOSTICS
    if (capture)
      lab_finish_transfer_frame();
#endif
    return;
  }
  const char *heading =
      screen_ == Screen::Store
          ? (voice_view_ ? "Search results" : terminal::column_title(column_))
      : screen_ == Screen::Installed ? (cleanup_ ? "Free up space" : "XIAOKE")
                                     : "System information";
  const bool store = screen_ == Screen::Store;
  const bool installed = screen_ == Screen::Installed;
  const int batch = store ? (voice_view_ ? voice_page_size() : catalog_page_size()) : 0;
  const int batch_number = store ? (voice_view_ ? voice_.page : page_) : 1;
  const int total_apps = store ? (voice_view_ ? voice_.total : total_known_ ? int(index_.total) : -2)
                               : installed ? int(installed_.count) : -1;
  const bool loading = store && !voice_view_ && market_ready() &&
      (catalog_loading_ || catalog_needed_) &&
      (!candidates() || !strcmp(status_, i18n_text("Loading apps")));
  const bool repeated_empty_status = store && !candidates() &&
      !strcmp(status_, i18n_text("Market unavailable"));
  const char *notice = list_notice(layout);
  layout.inline_tone = notice == status_ ? status_tone_ : base_ui::StatusTone::Notice;
  if (auto_open_seconds_ && !compact_auto_open && !layout.footer_notice) {
    layout.footer_notice = auto_open_notice;
    layout.notice_replaces_navigation = !board.HasPointer();
  } else if (use_navigation_footer && notice && !layout.footer_notice) {
    layout.footer_notice = notice;
    layout.notice_replaces_navigation = true;
  }
  const char *header_status = compact_auto_open ? auto_open_notice
                              : use_navigation_footer ? nullptr : list_header_notice(layout);
  if (screen_ != Screen::Info)
    layout = base_ui::catalog_layout(layout, board,
                                    header_status, root_view(), can_speak);
  if (cleanup_)
    layout = base_ui::cleanup_layout(layout);
  const bool list_has_return = single_key() && action(item_count() - 1) == Action::Back;
  const bool hide_header_back = (root_view() && !network_after_job_) ||
                                list_has_return;
  const int rows = layout.capacity();
  list_rows_ = rows;
  const int last_row = item_count() - 1 - int(cleanup_);
  scroll_ = std::max(0, std::min(selected_, last_row)) / rows * rows;
  const char *footer_status = repeated_empty_status || loading || (layout.touch_status && layout.footer_notice) ? ""
      : layout.touch_status && notice && !network_after_job_ ? notice
      : notice == status_ ? "" : status_;
  base_ui::render(
      board, i18n_text(heading), footer_status, selected_, item_count(), scroll_,
      [&](int i, base_ui::Row *row) {
        item_text(i, row->title, sizeof(row->title), row->subtitle,
                  sizeof(row->subtitle), &row->localized_title);
        row->selected = (!board.HasPointer() || physical_focus_ || auto_open_seconds_) && i == selected_;
        const auto row_action = action(i);
        row->interactive = row_action != Action::None;
        row->attention = row_action == Action::LauncherUpdate && ota_version_[0];
#ifdef XIAOKE_PREVIEW_ELEMENTS
        switch (row_action) {
        case Action::Back: row->preview_role = "list-back"; break;
        case Action::Transfer: row->preview_role = "list-transfer"; break;
        case Action::WifiSetup: row->preview_role = "list-network"; break;
        case Action::LauncherUpdate: row->preview_role = "launcher-update"; break;
        default: break;
        }
#endif
        row->placeholder = i == 0 && ((installed && !installed_.count) || (store && !candidates()));
        if (row_action == Action::App) {
          const char *id = installed ? installed_.apps[i].id
                           : voice_view_ ? voice_.entries[i].id : index_.apps[i].id;
          row->app = true;
#if XIAOKE_CARD_ARTWORK
          row->art = list_icon(i);
#endif
          if (store && app_registry_find(installed_, id)) {
            const size_t used = strlen(row->subtitle);
            format_display(row->subtitle + used, sizeof(row->subtitle) - used, "%s%s",
                           used ? " · " : "", i18n_text("Installed"));
            text_metrics::trim_invalid_tail(row->subtitle);
          }
        }
      },
      can_speak, total_apps, board.HasPointer() ? hide_header_back : root_view(),
      action(selected_) == Action::App ? (batch_number - 1) * batch + selected_ + 1 : 0,
      true, loading, header_status, &layout,
      VoiceClient::Instance().Conversing());
  if (voice_view_ && screen_ == Screen::Store)
    VoiceClient::Instance().Displayed(voice_.revision);
}
void ManagerUI::app_detail_text(char *out, size_t capacity) const {
  format_display(out, capacity, "%s%s%s%s%s", detail_.description,
                 detail_.description[0] ? "\n" : "", detail_.publisher,
                 detail_.publisher[0] ? "\n" : "", detail_.id);
}
void ManagerUI::choose() {
  if (starting_) return;
  voice_start_pending_ = false;
  if (!worker_mutex_)
    return;
  if (reading_) {
    if (single_key())
      reading_ = false;
    return;
  }
  if (screen_ == Screen::App && selected_ == 1 && first_action() == 1) {
    reading_ = true;
    reading_offset_ = 0;
    return;
  }
  const auto a = action(selected_);
  const int app_index = selected_;
  if (a == Action::Transfer) {
    enter_transfer();
    return;
  }
  if (a == Action::WifiSetup) {
    request_network();
    return;
  }
  if (a == Action::LauncherUpdate) {
    show_launcher_update(false);
    return;
  }
  if (a == Action::CheckLauncherUpdate || a == Action::ConfirmLauncherUpdate) {
    request_launcher_update(a == Action::ConfirmLauncherUpdate);
    return;
  }
  if (a == Action::App) {
    if (cleanup_) {
      removal_selection_ = selected_;
      remove_ = installed_.apps[app_index];
      navigate(Screen::Remove);
      return;
    }
    if (screen_ == Screen::Installed && local_only()) {
      const auto &local = installed_.apps[app_index];
      if (pending_valid_ && !strcmp(local.id, pending_.id) &&
          !manager_->app_startable(local.label))
        enter_transfer();
      else
        open_app(local.id);
      return;
    }
    origin_ = screen_;
    app_origin_selected_ = selected_;
    if (pending_valid_) {
      const bool local = screen_ == Screen::Installed;
      const char *id = local ? installed_.apps[app_index].id
                           : voice_view_ ? voice_.entries[app_index].id
                                     : index_.apps[app_index].id;
      if (!strcmp(id, pending_.id) &&
          (!local || !manager_->app_startable(installed_.apps[app_index].label))) {
        enter_transfer();
        return;
      }
    }
#if XIAOKE_CARD_ARTWORK
    const auto *art = list_icon(app_index);
    detail_icon_ = art ? *art : CardIcon{};
#endif
    if (screen_ == Screen::Installed) {
      detail_ = ManifestApp{};
      const auto &local = installed_.apps[app_index];
      snprintf(detail_.id, sizeof(detail_.id), "%s", local.id);
      snprintf(detail_.name, sizeof(detail_.name), "%s", local.name);
      snprintf(detail_.version, sizeof(detail_.version), "%s", local.version);
      snprintf(detail_.description, sizeof(detail_.description), "%s", installed_summaries_[app_index]);
      snprintf(detail_.publisher, sizeof(detail_.publisher), "%s", installed_publishers_[app_index]);
      navigate(Screen::App);
      advance_view();
      detail_refresh_pending_ = true;
    } else if (voice_view_) {
      const auto &v = voice_.entries[app_index];
      detail_ = ManifestApp{};
      snprintf(detail_.id, sizeof(detail_.id), "%s", v.id);
      snprintf(detail_.name, sizeof(detail_.name), "%s", v.name);
      snprintf(detail_.version, sizeof(detail_.version), "%s", v.version);
      snprintf(detail_.publisher, sizeof(detail_.publisher), "%s", v.publisher);
      snprintf(detail_.sha256, sizeof(detail_.sha256), "%s", v.sha);
      snprintf(detail_.board, sizeof(detail_.board), "%s", Board::GetInstance().name());
      snprintf(detail_.description, sizeof(detail_.description), "%s", v.summary);
      detail_.favorited = v.favorited;
      text_metrics::trim_invalid_tail(detail_.description);
      navigate(Screen::App);
    } else {
      detail_ = index_.apps[app_index];
      navigate(Screen::App);
    }
  } else if (a == Action::Open)
    open_app(screen_ == Screen::Transfer && completed_valid_ ? pending_.id
                                                             : detail_.id);
  else if (a == Action::Install)
    install(detail_);
  else if (a == Action::ConfirmReplace)
    install(detail_, true);
  else if (a == Action::InstallWithoutSharing || a == Action::InstallWithSharing) {
    const uint8_t fields = a == Action::InstallWithSharing ? settings_share_fields(pending_.nvs) : 0;
    install(pending_, false, false, InstallTask::kShareChoiceRecorded | fields);
  }
  else if (a == Action::Remove) {
    const auto *app = app_registry_find(installed_, detail_.id);
    if (app) {
      remove_ = *app;
      navigate(Screen::Remove);
    }
  } else if (a == Action::Keep)
    back();
  else if (a == Action::ConfirmRemove) {
    ManifestApp app{};
    snprintf(app.id, sizeof(app.id), "%s", remove_.id);
    remove_pending_ = submit(Job::Remove, &app);
    if (!remove_pending_)
      set_status(i18n_text("Please wait"));
    redraw();
  } else if (a == Action::Back)
    back();
  else if (a == Action::Retry) {
    if (pending_valid_)
      install(pending_);
  } else if (a == Action::Cancel)
    cancel_install();
  else if (a == Action::Clean) {
    cleanup_ = true;
    if (!installed_registry_loaded_)
      refresh_installed();
    navigate(Screen::Installed);
  }
}
void ManagerUI::back() {
  if (starting_) return;
  voice_start_pending_ = false;
  if (screen_ == Screen::Remove && remove_pending_)
    return;
  open_after_job_[0] = 0;
  if (network_after_job_) {
    network_after_job_ = false;
    return;
  }
  if (reading_) {
    reading_ = false;
    return;
  }
  primary_click_.Cancel();
  if (screen_ == Screen::App) {
    detail_refresh_pending_ = false;
    screen_ = origin_;
    selected_ = app_origin_selected_;
    scroll_ = 0;
  } else if (screen_ == Screen::LauncherUpdate) {
    if (ota_prompt_ && ota_version_[0]) {
      // Declining applies to this version for the current boot. A later
      // release is still eligible, and manual installation stays available.
      snprintf(deferred_ota_version_, sizeof(deferred_ota_version_), "%s", ota_version_);
      idle_recheck_ = true;
    }
    last_input_ = esp_timer_get_time();
    restore_flow(ota_origin_, ota_selection_, &ota_focus_);
  } else if (screen_ == Screen::Registration)
    restore_flow(registration_origin_, registration_selection_, &registration_focus_);
  else if (screen_ == Screen::Replace)
    navigate(Screen::Transfer);
  else if (screen_ == Screen::Remove)
    restore_flow(cleanup_ ? Screen::Installed : Screen::App, cleanup_ ? removal_selection_ : 2);
  else if (screen_ == Screen::Installed && cleanup_) {
    cleanup_ = false;
    navigate(Screen::Transfer);
    selected_ = first_action();
  } else if (screen_ == Screen::Transfer)
    restore_flow(transfer_origin_, transfer_selection_, &transfer_focus_);
  else if (voice_view_)
    leave_results();
  else if (screen_ == Screen::Installed && local_only())
    status_[0] = 0;
  if (favorites_changed_ && screen_ == Screen::Store) {
    favorites_changed_ = false;
    desired_page_ = 1;
    fetch_page(1, true);
  }
  publish_context();
}
void ManagerUI::switch_page(int direction) {
  if (starting_) return;
  if (!root_view() || local_only())
    move(direction);
  else {
    constexpr int pages = int(terminal::Column::Count);
    select_column(terminal::Column((int(column_) + direction + pages) % pages));
    redraw();
  }
}
void ManagerUI::move(int direction) {
  if (starting_) return;
  voice_start_pending_ = false;
  open_after_job_[0] = 0;
  primary_click_.Cancel();
  if (reading_) {
    const int limit = base_ui::reading_limit();
    if (single_key() && reading_offset_ >= limit && direction > 0) {
      reading_ = false;
      redraw();
      return;
    }
    reading_offset_ = std::clamp(reading_offset_ + direction, 0, limit);
    redraw();
    return;
  }
  if (screen_ == Screen::Store && market_ready()) {
    if (voice_view_) {
      if (direction > 0 && selected_ == voice_.count - 1 &&
          voice_.has_more) {
        fetch_page(voice_.page + 1, true);
        return;
      }
      if (direction < 0 && selected_ == 0 && voice_.page > 1) {
        previous_page_ = true;
        fetch_page(voice_.page - 1, true);
        return;
      }
    } else {
      if (direction > 0 && selected_ == index_.count - 1 &&
          index_.has_more) {
        previous_page_ = false;
        fetch_page(page_ + 1, true);
        redraw();
        return;
      }
      if (direction < 0 && selected_ == 0 && page_ > 1) {
        previous_page_ = true;
        fetch_page(page_ - 1, true);
        redraw();
        return;
      }
    }
  }
  const int total = item_count();
  const int first = std::min(screen_ == Screen::Info &&
                                !base_ui::action_screen_info(base_ui::layout(Board::GetInstance()))
                            ? 0 : first_action(), total - 1);
  const int count = total - first;
  selected_ = selected_ < first ? (direction > 0 ? first : total - 1)
                                : first + (selected_ - first + count + direction) % count;
  base_ui::reset_text_pages();
  redraw();
}

uint32_t ManagerUI::selected_target() const {
  uint32_t key = (unsigned(screen_) + 1) * 16777619u;
  const auto a = action(selected_);
  key = (key ^ unsigned(a)) * 16777619u;
  key = (key ^ unsigned(selected_)) * 16777619u;
  const char *id = "";
  if (a == Action::App) {
    if (screen_ == Screen::Installed)
      id = installed_.apps[selected_].id;
    else
      id = voice_view_ ? voice_.entries[selected_].id : index_.apps[selected_].id;
  } else if (a == Action::Transfer || screen_ == Screen::Transfer)
    id = pending_.id;
  else if (screen_ == Screen::App || screen_ == Screen::Replace)
    id = detail_.id;
  else if (screen_ == Screen::Remove)
    id = remove_.id;
  for (; *id; ++id)
    key = (key ^ uint8_t(*id)) * 16777619u;
  return key;
}
ManagerUI::TapTarget ManagerUI::pointer_target(int x, int y) const {
  const auto &board = Board::GetInstance();
  auto l = base_ui::layout(board);
  const bool action_screen = screen_ == Screen::App || screen_ == Screen::Remove ||
                             screen_ == Screen::Replace ||
                             screen_ == Screen::LauncherUpdate ||
                             screen_ == Screen::Transfer || screen_ == Screen::Registration ||
                             (screen_ == Screen::Info && base_ui::action_screen_info(l));
  const bool browse = !reading_ && !action_screen;
  const bool can_speak = market_ready() && VoiceClient::Instance().Available();
  if (browse && screen_ != Screen::Info)
    l = base_ui::catalog_layout(l, board,
                                list_header_notice(l), root_view(), can_speak);
  if (!base_ui::Box{l.x, l.y, l.width, l.height}.contains(x, y))
    return {Tap::Outside};
  const bool cleanup = browse && cleanup_;
  if (cleanup) {
    l = base_ui::cleanup_layout(l);
    if (base_ui::cleanup_control_box(l, can_speak).contains(x, y))
      return {Tap::Item, item_count() - 1};
    if (can_speak && base_ui::cleanup_control_box(l, true, true).contains(x, y))
      return {Tap::Voice};
  }
  if ((screen_ == Screen::Remove || screen_ == Screen::Replace) && base_ui::touch_toolbar(l)) {
    if (remove_pending_) return {Tap::None};
    for (int i = 0; i < 2; ++i)
      if (base_ui::remove_action_box(l, i).contains(x, y))
        return {Tap::Item, i};
    return {Tap::None};
  }
  if (screen_ == Screen::App && !reading_ && market_ready() &&
      base_ui::action_favorite_box(l, l.width >= 96).contains(x, y))
    return {Tap::Favorite};
  if (y < l.y + l.items.header) {
    const bool has_return_action = action(item_count() - 1) == Action::Back;
    const bool hide_back = !reading_ && (cleanup || (root_view() && !network_after_job_) ||
                                         ((action_screen || single_key()) && has_return_action));
    if (!hide_back && base_ui::touch_back_box(l, true).contains(x, y))
      return {Tap::Back};
    return {Tap::None};
  }
  const int footer = l.y + l.height - l.items.footer;
  if (browse && !cleanup && can_speak && base_ui::touch_list_voice_box(l).contains(x, y))
    return {Tap::Voice};
  if (!reading_ && action_screen) {
    const bool reader_link = screen_ == Screen::App && first_action() == 1 &&
                             base_ui::detail_reader_link(l);
    const int first = reader_link ? 2 : first_action(), count = item_count() - first;
    const bool bottom_rail = board.HasPointer() && (l.round() || can_speak);
    if (reader_link && base_ui::detail_reader_layout(l, std::max(1, count), detail_.version,
                   board.MonochromeDisplay(), bottom_rail,
                   i18n_compact(i18n_text("About this app")),
                   board.HasPointer() && (count == 0 || action(item_count() - 1) != Action::Back)).target.contains(x, y))
      return {Tap::Item, 1};
    for (int i = 0; i < count; ++i)
      if (base_ui::action_box(l, i, count, bottom_rail, screen_ == Screen::App).contains(x, y))
        return {Tap::Item, first + i};
  }
  if (browse && y < footer) {
    const int item = l.row_at(x, y, scroll_, item_count() - int(cleanup), board.MonochromeDisplay(), true);
    if (item >= 0 && action(item) != Action::None)
      return {Tap::Item, item};
  }
  return {Tap::None};
}

void ManagerUI::browse_screen(int direction, int rows) {
  const int total = item_count();
  const int edge = direction > 0 ? std::min(total - 1, scroll_ + rows - 1) : scroll_;
  if (edge + direction >= 0 && edge + direction < total) {
    selected_ = edge + direction;
    primary_click_.Cancel();
    open_after_job_[0] = 0;
    base_ui::reset_text_pages();
    redraw();
  } else if (screen_ == Screen::Store && (!voice_view_ || market_ready()) &&
             (direction > 0 ? (voice_view_ ? voice_.has_more : index_.has_more)
                            : (voice_view_ ? voice_.page : page_) > 1)) {
    selected_ = edge;
    move(direction);
  }
}

void ManagerUI::handle_pointer(const base_ui::PointerEvent &event) {
  if (remove_pending_)
    return;
  using base_ui::PointerAction;
  const auto a = event.action;
  if (starting_) return;
  if (a == PointerAction::Tap) {
    const auto target = pointer_target(event.x, event.y);
    if (target.tap == Tap::Outside)
      return;
    if (physical_focus_) {
      physical_focus_ = false;
      redraw();
    }
    switch (target.tap) {
    case Tap::Item:
      selected_ = target.item;
      choose();
      redraw();
      break;
    case Tap::Back:
      back();
      redraw();
      break;
    case Tap::Favorite: {
      if (VoiceClient::Instance().Conversing()) {
        publish_context();
        VoiceClient::Instance().Favorite(detail_.id, !detail_.favorited);
        return; // Only the committed Hub action changes the saved state.
      }
      ManifestApp change = detail_;
      change.favorited = !detail_.favorited;
      submit(Job::Favorite, &change);
      break;
    }
    case Tap::Voice:
      voice_edge(voice_input::Edge::Begin);
      voice_edge(voice_input::Edge::End);
      pointer_.Update({}, esp_timer_get_time());
      redraw();
      break;
    default:
      break;
    }
    return;
  }
  if (a != PointerAction::None)
    physical_focus_ = false;
  if (a == PointerAction::PreviousColumn || a == PointerAction::NextColumn) {
    if (root_view() && !local_only())
      switch_page(a == PointerAction::NextColumn ? 1 : -1);
  } else if (a == PointerAction::Previous || a == PointerAction::Next) {
    const auto &board = Board::GetInstance();
    auto l = base_ui::layout(board);
    const bool browse = screen_ == Screen::Store || screen_ == Screen::Installed ||
                        (screen_ == Screen::Info && !base_ui::action_screen_info(l));
    if (!reading_ && browse && screen_ != Screen::Info)
      l = base_ui::catalog_layout(l, board,
                                  list_header_notice(l), root_view(),
                                  market_ready() && VoiceClient::Instance().Available());
    if (browse && cleanup_)
      l = base_ui::cleanup_layout(l);
    const int direction = a == PointerAction::Next ? 1 : -1;
    if (reading_) {
      const int lines = base_ui::reading_page_step();
      reading_offset_ = std::clamp(reading_offset_ + direction * lines, 0,
                                  base_ui::reading_limit());
      redraw();
    } else if (browse) {
      browse_screen(direction, voice_view_ ? list_rows_ : l.capacity());
    }
  } else if (a == PointerAction::Back) {
    back();
    redraw();
  }
}
bool ManagerUI::voice_status_footer() const {
  const auto &board = Board::GetInstance();
  return base_ui::show_column_key_hint(board, true) ||
         (board.HasPointer() && (root_view() || (screen_ == Screen::App && !reading_)) &&
          base_ui::layout(board).height > 90);
}

void ManagerUI::show_voice_feedback(const char *key) {
  if (voice_status_footer()) {
    format_display(voice_.status, sizeof(voice_.status), "%s", key);
    voice_.text[0] = 0;
    voice_feedback_until_ = esp_timer_get_time() + 4000000;
  } else {
    set_status(i18n_text(key));
  }
}

void ManagerUI::voice_edge(voice_input::Edge edge) {
  if (remove_pending_)
    return;
  if (edge == voice_input::Edge::Begin) {
    if (starting_) return;
    primary_click_.Cancel();
    if (voice_start_pending_) {
      voice_start_pending_ = false;
      return;
    }
    if (VoiceClient::Instance().Conversing()) {
      VoiceClient::Instance().ToggleConversation();
      voice_held_ = false;
      show_voice_feedback("Conversation ended");
      redraw();
      return;
    }
    if (!market_ready() || !VoiceClient::Instance().Available()) {
      const char *why = !Board::GetInstance().NetworkConnected() ? (network_starting_ ? "Connecting..." : "Offline")
                       : access_ == terminal::Access::Checking || access_ == terminal::Access::Offline ? "Checking registration"
                       : access_ == terminal::Access::Unregistered ? "Register to use voice"
                       : "Voice unavailable";
      show_voice_feedback(why);
      return;
    }
    if (!worker_mutex_)
      return;
    xSemaphoreTake(worker_mutex_, portMAX_DELAY);
    const bool watching = active_ == Job::Watch;
    const bool idle = !install_running_ && !cancel_pending_ && !resuming_install() &&
                      (active_ == Job::None || watching) && queued_ != Job::Cancel &&
                      queued_ != Job::Install && queued_ != Job::LANInstall;
    if (idle) {
      interrupt_watch_ = true;
      if (Board::GetInstance().NeedsHttpTransport())
        watch_enabled_ = false;
    }
    xSemaphoreGive(worker_mutex_);
    if (!idle) {
      show_voice_feedback("Please wait");
      return;
    }
    if (watching && Board::GetInstance().NeedsHttpTransport()) {
      voice_start_pending_ = true;
      return;
    }
    VoiceClient::Instance().Context(
        free_bytes(), esp_app_get_description()->version,
        pending_valid_     ? "failed"
        : completed_valid_ ? "installed"
                           : "idle",
        (pending_valid_ || completed_valid_) ? pending_.id : "", "");
    publish_context();
    if (!VoiceClient::Instance().ToggleConversation())
      return;
    voice_held_ = true;
    if (voice_status_footer()) {
      voice_feedback_until_ = 0;
      voice_.text[0] = 0;
      VoiceClient::Instance().StatusText(voice_.status, sizeof(voice_.status));
    }
    seen_results_changed_ = 0;
    voice_.changed = 0;
    publish_context();
    pointer_.Cancel();
  } else if (edge == voice_input::Edge::End ||
             edge == voice_input::Edge::Cancel) {
    // A long press toggles once. Releasing or moving the finger never closes
    // the newly started conversation or submits a manual ASR stop.
    voice_held_ = false;
  }
}
bool ManagerUI::voice_pointer(bool valid, const BoardPointer &sample) {
  const auto accepts_hold = [&] {
    if (!valid || !sample.down || !market_ready() || !VoiceClient::Instance().Available())
      return false;
    const auto l = base_ui::layout(Board::GetInstance());
    if (!reading_ && (screen_ == Screen::Installed || screen_ == Screen::Store ||
                      (screen_ == Screen::Info && !base_ui::action_screen_info(l)) ||
                      base_ui::list_footer(l)))
      return false;
    if ((screen_ == Screen::Remove || screen_ == Screen::Replace) && base_ui::touch_toolbar(l))
      return false;
    return base_ui::touch_voice_box(l).contains(sample.x, sample.y);
  };
  if (!voice_contact_.Update(valid, sample.down, accepts_hold()).captured)
    return false;

  const auto now = esp_timer_get_time();
  voice_edge(voice_touch_.Update(valid, sample.down, voice_contact_.Down(), now));
  pointer_.Cancel();
  if (valid && !sample.down) pointer_.Update(sample, now);
  return true;
}
void ManagerUI::voice_tick() {
  if (remove_pending_) {
    VoiceAction ignored;
    VoiceClient::Instance().TakeAction(ignored);
    return;
  }
  if (voice_feedback_until_ &&
      esp_timer_get_time() >= voice_feedback_until_) {
    voice_feedback_until_ = 0;
    redraw();
  }
  VoiceSnapshot next;
  VoiceClient::Instance().Snapshot(next);
  if (next.registration_required) {
    access_ = terminal::Access::Unregistered;
    invalidate_cloud();
    navigate(Screen::Installed);
    pair_account();
    redraw();
    return;
  }
  if (!VoiceClient::Instance().Conversing())
    return;
  if (next.changed != voice_.changed) {
    xSemaphoreTake(worker_mutex_, portMAX_DELAY);
    const bool downloading = active_ == Job::Install || queued_ == Job::Install;
    xSemaphoreGive(worker_mutex_);
    VoiceClient::Instance().Context(
        free_bytes(), esp_app_get_description()->version,
        downloading        ? "installing"
        : pending_valid_   ? "failed"
        : completed_valid_ ? "installed"
                           : "idle",
        (pending_valid_ || completed_valid_) ? pending_.id : "",
        downloading ? progress_ : "");
  }
  // A delayed search must not replace a confirmation, task or reader.
  const bool can_browse = !reading_ && !cleanup_ && !network_after_job_ &&
                          (screen_ == Screen::Installed || screen_ == Screen::Store ||
                           screen_ == Screen::App || screen_ == Screen::Info);
  if (next.changed != voice_.changed) {
    const bool new_results = next.results_changed != seen_results_changed_ &&
                             next.generation == view_generation_;
    if (new_results)
      seen_results_changed_ = next.results_changed;
    if (can_browse && !local_only() && new_results && next.revision > 0 && !next.restored) {
      if (!voice_view_)
        result_origin_selected_ =
            screen_ == Screen::App ? app_origin_selected_ : selected_;
      scroll_ = 0;
      selected_ =
          previous_page_ ? std::max(0, next.count - 1) : 0;
      previous_page_ = false;
      voice_view_ = true;
      screen_ = Screen::Store;
    }
    if (can_browse && new_results) {
      voice_ = next;
    } else {
      voice_.changed = next.changed;
      format_display(voice_.text, sizeof(voice_.text), "%s", next.text);
      format_display(voice_.status, sizeof(voice_.status), "%s", next.status);
    }
    voice_dirty_ = true;
    if (!voice_status_footer())
      set_status(voice_.text[0] ? voice_.text : i18n_text(voice_.status));
  }
  if (voice_dirty_ &&
      esp_timer_get_time() - voice_draw_at_ >=
          (Board::GetInstance().AllowsTextAnimation() ? 160000 : 1000000)) {
    redraw();
    voice_dirty_ = false;
    voice_draw_at_ = esp_timer_get_time();
  }
  VoiceAction a;
  if (!VoiceClient::Instance().TakeAction(a))
    return;
  if (!can_browse && strcmp(a.kind, "back") &&
      !(screen_ == Screen::Transfer &&
        (!strcmp(a.kind, "cancel") || !strcmp(a.kind, "retry"))))
    return;
  if (!strcmp(a.kind, "cancel")) {
    if (!pending_valid_ || strcmp(a.id, pending_.id))
      return;
    cancel_install();
    return;
  }
  if (!strcmp(a.kind, "task")) {
    if (pending_valid_ || completed_valid_) {
      enter_transfer();
      redraw();
    }
    return;
  }
  if (!strcmp(a.kind, "back")) {
    back();
    redraw();
    return;
  }
  if (screen_ == Screen::Transfer && (install_running_ || cancel_pending_ || resuming_install()))
    return;
  if (!strcmp(a.kind, "retry")) {
    if (pending_valid_ && !strcmp(a.id, pending_.id))
      install(pending_);
    return;
  }
  if (!strcmp(a.kind, "network")) {
#ifdef XIAOKE_WIFI_VOICE_SETUP
    request_network();
#endif
    return;
  }
  const bool current_results = voice_view_ && !reading_ && a.revision &&
                               a.revision == voice_.revision;
  const bool next_screen = !strcmp(a.kind, "next_screen");
  if (next_screen || !strcmp(a.kind, "prev_screen")) {
    if (current_results && screen_ == Screen::Store && voice_.count > 0) {
      browse_screen(next_screen ? 1 : -1, list_rows_);
      publish_context();
    }
    return;
  }
  if (!strcmp(a.kind, "detail")) {
    // A result ordinal is never an action index on a task or confirmation screen.
    if (!current_results || local_only() || !a.id[0] ||
        (screen_ != Screen::Store && !(screen_ == Screen::App && origin_ == Screen::Store)))
      return;
    for (int i = 0; i < voice_.count; i++)
      if (!strcmp(voice_.entries[i].id, a.id)) {
        if (screen_ == Screen::App) {
          screen_ = Screen::Store;
        }
        selected_ = i;
        choose();
        redraw();
        return;
      }
    return;
  }
  if (!strcmp(a.kind, "navigate")) {
    const auto target = terminal::column_from(a.id);
    if (local_only() || target == terminal::Column::Count)
      return;
    select_column(target);
    redraw();
    return;
  }
  if (!strcmp(a.kind, "favorite") || !strcmp(a.kind, "unfavorite")) {
    set_status(i18n_text(!strcmp(a.kind, "favorite") ? "Saved"
                                                   : "Removed from favorites"), base_ui::StatusTone::Success);
    favorite_committed(a.id, !strcmp(a.kind, "favorite"));
    redraw();
    return;
  }
  if (!strcmp(a.kind, "open")) {
    open_app(a.id);
    return;
  }
  if (strcmp(a.kind, "install"))
    return;
  ManifestApp app{};
  snprintf(app.id, sizeof(app.id), "%s", a.id);
  snprintf(app.version, sizeof(app.version), "%s", a.version);
  snprintf(app.sha256, sizeof(app.sha256), "%s", a.sha);
  snprintf(app.board, sizeof(app.board), "%s", Board::GetInstance().name());
  for (int i = 0; i < voice_.count; i++)
    if (!strcmp(voice_.entries[i].id, a.id))
      snprintf(app.name, sizeof(app.name), "%s", voice_.entries[i].name);
  install(app);
}
void ManagerUI::poll_buttons() {
  if (starting_ || remove_pending_)
    return;
  auto &b = Board::GetInstance();
  const bool up_edge = b.ButtonPressed(BoardButton::Up),
             down_edge = b.ButtonPressed(BoardButton::Down);
  const bool up = b.ButtonRead(BoardButton::Up),
             down = b.ButtonRead(BoardButton::Down);
  const auto now = esp_timer_get_time();
  if (auto_open_seconds_) {
    for (auto key : {BoardButton::Left, BoardButton::Right})
      auto_open_button(key, b.ButtonRead(key), b.ButtonPressed(key));
  }
  const auto navigate_key = [&](base_ui::DirectionAction action,
                                int direction) {
    if (action == base_ui::DirectionAction::Step)
      move(direction);
    else if (action == base_ui::DirectionAction::Page)
      switch_page(direction);
  };
  const bool independent_back = base_ui::has_independent_back(b);
  PrimaryButtonInput queued_up, queued_down;
  bool direction_moved = false;
  const auto observe = [&](BoardButton key, const PrimaryButtonInput &input) {
    if (!auto_open_seconds_)
      return;
    if (input.startup_blocked) {
      auto_open_carried_keys_ |= 1u << static_cast<unsigned>(key);
      return;
    }
    if (input.overflow)
      auto_open_seconds_ = 0;
    for (unsigned i = 0; i < input.count; ++i)
      auto_open_button(key, input.edges[i].down);
    auto_open_button(key, input.down);
  };
  if (b.TakeDirectionButtonInput(queued_up, queued_down)) {
    observe(BoardButton::Up, queued_up);
    observe(BoardButton::Down, queued_down);
    const auto apply = [&](base_ui::DirectionPress &press, bool down,
                           int64_t time, int direction) {
      const bool pages = root_view() && !local_only();
      const auto action = press.Update(down, false, time, !pages, kDirectionPageHoldUs);
      if (action == base_ui::DirectionAction::None)
        return;
      physical_focus_ = true;
      last_input_ = now;
      navigate_key(action, direction);
      direction_moved = true;
    };
    if (queued_up.overflow || queued_down.overflow) {
      up_press_.Discard(queued_up.down);
      down_press_.Discard(queued_down.down);
      queued_up.count = queued_down.count = 0;
      direction_moved = true;
    }
    unsigned i = 0, j = 0;
    while (i < queued_up.count || j < queued_down.count) {
      const bool previous = j == queued_down.count ||
          (i < queued_up.count && queued_up.edges[i].at_us <= queued_down.edges[j].at_us);
      const auto edge = previous ? queued_up.edges[i++] : queued_down.edges[j++];
      apply(previous ? up_press_ : down_press_, edge.down, edge.at_us, previous ? -1 : 1);
    }
    apply(up_press_, queued_up.down, now, -1);
    apply(down_press_, queued_down.down, now, 1);
  } else {
    auto_open_button(BoardButton::Up, up, up_edge);
    auto_open_button(BoardButton::Down, down, down_edge);
    if (!XIAOKE_SELECTION_BACK) {
      const bool pages = root_view() && !local_only();
      const auto direction_key = [&](base_ui::DirectionPress &press, base_ui::DirectionRepeat &repeat,
                                     bool down, bool edge, int direction) {
        if (b.TakeNavigationCancellation(direction < 0 ? BoardButton::Up : BoardButton::Down)) {
          press.Discard(down);
          repeat.Discard(down);
          return;
        }
        const auto action = press.Update(down, edge, now, !pages, kDirectionPageHoldUs);
        const bool step = independent_back && repeat.Update(down, edge, now);
        if (pages || !independent_back)
          navigate_key(action, direction);
        else if (step)
          move(direction);
      };
      direction_key(up_press_, up_repeat_, up, up_edge, -1);
      direction_key(down_press_, down_repeat_, down, down_edge, 1);
    }
  }
  const bool swap_boot = base_ui::swaps_primary_key(b);
  const bool ok_down = b.ButtonRead(BoardButton::Ok),
             back_down = b.ButtonRead(BoardButton::Back);
  // Consume native click queues; the UI owns mutually exclusive gestures.
  const bool ok_edge = b.ButtonPressed(BoardButton::Ok);
  const bool back_edge = b.ButtonPressed(BoardButton::Back);
  auto_open_button(BoardButton::Back, back_down, back_edge);
  const bool primary = swap_boot ? back_down : ok_down;
  if (up || down || up_edge || down_edge || primary || back_down)
    physical_focus_ = true;
  auto handle_primary = [&](bool down, base_ui::PrimaryAction click, uint8_t) {
    if (down && !input_target_ && click == base_ui::PrimaryAction::None)
      input_target_ = selected_target();
    if (!down && voice_held_)
      voice_edge(voice_input::Edge::End);
    if (click == base_ui::PrimaryAction::None)
      return;
    const uint32_t observed_target = selected_target();
    const bool same_target = input_target_ == observed_target;
    // A late press can resolve the preceding single click in the same poll.
    // Remember what was selected before that click changes the page or focus.
    input_target_ = down ? observed_target : 0;
    last_input_ = now;
    if (click == base_ui::PrimaryAction::Hold) {
      voice_edge(voice_input::Edge::Begin);
      if (!down && voice_held_)
        voice_edge(voice_input::Edge::End);
    } else if (!same_target) {
      redraw();
      return;
    } else if (single_key()) {
      if (click == base_ui::PrimaryAction::Back) {
        if (reading_)
          back();
        else
          choose();
      } else
        move(1);
    } else if (click == base_ui::PrimaryAction::Back)
      back();
    else
      choose();
    redraw();
  };
  PrimaryButtonInput buffered;
  if (!swap_boot && b.TakePrimaryButtonInput(buffered)) {
    observe(BoardButton::Ok, buffered);
    // When both inputs arrived while the LCD was flushing, a BOOT press
    // must not activate a row selected afterwards by a direction key.
    if (direction_moved && buffered.count)
      buffered.overflow = true;
    primary_click_.Replay(buffered, esp_timer_get_time(), true, handle_primary);
  } else {
    auto_open_button(BoardButton::Ok, ok_down, ok_edge);
    const auto source = b.PrimaryButtonSource();
    handle_primary(primary, primary_click_.UpdateLevel(primary, now, true, source), source);
  }
  if (!primary_click_.InProgress())
    input_target_ = 0;
  if (!single_key() && (independent_back || XIAOKE_SELECTION_BACK || XIAOKE_BACK_DIRECTION)) {
    const bool secondary = swap_boot ? ok_down : back_down;
    if (b.TakeNavigationCancellation(swap_boot ? BoardButton::Ok : BoardButton::Back) ||
        (primary && secondary))
      back_press_.Discard(secondary);
    constexpr bool selects_item = XIAOKE_SELECTION_BACK != 0 || XIAOKE_BACK_DIRECTION != 0;
    const bool pages = root_view() && !local_only();
    const auto event = selects_item
        ? back_press_.Update(secondary, false, now, !pages, kDirectionPageHoldUs)
        : back_press_.Update(secondary, false, now);
    if (event == base_ui::DirectionAction::Step) {
      if (XIAOKE_BACK_DIRECTION)
        move(XIAOKE_BACK_DIRECTION);
      else if (XIAOKE_SELECTION_BACK)
        move(1);
      else
        back();
      redraw();
    } else if (event == base_ui::DirectionAction::Page) {
      if (XIAOKE_BACK_DIRECTION || XIAOKE_SELECTION_BACK)
        switch_page(XIAOKE_BACK_DIRECTION ? XIAOKE_BACK_DIRECTION : 1);
    }
  }
  const bool select_pending = (XIAOKE_SELECTION_BACK != 0 || XIAOKE_BACK_DIRECTION != 0) &&
                              back_press_.Pending();
  base_ui::column_key_press_feedback.Set(b, root_view() && !local_only() &&
      (up_press_.Pending() || down_press_.Pending() || select_pending));
  if (primary || up || down)
    last_input_ = now;
}
void ManagerUI::run() {
  const bool software_restart = esp_reset_reason() == ESP_RST_SW;
  if (software_restart) {
    auto &board = Board::GetInstance();
    // The outgoing App may still own the press that restarted Core.
    base_ui::discard_primary_input(board, primary_click_);
    for (auto key : kAutoOpenKeys)
      if (board.ButtonRead(key))
        auto_open_carried_keys_ |= 1u << static_cast<unsigned>(key);
  }
  VoiceClient::Instance().AudioResults(local_only());
  http_recover_committed_install(manager_);
  worker_mutex_ = xSemaphoreCreateMutex();
  const bool worker_ready = worker_mutex_ &&
      xTaskCreate(worker, "market_io", 16384, this, 3, &worker_task_) == pdPASS;
  if (worker_ready)
    submit(Job::Network);
  // Network startup can run in parallel. No catalog or install job has been queued yet.
  refresh_installed(/*reconcile_display=*/true);
  const uint32_t previous_view = software_restart ? visible_install_task : 0;
  visible_install_task = 0;
  const bool completed_lan_view = previous_view && previous_view == visible_lan_commit.task;
  visible_lan_commit.task = 0;
  pending_valid_ = manager_->take_pending_install(&pending_, &install_task_);
  bool restore_install_view = false;
  if (pending_valid_) {
    needs_space_ = install_task_.phase == InstallPhase::Space;
    resume_install_ = install_task_.phase == InstallPhase::Cancelling ||
                      (install_task_.phase == InstallPhase::Restart && software_restart);
    if (install_task_.phase == InstallPhase::Restart) {
      const bool lan = is_local_install(pending_);
      lan_waiting_ = lan && resume_install_;
      resume_install_ = !lan && resume_install_;
      restore_install_view = (lan_waiting_ || (resume_install_ && install_task_.user && install_task_.device)) &&
                             previous_view == install_task_key(pending_);
      install_task_.phase = InstallPhase::Waiting;
      if (!manager_->set_install_phase(InstallPhase::Waiting))
        resume_install_ = lan_waiting_ = false;
    }
    install_binding_changed_ = !install_task_.user || !install_task_.device;
  }
  selected_ = 0;
  char last_id[sizeof(InstalledAppRecord::id)]{};
  const bool has_last = app_registry_last_id(last_id, sizeof(last_id));
  bool have_focus = false;
  bool remembered = false;
  int committed_focus = -1;
  for (uint32_t i = 0; i < installed_.count; ++i) {
    if (!manager_->app_startable(installed_.apps[i].label)) continue;
    if (completed_lan_view && !strcmp(installed_.apps[i].id, visible_lan_commit.app_id))
      committed_focus = i;
    if (!have_focus) selected_ = i;
    have_focus = true;
    if (has_last && !strcmp(installed_.apps[i].id, last_id)) {
      selected_ = i;
      remembered = true;
      if (!completed_lan_view) break;
    }
  }
  if (committed_focus >= 0)
    selected_ = committed_focus;
  if (restore_install_view && resuming_install())
    enter_transfer();
  if (remembered && !completed_lan_view && !pending_valid_ && worker_ready) {
    snprintf(auto_open_app_, sizeof(auto_open_app_), "%s", installed_.apps[selected_].id);
    auto_open_seconds_ = kAutoOpenSeconds;
  }
  last_input_ = esp_timer_get_time();
  if (!worker_ready)
    set_status(i18n_text("Market unavailable"), base_ui::StatusTone::Warning);
  starting_ = worker_ready;
#ifdef ESP_PLATFORM
  startup_motion_ = 1 + esp_random() % base_ui::sand::seed_count;
#endif
  // A fast offline result can be ready before local recovery finishes.
  // Skip the extra display transfer, especially on static screens.
  bool reply_ready = false;
  if (starting_) {
    xSemaphoreTake(worker_mutex_, portMAX_DELAY);
    reply_ready = finished_ != Job::None;
    xSemaphoreGive(worker_mutex_);
  }
  if (!reply_ready)
    redraw();
  auto_open_at_ = esp_timer_get_time() + kAutoOpenSeconds * kSecondUs;
  for (;;) {
#ifdef CONFIG_XIAOKE_LAB_DIAGNOSTICS
    lab_poll();
#endif
    auto &b = Board::GetInstance();
    const int previous_auto_open = auto_open_seconds_;
    if (worker_task_) {
      background_tick();
#ifdef ESP_PLATFORM
      const int fields = system_field_count();
      if (lan_install::sync() && (screen_ == Screen::Info || local_only())) {
        adjust_system_focus(fields);
        redraw();
      }
      if (!install_running_ && lan_install::queued() && stop_voice() && submit(Job::LANInstall)) {
        transfer_status_[0] = 0;
        displayed_percent_ = -1;
        install_running_ = true;
      }
      if (lan_waiting_ && !install_running_ && !lan_install::resume_window_open()) {
        lan_waiting_ = false;
        format_display(transfer_status_, sizeof(transfer_status_), "%s", i18n_text("Download failed. Retry"));
        redraw();
      }
#endif
    }
    if (!starting_ && b.HasPointer()) {
      BoardPointer sample;
      const bool valid = b.ReadPointer(sample);
      if (voice_pointer(valid, sample)) {
      } else if (valid)
        handle_pointer(pointer_.Update(sample, esp_timer_get_time(),
                                       root_view() && !local_only()));
      else
        pointer_.Cancel();
      if (valid && sample.down) {
        if (pointer_.InProgress() || voice_contact_.Down()) {
          auto_open_seconds_ = 0;
          last_input_ = esp_timer_get_time();
        } else if (auto_open_seconds_) {
          // A contact carried from startup is ignored until release.
          auto_open_at_ = esp_timer_get_time() + kAutoOpenSeconds * kSecondUs;
        }
      }
    }
    poll_buttons();
    publish_context();
    if (!starting_ && catalog_needed_ &&
        (screen_ == Screen::Store ||
         (screen_ == Screen::Installed &&
          column_ == terminal::Column::Installed)) &&
        market_ready())
      refresh_list();
    if (screen_ == Screen::Store && !voice_view_ && total_known_ &&
        !catalog_needed_ && index_.has_more &&
        selected_ >= index_.count - 2 &&
        adjacent_[1].page != page_ + 1 && failed_prefetch_page_ != page_ + 1) {
      xSemaphoreTake(worker_mutex_, portMAX_DELAY);
      bool idle = active_ == Job::None && queued_ == Job::None &&
                  finished_ == Job::None;
      xSemaphoreGive(worker_mutex_);
      if (idle)
        fetch_page(page_ + 1, false);
    }
    voice_tick();
    const bool talking = VoiceClient::Instance().Conversing();
    if (conversation_was_on_ && !talking) {
      if (voice_view_) leave_results();
      voice_.Reset();
      seen_results_changed_ = 0;
      if ((voice_status_footer() || screen_ != Screen::Transfer) &&
          access_ == terminal::Access::Registered) {
        char ended_status[sizeof(voice_.status)];
        VoiceClient::Instance().StatusText(ended_status, sizeof(ended_status));
        show_voice_feedback(ended_status[0] ? ended_status : "Conversation ended");
        redraw();
      }
    }
    conversation_was_on_ = talking;
    auto_open_tick(esp_timer_get_time());
    if (update_install_notice() || previous_auto_open != auto_open_seconds_)
      redraw();
    base_ui::animate_footer(b);
    // Sample between the two presses of a quick physical BOOT double-click.
    vTaskDelay(std::max<int>(1, pdMS_TO_TICKS(5)));
  }
}
