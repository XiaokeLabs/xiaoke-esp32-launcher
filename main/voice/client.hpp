#pragma once
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <new>
#if XIAOKE_CARD_ARTWORK
#include "card_icon.hpp"
#endif

// Voice search pages follow the board's visible list capacity. This bounded
// snapshot accommodates every supported display without an unbounded result
// buffer.
constexpr int VOICE_RESULT_MAX_APPS = 16;

struct VoiceEntry {
  char id[64]{}, name[96]{}, summary[192]{}, publisher[64]{}, version[32]{},
      sha[65]{}, scope[16]{};
  bool favorited = false;
#if XIAOKE_CARD_ARTWORK
  CardIcon card_icon;
#endif
};
struct VoiceIdentity {
  char id[64]{}, version[32]{}, sha[65]{};
};
struct VoiceAction {
  char kind[12]{}, id[64]{}, version[32]{}, sha[65]{};
  uint64_t revision = 0;
};
struct VoiceSnapshot {
  char status[160] = "Hold button or microphone to start conversation",
       text[384]{};
  VoiceEntry entries[VOICE_RESULT_MAX_APPS]{};
  int count = 0, total = 0, page = 1;
  bool installed_mode = false, has_more = false, restored = false;
  uint64_t generation = 0, epoch = 0, results_changed = 0,
           external_revision = 0;
  char filter[1536]{};
  uint64_t revision = 0, changed = 0;
  bool listening = false, ready = false, registration_required = false;
#ifdef CONFIG_XIAOKE_LAB_DIAGNOSTICS
  char last_asr[384]{};
  uint64_t recorded_samples = 0, played_samples = 0, clipped_samples = 0;
  unsigned capture_peak = 0;
#endif
  void Reset() { this->~VoiceSnapshot(); new (this) VoiceSnapshot{}; }
};
class VoiceClient {
public:
  static VoiceClient &Instance();
  bool Available() const;
  bool Open();
  void Close();
  bool CloseAndWait(uint32_t timeout_ms = 12000);
  void AnnounceRegistrationCode(const char *);
  void Hold(bool);
  bool ToggleConversation();
  bool Conversing() const { return active_ && automatic_; }
  void Context(uint32_t free_bytes, const char *version,
               const char *installation, const char *app_id,
               const char *progress);
  void View(const char *column, uint64_t generation, bool at_root, const char *focus,
            const char *filter = nullptr, int page = 0, uint64_t epoch = 0,
            uint64_t external = 0, const VoiceEntry *visible = nullptr,
            int count = 0, const char *focus_name = "",
            const char *focus_version = "", const char *focus_sha = "",
            bool app_detail = false);
  bool Favorite(const char *id, bool add);
  void Browse(int page) { browse_ = page; }
  void Cancel();
  void Select(int number, uint64_t revision);
  void Displayed(uint64_t revision) { displayed_ = revision; }
  void AudioResults(bool enabled) { audio_results_ = enabled; }
  void Snapshot(VoiceSnapshot &out);
  void StatusText(char *out, size_t capacity);
  bool TakeAction(VoiceAction &);

private:
  static void Task(void *);
#ifdef XIAOKE_VOICE_AUDIO
  static void RegistrationTask(void *);
  std::atomic<uint32_t> registration_generation_{0};
  char registration_code_[7]{};
  bool registration_task_ = false;
#endif
  void Run();
  void Status(const char *);
  bool TakePlaybackAck();
  void CommitPlayedResults();
  bool Event(const char *text, const char *credential = nullptr);
  SemaphoreHandle_t mutex_ = nullptr;
  std::atomic<bool> active_{false}, held_{false}, cancel_{false};
  std::atomic<bool> automatic_{false}, next_turn_{false}, playback_ack_{false};
  std::atomic<int> selection_{0}, browse_{0}, favorite_{0};
  char favorite_id_[64]{};
  uint64_t favorite_generation_ = 0;
  std::atomic<bool> context_dirty_{false}, focus_dirty_{false};
  char column_[16] = "installed", focus_[64]{}, focus_name_[96]{},
       focus_version_[32]{}, focus_sha_[65]{};
  uint64_t generation_ = 1, view_revision_ = 0;
  VoiceIdentity visible_[VOICE_RESULT_MAX_APPS]{};
  int visible_count_ = 0;
  char search_[1536]{};
  bool at_root_ = false, app_detail_ = false;
  int result_page_ = 0;
  uint64_t result_epoch_ = 0, external_revision_ = 0;
  std::atomic<uint64_t> revision_{0}, turn_{0}, displayed_{0};
  std::atomic<bool> audio_results_{false};
  uint64_t spoken_revision_ = 0;
  std::atomic<bool> allow_actions_{false}, playback_allowed_{false};
  TaskHandle_t task_ = nullptr;
  VoiceSnapshot state_{};
  VoiceAction action_{};
  bool action_pending_ = false;
  uint64_t action_turn_ = 0;
  uint64_t playback_drain_turn_ = 0;
  int64_t playback_drain_deadline_ = 0;
  bool assistant_ = false;
  uint32_t free_bytes_ = 0;
  char firmware_[32]{}, installation_[16] = "idle", install_id_[64]{},
                        progress_[160]{};
};
