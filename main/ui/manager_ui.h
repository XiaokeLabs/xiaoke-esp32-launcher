#pragma once
#include "AppManager.hpp"
#include "InstallTask.hpp"
#include "LauncherUpdateHint.hpp"
#include "board.h"
#include "columns.hpp"
#include "manifest_parser.h"
#include "pointer_gestures.hpp"
#include "primary_click.hpp"
#include "terminal_policy.hpp"
#include "theme.hpp"
#include "voice/client.hpp"
#include "voice/hold.hpp"
#include <atomic>
#include <memory>
#ifdef ESP_PLATFORM
#include "title_glyphs.hpp"
#endif

namespace base_ui {
struct Layout;
}

class ManagerUI {
public:
  explicit ManagerUI(AppManager *manager) : manager_(manager) {}
  void run();

private:
#ifdef HOST_TEST
  friend struct PreviewScenes;
#endif
#ifdef CONFIG_XIAOKE_LAB_DIAGNOSTICS
  void lab_poll();
  bool lab_begin_transfer_frame(int header_end, int footer_start);
  void lab_finish_transfer_frame();
  std::atomic<int> lab_clock_sync_{0};
#endif
  enum class Screen {
    Store,
    Installed,
    Info,
    LauncherUpdate,
    App,
    Remove,
    Replace,
    Registration,
    Transfer
  };
  enum class Job {
    None,
    Network,
    Register,
    Watch,
    Catalog,
    CatalogIcons,
    TitleGlyphs,
    AppDetail,
    CheckOTA,
    Favorite,
    Install,
    LANInstall,
    Cancel,
    Remove
  };
  enum class Action {
    None,
    App,
    Back,
    Open,
    Install,
    Remove,
    Keep,
    ConfirmRemove,
    ConfirmReplace,
    InstallWithoutSharing,
    InstallWithSharing,
    Cancel,
    Retry,
    Clean,
    Transfer,
    LauncherUpdate,
    CheckLauncherUpdate,
    ConfirmLauncherUpdate,
    WifiSetup
  };
  void redraw();
  void set_status(const char *text, base_ui::StatusTone tone = base_ui::StatusTone::Notice);
  void app_detail_text(char *out, size_t capacity) const;
  bool update_install_notice();
  const char *list_notice(const base_ui::Layout &layout) const;
  const char *list_header_notice(const base_ui::Layout &layout) const;
  int first_action() const;
  int system_field_count() const;
  void adjust_system_focus(int previous_fields);
  int system_item_count() const;
  Action system_action(int item) const;
  void poll_buttons();
  void voice_tick();
  bool voice_status_footer() const;
  void show_voice_feedback(const char *key);
  bool voice_pointer(bool valid, const BoardPointer &sample);
  void voice_edge(voice_input::Edge);
  void refresh_list();
  void select_column(terminal::Column column);
  void publish_context();
  void leave_results();
  void invalidate_cloud();
  void favorite_committed(const char *id, bool add);
  void fetch_page(unsigned page, bool display);
  void advance_view();
  void clear_adjacent_pages();
#if XIAOKE_CARD_ARTWORK
  bool retry_catalog_icons();
#endif
  struct CachedPage {
    struct Entry {
      char id[64], name[64], version[32], description[128], publisher[64], sha[65];
      bool favorited = false;
    } apps[MANIFEST_MAX_APPS]{};
#if XIAOKE_CARD_ARTWORK
    CardIcon card_icons[MANIFEST_MAX_APPS]{};
#endif
    uint32_t page = 0, total = 0;
    uint64_t epoch = 0;
    int count = 0;
    bool more = false, retry_icons = false;
    void save(const ManifestIndex &source, bool retry = true);
    void load(ManifestIndex &target) const;
  };
  CachedPage adjacent_[2];
  terminal::Column column_ = terminal::Column::Installed;
  uint32_t view_generation_ = 1, request_generation_ = 0;
  terminal::Column request_column_ = terminal::Column::Installed;
  unsigned desired_page_ = 1, failed_prefetch_page_ = 0;
  uint64_t request_epoch_ = 0, seen_results_changed_ = 0,
           external_revision_ = 0;
  char request_filter_[1536]{};
  bool request_result_ = false, favorites_changed_ = false,
       conversation_was_on_ = false;
  bool catalog_needed_ = false, total_known_ = false, catalog_loading_ = false,
       catalog_refreshing_ = false, icon_retry_pending_ = false;
#ifdef XIAOKE_CATALOG_TIMING
  int64_t column_started_ = 0;
#endif
  int64_t background_draw_at_ = 0;
  int result_origin_selected_ = 0, app_origin_selected_ = 0;
  bool request_display_ = true;

  void refresh_installed(bool reconcile_display = false);
  void apply_installed_display(const ManifestIndex &index);
  void pair_account();
  void show_registration();
  void show_wifi_setup();
  bool input_in_progress() const;
  void discard_navigation_input();
  void enter_transfer();
  bool resuming_install() const;
  bool awaiting_share_choice() const;
  const char *installation_state() const;
  void installation_summary(char *output, size_t size, bool show_name = true) const;
  struct Focus {
    Action action = Action::None;
    char app[64]{};
  };
  Focus current_focus() const;
  void restore_flow(Screen screen, int selection, const Focus *focus = nullptr);
  void system_text(int index, char *title, size_t title_size,
                   char *subtitle, size_t subtitle_size) const;
  void install(const ManifestApp &app, bool replace = false, bool background = false,
               uint8_t share_choice = 0);
  void cancel_install();
  void request_network();
  void choose();
  void back();
  void navigate(Screen screen);
  void move(int direction);
  void switch_page(int direction);
  bool single_key() const;
  bool local_only() const;
  bool root_view() const;
  enum class Tap { Outside, None, Item, Back, Voice, Favorite };
  struct TapTarget {
    Tap tap;
    int item = -1;
  };
  TapTarget pointer_target(int x, int y) const;
  void handle_pointer(const base_ui::PointerEvent &event);
  void browse_screen(int direction, int rows);
  int item_count() const;
  Action action(int item) const;
  void item_text(int index, char *title, size_t title_size, char *subtitle,
                 size_t subtitle_size, bool *localized_title = nullptr) const;
  bool market_ready() const;
  bool idle_for_launcher_update() const;
  const char *access_status(bool connected) const;
  void finish_startup();
  void show_launcher_update(bool prompt);
  void request_launcher_update(bool install);
  bool submit(Job job, const ManifestApp *app = nullptr, unsigned page = 0,
              bool display = true, const InstallTask *task = nullptr);
  void background_tick();
  void removal_checkpoint(int percent);
  static void worker(void *context);
  void work();
  void progress(const char *stage, unsigned percent, bool lan_started = false);
  bool stop_voice();
  void open_app(const char *id);
  void auto_open_button(BoardButton key, bool down, bool pressed = false);
  void auto_open_tick(int64_t now);
  uint32_t free_bytes() const;
  int candidates() const;
#if XIAOKE_CARD_ARTWORK
  const CardIcon *list_icon(int item) const;
#endif
  unsigned catalog_page_size() const;
  unsigned voice_page_size() const;
  AppManager *manager_;
  ManifestIndex index_{};
  AppRegistry installed_{};
  bool installed_registry_loaded_ = false;
  char installed_summaries_[XIAOKE_MAX_INSTALLED_APPS][128]{};
  char installed_publishers_[XIAOKE_MAX_INSTALLED_APPS][64]{};
#if XIAOKE_CARD_ARTWORK
  CardIcon installed_icons_[XIAOKE_MAX_INSTALLED_APPS]{};
  CardIcon detail_icon_{};
#endif
  ManifestApp detail_{}, pending_{};
  bool detail_refresh_pending_ = false;
  InstallTask install_task_{}, request_install_task_{};
  InstalledAppRecord remove_{};
  VoiceSnapshot voice_{};
  base_ui::TouchPrimary voice_contact_;
  voice_input::Hold voice_touch_;
  bool reading_ = false;
  int reading_offset_ = 0;
  bool pending_valid_ = false, cleanup_ = false, voice_view_ = false;
  bool remove_pending_ = false;
  static constexpr int kNoRemovalFrame = -2;
  std::atomic<int> removal_frame_{kNoRemovalFrame};
  int64_t next_removal_frame_ = 0;
  int removal_percent_ = -1;
  bool install_running_ = false, needs_space_ = false, reply_cancelled_ = false,
       completed_valid_ = false, reply_committed_ = false, reply_restart_ = false;
  uint8_t wifi_share_notice_ = 0;
  enum class InstallNotice { Power, Progress, Apps, Pairing, Sharing, Inactive };
  int64_t install_notice_since_ = -1;
  InstallNotice install_notice_ = InstallNotice::Inactive;
  unsigned request_page_ = 1;
  bool voice_held_ = false, voice_dirty_ = false;
  bool network_starting_ = false, network_was_up_ = false;
  bool starting_ = false;
  uint16_t startup_motion_ = 0;
  LauncherUpdateHint reply_update_;
  int64_t retry_ota_at_ = 0;
  bool auto_checked_ = false, resume_install_ = false;
  bool ota_check_requested_ = false, ota_install_requested_ = false;
  const char *ota_status_ = nullptr;
  char ota_version_[sizeof(ManifestApp::version)] = {};
  char ota_sha_[sizeof(ManifestApp::sha256)] = {};
  char deferred_ota_version_[sizeof(ManifestApp::version)] = {};
  bool idle_recheck_ = false;
  Screen ota_origin_ = Screen::Info;
  int ota_selection_ = 0;
  Focus ota_focus_;
  bool ota_prompt_ = false;
  bool lan_started_ = false, lan_waiting_ = false;
  bool lan_reboot_frame_pending_ = false;
  std::atomic<bool> install_handoff_{false};
  int64_t voice_draw_at_ = 0, last_input_ = 0, retry_watch_at_ = 0, retry_network_at_ = 0;
  int64_t voice_feedback_until_ = 0;
  int64_t auto_open_at_ = 0;
  int auto_open_seconds_ = 0;
  unsigned auto_open_carried_keys_ = 0;
  char auto_open_app_[sizeof(InstalledAppRecord::id)]{};
  Screen screen_ = Screen::Installed, origin_ = Screen::Installed;
  Screen registration_origin_ = Screen::Installed, transfer_origin_ = Screen::Installed;
  int registration_selection_ = 0, transfer_selection_ = 0, removal_selection_ = 0;
  Focus registration_focus_, transfer_focus_;
  bool pair_checking_ = false;
  bool registration_interrupted_ = false;
  bool registration_shown_ = false, wifi_setup_pending_ = false;
  uint32_t reply_pair_valid_ms_ = 0;
  uint32_t reply_pair_expires_at_ = 0, pair_expires_at_ = 0;
  int64_t pair_expiry_ = 0;
  char expired_pair_code_[7] = {};
  uint32_t input_target_ = 0;
  uint32_t selected_target() const;
  terminal::Access access_ = terminal::Access::Offline;
  uint64_t cloud_user_ = 0, cloud_device_ = 0;
  int selected_ = 0, scroll_ = 0;
  int list_rows_ = 1;
  unsigned page_ = 1;
  bool previous_page_ = false;
  bool network_after_job_ = false, voice_start_pending_ = false;
  bool install_binding_changed_ = false;
  base_ui::PrimaryClick primary_click_;
  base_ui::DirectionPress up_press_, down_press_, back_press_;
  base_ui::DirectionRepeat up_repeat_, down_repeat_;
  base_ui::PointerGestures pointer_;
  bool physical_focus_ = false;
  char status_[160] = {}, pair_code_[7] = {}, open_after_job_[64] = {};
  char transfer_status_[160] = {};
  base_ui::StatusTone status_tone_ = base_ui::StatusTone::Notice;
  // One worker serializes TLS/AT transport, partition writes and registry
  // writes. UI owns all rendering and input; result publication is protected by
  // mutex.
  SemaphoreHandle_t worker_mutex_ = nullptr;
  TaskHandle_t worker_task_ = nullptr;
  Job queued_ = Job::None, active_ = Job::None, finished_ = Job::None;
  std::atomic<bool> interrupt_watch_{false}, cancel_install_{false};
  bool cancel_pending_ = false;
  ManifestApp request_{};
  std::unique_ptr<ManifestIndex> reply_index_;
#ifdef ESP_PLATFORM
  title_glyphs::Request request_title_glyphs_{};
  std::unique_ptr<title_glyphs::Reply> reply_title_glyphs_;
  int64_t title_glyph_retry_at_ = 0;
#endif
  ManifestApp reply_app_{};
  int reply_auth_ = -1;
  bool reply_ok_ = false, watch_enabled_ = false, watch_bound_ = false;
  char reply_code_[7] = {}, reply_error_[160] = {}, progress_[128] = {};
  bool progress_dirty_ = false;
  uint8_t pending_wifi_share_ = 0;
  int pending_percent_ = -1, displayed_percent_ = -1;
};
