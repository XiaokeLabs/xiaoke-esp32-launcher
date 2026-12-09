#include "client.hpp"
#include "AppRegistry.hpp"
#include "QueryValue.hpp"
#include "board.h"
#include "cJSON.h"
#include "config.h"
#include "esp_timer.h"
#include "i18n_strings.h"
#include "market_auth.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#ifdef XIAOKE_VOICE_AUDIO
#include "audio.hpp"
#include "registration_audio.hpp"
#include "esp_crt_bundle.h"
#include "esp_log.h"
#include "esp_transport_ssl.h"
#include "esp_transport_ws.h"
#include "http_parser.h"
#include "socket_options.hpp"
#include "transport.hpp"
#include "ws_frame.hpp"
#endif
namespace {
constexpr int64_t kPlaybackTailUs = 100000;

void Copy(char *out, size_t cap, const char *in) {
  if (!cap)
    return;
  size_t n = std::min(cap - 1, std::strlen(in));
  while (n && (static_cast<unsigned char>(in[n]) & 0xc0) == 0x80)
    --n;
  std::memcpy(out, in, n);
  out[n] = 0;
}
const char *String(const cJSON *o, const char *key) {
  auto *v = cJSON_GetObjectItemCaseSensitive(o, key);
  return cJSON_IsString(v) ? v->valuestring : "";
}
uint64_t Number(const cJSON *o, const char *key) {
  auto *v = cJSON_GetObjectItemCaseSensitive(o, key);
  return cJSON_IsNumber(v) && v->valuedouble >= 0 &&
                 v->valuedouble <= 9007199254740991.0
             ? static_cast<uint64_t>(v->valuedouble)
             : 0;
}
} // namespace
VoiceClient &VoiceClient::Instance() {
  static VoiceClient client;
  return client;
}
bool VoiceClient::Available() const {
#ifdef XIAOKE_VOICE_AUDIO
  VoiceAudioConfig c;
  return Board::GetInstance().VoiceAudioProfile(c);
#else
  return false;
#endif
}
void VoiceClient::AnnounceRegistrationCode(const char *code) {
#ifdef XIAOKE_VOICE_AUDIO
  if (!registration_audio::ValidCode(code)) {
    if (!mutex_) return;
    xSemaphoreTake(mutex_, portMAX_DELAY);
    registration_code_[0] = 0;
    ++registration_generation_;
    xSemaphoreGive(mutex_);
    return;
  }
  if (!Available()) return;
  if (!mutex_) mutex_ = xSemaphoreCreateMutex();
  if (!mutex_) return;
  xSemaphoreTake(mutex_, portMAX_DELAY);
  if ((!task_ || registration_task_) && std::strcmp(registration_code_, code)) {
    std::memcpy(registration_code_, code, sizeof(registration_code_));
    ++registration_generation_;
    if (!task_) {
      registration_task_ = xTaskCreate(RegistrationTask, "registration_audio",
                                       5120, this, 4, &task_) == pdPASS;
      if (!registration_task_) {
        task_ = nullptr;
        registration_code_[0] = 0;
      }
    }
  }
  xSemaphoreGive(mutex_);
#else
  (void)code;
#endif
}
#ifdef XIAOKE_VOICE_AUDIO
extern const uint8_t registration_digits_start[] asm("_binary_registration_digits_bin_start");
extern const uint8_t registration_digits_end[] asm("_binary_registration_digits_bin_end");

void VoiceClient::RegistrationTask(void *p) {
  auto &client = *static_cast<VoiceClient *>(p);
  auto &board = Board::GetInstance();
  for (;;) {
    char code[sizeof(client.registration_code_)];
    xSemaphoreTake(client.mutex_, portMAX_DELAY);
    std::memcpy(code, client.registration_code_, sizeof(code));
    const auto generation = client.registration_generation_.load();
    if (!code[0]) {
      client.task_ = nullptr;
      client.registration_task_ = false;
      xSemaphoreGive(client.mutex_);
      break;
    }
    xSemaphoreGive(client.mutex_);
    const auto valid = [&] {
      return client.registration_generation_ == generation && board.NetworkConnected();
    };
    {
      VoiceAudioConfig profile;
      VoiceAudio audio;
      if (valid() && board.VoiceAudioProfile(profile) && audio.Open(profile)) {
        audio.Recording(false);
        const bool complete = registration_audio::Play(
            registration_digits_start, registration_digits_end - registration_digits_start, code,
            [&](const int16_t *samples, size_t count) { return audio.Write(samples, count); },
            valid);
        if (complete) {
          // Keep the speaker active until the final syllable leaves the TX DMA.
          const int16_t silence[320]{};
          for (int i = 0; i < 4 && valid(); ++i)
            if (!audio.Write(silence, 320)) break;
        }
      }
    }
    xSemaphoreTake(client.mutex_, portMAX_DELAY);
    if (client.registration_generation_ == generation) client.registration_code_[0] = 0;
    xSemaphoreGive(client.mutex_);
  }
  vTaskDelete(nullptr);
}
#endif

bool VoiceClient::Open() {
  if (!Available())
    return false;
  if (!mutex_)
    mutex_ = xSemaphoreCreateMutex();
  if (!mutex_)
    return false;
  xSemaphoreTake(mutex_, portMAX_DELAY);
  if (task_) {
    xSemaphoreGive(mutex_);
    return false;
  }
  state_.Reset();
  Copy(state_.status, sizeof(state_.status), "Connecting voice...");
  state_.changed++;
  displayed_ = 0;
  spoken_revision_ = 0;
  action_pending_ = false;
  playback_drain_deadline_ = 0;
  allow_actions_ = false;
  playback_allowed_ = false;
  active_ = true;
  held_ = false;
  cancel_ = false;
  selection_ = 0;
  const auto result = xTaskCreate(Task, "market_voice", 12288, this, 4, &task_);
  if (result != pdPASS) {
    task_ = nullptr;
    active_ = false;
  }
  xSemaphoreGive(mutex_);
  return result == pdPASS;
}
void VoiceClient::Close() {
  if (mutex_)
    xSemaphoreTake(mutex_, portMAX_DELAY);
#ifdef XIAOKE_VOICE_AUDIO
  registration_code_[0] = 0;
  ++registration_generation_;
#endif
  active_ = false;
  automatic_ = next_turn_ = playback_ack_ = false;
  allow_actions_ = false;
  playback_allowed_ = false;
  turn_++;
  held_ = false;
  selection_ = favorite_ = 0;
  cancel_ = true;
  action_pending_ = false;
  displayed_ = 0;
  spoken_revision_ = 0;
  state_.ready = state_.listening = false;
  state_.registration_required = false;
  state_.text[0] = 0;
  Copy(state_.status, sizeof(state_.status), "Conversation ended");
  state_.changed++;
  if (mutex_)
    xSemaphoreGive(mutex_);
}
bool VoiceClient::CloseAndWait(uint32_t timeout_ms) {
  Close();
  if (!mutex_)
    return true;
  // Task clears its handle only after Run's WebSocket/TLS/audio destructors
  // finish. AT modules lease one connection; starting HTTPS before then fails.
  const unsigned steps = std::min<uint32_t>(timeout_ms, 15000) / 10;
  for (unsigned i = 0;; ++i) {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    const bool stopped = task_ == nullptr;
    xSemaphoreGive(mutex_);
    if (stopped)
      return true;
    if (i == steps) {
      Status("Voice is closing / retry shortly");
      return false;
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}
bool VoiceClient::ToggleConversation() {
  if (active_) {
    Close();
    Status("Conversation ended");
    return false;
  }
  automatic_ = true;
  next_turn_ = playback_ack_ = false;
  if (!Open()) {
    automatic_ = false;
    return false;
  }
  allow_actions_ = true;
  return true;
}
bool VoiceClient::Favorite(const char *id, bool add) {
  if (!mutex_ || !id || !*id)
    return false;
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const bool ready = active_ && automatic_ && state_.ready && !favorite_ &&
                     !strcmp(id, focus_);
  if (ready) {
    Copy(favorite_id_, sizeof(favorite_id_), id);
    favorite_generation_ = generation_;
    favorite_ = add ? 1 : -1;
  }
  xSemaphoreGive(mutex_);
  return ready;
}
void VoiceClient::Hold(bool value) {
  automatic_ = false;
  if (value && !active_ && !Open())
    return;
  if (!mutex_)
    return;
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const bool previous = held_.exchange(value);
  if (value && !previous) {
    allow_actions_ = false;
    playback_allowed_ = false;
    turn_++;
  } else if (!value && previous && !cancel_)
    allow_actions_ = true;
  xSemaphoreGive(mutex_);
}
void VoiceClient::View(const char *column, uint64_t generation, bool at_root,
                       const char *focus, const char *filter, int page,
                       uint64_t epoch, uint64_t external,
                       const VoiceEntry *visible, int count,
                       const char *focus_name, const char *focus_version,
                       const char *focus_sha, bool app_detail) {
  if (!mutex_)
    mutex_ = xSemaphoreCreateMutex();
  if (!mutex_)
    return;
  xSemaphoreTake(mutex_, portMAX_DELAY);
  if (generation_ != generation || strcmp(column_, column) || at_root_ != at_root ||
      app_detail_ != app_detail ||
      strcmp(focus_, focus) || strcmp(search_, filter ? filter : "") ||
      result_page_ != page || result_epoch_ != epoch ||
      external_revision_ != external) {
    ++view_revision_;
    if (generation_ != generation || strcmp(column_, column)) {
      context_dirty_ = true;
      action_pending_ = false;
      selection_ = favorite_ = 0;
      displayed_ = 0;
      state_.count = 0;
      state_.revision = 0;
    }
    Copy(column_, sizeof(column_), column);
    Copy(focus_, sizeof(focus_), focus);
    generation_ = generation;
    at_root_ = at_root;
    app_detail_ = app_detail;
    focus_dirty_ = true;
  }
  if (count < 0 || count > VOICE_RESULT_MAX_APPS || !visible)
    count = 0;
  for (int i = 0; i < count; i++) {
    if (strcmp(visible_[i].id, visible[i].id) ||
        strcmp(visible_[i].version, visible[i].version) ||
        strcmp(visible_[i].sha, visible[i].sha))
      focus_dirty_ = true;
    Copy(visible_[i].id, sizeof(visible_[i].id), visible[i].id);
    Copy(visible_[i].version, sizeof(visible_[i].version), visible[i].version);
    Copy(visible_[i].sha, sizeof(visible_[i].sha), visible[i].sha);
  }
  if (visible_count_ != count)
    focus_dirty_ = true;
  visible_count_ = count;
  Copy(focus_name_, sizeof(focus_name_), focus_name);
  Copy(focus_version_, sizeof(focus_version_), focus_version);
  Copy(focus_sha_, sizeof(focus_sha_), focus_sha);
  Copy(search_, sizeof(search_), filter ? filter : "");
  result_page_ = page;
  result_epoch_ = epoch;
  external_revision_ = external;
  xSemaphoreGive(mutex_);
}
void VoiceClient::Context(uint32_t bytes, const char *version,
                          const char *installation, const char *id,
                          const char *progress) {
  if (!mutex_)
    mutex_ = xSemaphoreCreateMutex();
  if (!mutex_)
    return;
  xSemaphoreTake(mutex_, portMAX_DELAY);
  free_bytes_ = bytes;
  Copy(firmware_, sizeof(firmware_), version);
  Copy(installation_, sizeof(installation_), installation);
  Copy(install_id_, sizeof(install_id_), id);
  Copy(progress_, sizeof(progress_), progress);
  xSemaphoreGive(mutex_);
}
void VoiceClient::Cancel() {
  if (automatic_) {
    Close();
    Status("Conversation ended");
    return;
  }
  if (mutex_)
    xSemaphoreTake(mutex_, portMAX_DELAY);
  allow_actions_ = false;
  playback_allowed_ = false;
  turn_++;
  held_ = false;
  selection_ = favorite_ = 0;
  cancel_ = true;
  action_pending_ = false;
  if (mutex_)
    xSemaphoreGive(mutex_);
}
void VoiceClient::Select(int n, uint64_t r) {
  if (n < 1 || n > VOICE_RESULT_MAX_APPS)
    return;
  if (!mutex_)
    return;
  xSemaphoreTake(mutex_, portMAX_DELAY);
  turn_++;
  playback_allowed_ = false;
  allow_actions_ = true;
  revision_ = r;
  selection_ = n;
  held_ = false;
  xSemaphoreGive(mutex_);
}
void VoiceClient::Snapshot(VoiceSnapshot &out) {
  if (!mutex_) {
    out.Reset();
    return;
  }
  xSemaphoreTake(mutex_, portMAX_DELAY);
  out = state_;
  xSemaphoreGive(mutex_);
}
void VoiceClient::StatusText(char *out, size_t capacity) {
  if (!mutex_) {
    Copy(out, capacity, "");
    return;
  }
  xSemaphoreTake(mutex_, portMAX_DELAY);
  Copy(out, capacity, state_.status);
  xSemaphoreGive(mutex_);
}
bool VoiceClient::TakeAction(VoiceAction &a) {
  if (!mutex_ || !active_)
    return false;
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const bool pending =
      action_pending_ && allow_actions_ && !held_ && action_turn_ == turn_;
  if (pending) {
    const bool installs = !std::strcmp(action_.kind, "install") ||
                          !std::strcmp(action_.kind, "retry");
    if (installs && (!playback_drain_deadline_ || playback_drain_turn_ != action_turn_ ||
                     esp_timer_get_time() < playback_drain_deadline_)) {
      xSemaphoreGive(mutex_);
      return false;
    }
    a = action_;
  }
  action_pending_ = false;
  xSemaphoreGive(mutex_);
  return pending;
}
bool VoiceClient::TakePlaybackAck() {
  xSemaphoreTake(mutex_, portMAX_DELAY);
  // A silent tool can send action + idle in one network burst. The UI must
  // consume the accepted action before auto-start advances its turn number.
  const bool ready = playback_ack_ && !action_pending_;
  if (ready)
    playback_ack_ = false;
  xSemaphoreGive(mutex_);
  return ready;
}
void VoiceClient::CommitPlayedResults() {
  if (!audio_results_)
    return;
  xSemaphoreTake(mutex_, portMAX_DELAY);
  if (spoken_revision_ && spoken_revision_ == state_.revision)
    displayed_ = spoken_revision_;
  spoken_revision_ = 0;
  xSemaphoreGive(mutex_);
}
void VoiceClient::Status(const char *s) {
  xSemaphoreTake(mutex_, portMAX_DELAY);
  Copy(state_.status, sizeof(state_.status), s);
  state_.changed++;
  xSemaphoreGive(mutex_);
}
bool VoiceClient::Event(const char *text, const char *credential) {
  std::unique_ptr<cJSON, decltype(&cJSON_Delete)> root(cJSON_Parse(text),
                                                       cJSON_Delete);
  if (!root || !active_)
    return false;
  xSemaphoreTake(mutex_, portMAX_DELAY);
  if (!active_) {
    xSemaphoreGive(mutex_);
    return false;
  }
  const char *type = String(root.get(), "type");
#ifdef CONFIG_XIAOKE_LAB_DIAGNOSTICS
  std::printf("XKVOICE event=%s turn=%llu current=%llu generation=%llu "
              "current_generation=%llu allow=%u held=%u\n",
              type, (unsigned long long)Number(root.get(), "turn"),
              (unsigned long long)turn_.load(),
              (unsigned long long)Number(root.get(), "generation"),
              (unsigned long long)generation_, unsigned(allow_actions_.load()),
              unsigned(held_.load()));
#endif
  if (!strcmp(type, "error") &&
      !strcmp(String(root.get(), "message"), "registration_required")) {
    const bool revoked = market_auth_clear_if(credential);
    if (revoked) {
      state_.registration_required = true;
      state_.changed++;
    }
    xSemaphoreGive(mutex_);
    return revoked;
  }
  if (!strcmp(type, "session_end")) {
    active_ = false;
    automatic_ = next_turn_ = playback_ack_ = false;
    playback_allowed_ = allow_actions_ = false;
    action_pending_ = false;
    state_.listening = state_.ready = false;
    state_.text[0] = 0;
    Copy(state_.status, sizeof(state_.status),
         !strcmp(String(root.get(), "reason"), "idle_timeout")
             ? "Conversation ended after silence"
             : "Conversation ended");
    state_.changed++;
    xSemaphoreGive(mutex_);
    return true;
  }
  if (std::strcmp(type, "ready") && Number(root.get(), "turn") != turn_) {
    xSemaphoreGive(mutex_);
    return true;
  }
  if (!std::strcmp(type, "ready")) {
    if (Number(root.get(), "sample_rate") != 16000 ||
        Number(root.get(), "channels") != 1 ||
        std::strcmp(String(root.get(), "format"), "pcm_s16le")) {
      xSemaphoreGive(mutex_);
      return false;
    }
    state_.ready = true;
    if (automatic_)
      next_turn_ = true;
    Copy(state_.status, sizeof(state_.status),
         automatic_ ? "Conversation starting..."
                    : "Hold to speak. Release to send");
  } else if (!std::strcmp(type, "listening")) {
    state_.listening = true;
    assistant_ = false;
    Copy(state_.status, sizeof(state_.status),
         automatic_ ? "Listening..." : "Listening... release when finished");
    state_.text[0] = 0;
  } else if (!std::strcmp(type, "asr")) {
    Copy(state_.text, sizeof(state_.text), String(root.get(), "text"));
#ifdef CONFIG_XIAOKE_LAB_DIAGNOSTICS
    Copy(state_.last_asr, sizeof(state_.last_asr), String(root.get(), "text"));
#endif
  } else if (!std::strcmp(type, "processing")) {
    state_.listening = false;
    Copy(state_.status, sizeof(state_.status), "Thinking...");
  } else if (!std::strcmp(type, "assistant_text")) {
    playback_allowed_ = true;
    const char *part = String(root.get(), "text");
    if (!assistant_) {
      state_.text[0] = 0;
      assistant_ = true;
    }
    size_t used = std::strlen(state_.text);
    if (used + std::strlen(part) >= sizeof(state_.text))
      state_.text[0] = 0;
    used = std::strlen(state_.text);
    Copy(state_.text + used, sizeof(state_.text) - used, part);
    Copy(state_.status, sizeof(state_.status),
         automatic_ ? "Speaking..." : "Assistant / hold to interrupt");
  } else if (!std::strcmp(type, "idle")) {
    playback_allowed_ = false;
    state_.listening = false;
    // Earlier PCM writes are synchronous. Allow the final samples in I2S DMA
    // to play before an installation closes the voice session.
    playback_drain_turn_ = turn_;
    playback_drain_deadline_ = esp_timer_get_time() + kPlaybackTailUs;
    if (automatic_)
      playback_ack_ = true;
    Copy(state_.status, sizeof(state_.status),
         automatic_ ? "Conversation active"
                    : "Hold mic: refine / say install number");
  } else if (!std::strcmp(type, "error") &&
             !std::strcmp(String(root.get(), "message"), "board_unavailable")) {
    playback_allowed_ = false;
    state_.listening = false;
    Copy(state_.status, sizeof(state_.status), "This board is not public to you");
  } else if (!std::strcmp(type, "error")) {
    if (automatic_) {
      active_ = false;
      automatic_ = next_turn_ = playback_ack_ = false;
      allow_actions_ = false;
      action_pending_ = false;
    }
    playback_allowed_ = false;
    state_.listening = false;
    Copy(state_.status, sizeof(state_.status),
         "Voice unavailable. Hold to retry");
  } else if (!std::strcmp(type, "spoken_results")) {
    const auto revision = Number(root.get(), "revision");
    if (audio_results_ && revision && revision == state_.revision && playback_allowed_)
      spoken_revision_ = revision;
  } else if (!std::strcmp(type, "results")) {
    if (uint64_t(Number(root.get(), "generation")) != generation_) {
      xSemaphoreGive(mutex_);
      return true;
    }
    auto *s = cJSON_GetObjectItemCaseSensitive(root.get(), "selection");
    auto *apps = cJSON_GetObjectItemCaseSensitive(s, "apps");
    const int count = cJSON_GetArraySize(apps);
    if (!cJSON_IsObject(s) || !cJSON_IsArray(apps) || count > VOICE_RESULT_MAX_APPS) {
      xSemaphoreGive(mutex_);
      return false;
    }
    auto *filter = cJSON_GetObjectItemCaseSensitive(s, "filter");
    std::unique_ptr<char, decltype(&cJSON_free)> raw_filter(nullptr, cJSON_free);
    if (filter) {
      if (cJSON_IsObject(filter)) raw_filter.reset(cJSON_PrintUnformatted(filter));
      if (!raw_filter || strlen(raw_filter.get()) >= sizeof(state_.filter)) {
        xSemaphoreGive(mutex_);
        return false;
      }
    }
    state_.generation = generation_;
    if (audio_results_) {
      displayed_ = 0;
      spoken_revision_ = 0;
    }
    state_.results_changed++;
    state_.restored = !std::strcmp(String(root.get(), "reason"), "restore");
    state_.external_revision = 0;
    state_.epoch = Number(s, "epoch");
    Copy(state_.filter, sizeof(state_.filter), raw_filter ? raw_filter.get() : "");
    state_.count = count;
    state_.installed_mode = !std::strcmp(String(s, "mode"), "open");
    state_.revision = Number(s, "revision");
    state_.total = Number(s, "total");
    state_.page = Number(s, "page");
    state_.has_more =
        cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(s, "has_more"));
    for (int i = 0; i < count; ++i) {
      auto *a = cJSON_GetArrayItem(apps, i);
      auto &v = state_.entries[i];
      v = VoiceEntry{};
      Copy(v.id, sizeof(v.id), String(a, "id"));
      Copy(v.name, sizeof(v.name), String(a, "name"));
      Copy(v.summary, sizeof(v.summary), String(a, "summary"));
      Copy(v.publisher, sizeof(v.publisher), String(a, "publisher_name"));
      Copy(v.version, sizeof(v.version), String(a, "version"));
      Copy(v.sha, sizeof(v.sha), String(a, "sha256"));
      Copy(v.scope, sizeof(v.scope), String(a, "scope"));
#if XIAOKE_CARD_ARTWORK
      v.card_icon.parse(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(a, "card_icon")));
#endif
      v.favorited =
          cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(a, "favorited"));
    }
    Copy(state_.status, sizeof(state_.status),
         automatic_ ? "Conversation active"
                    : "Say install number / hold mic to refine");
  } else if (!std::strcmp(type, "action")) {
    if (uint64_t(Number(root.get(), "generation")) != generation_) {
      xSemaphoreGive(mutex_);
      return true;
    }
    if (!allow_actions_) {
      xSemaphoreGive(mutex_);
      return true;
    }
    auto *a = cJSON_GetObjectItemCaseSensitive(root.get(), "action");
    VoiceAction next{};
    Copy(next.kind, sizeof(next.kind), String(a, "kind"));
    Copy(next.id, sizeof(next.id), String(a, "id"));
    Copy(next.version, sizeof(next.version), String(a, "version"));
    Copy(next.sha, sizeof(next.sha), String(a, "sha256"));
    next.revision = Number(a, "revision");
    if (!std::strcmp(next.kind, "install")) {
      bool found = false;
      for (int i = 0; i < state_.count; ++i) {
        const auto &entry = state_.entries[i];
        if (!std::strcmp(entry.id, next.id) &&
            !std::strcmp(entry.version, next.version) &&
            !std::strcmp(entry.sha, next.sha) &&
            next.revision == state_.revision && next.revision == displayed_)
          found = true;
      }
      if (!found) {
        xSemaphoreGive(mutex_);
        return false;
      }
    } else if (std::strcmp(next.kind, "open") &&
               std::strcmp(next.kind, "cancel") &&
               std::strcmp(next.kind, "retry") &&
               std::strcmp(next.kind, "network") &&
               std::strcmp(next.kind, "task") &&
               std::strcmp(next.kind, "back") &&
               std::strcmp(next.kind, "next_screen") &&
               std::strcmp(next.kind, "prev_screen") &&
               std::strcmp(next.kind, "navigate") &&
               std::strcmp(next.kind, "detail") &&
               std::strcmp(next.kind, "favorite") &&
               std::strcmp(next.kind, "unfavorite")) {
      xSemaphoreGive(mutex_);
      return false;
    }
    action_ = next;
    action_turn_ = Number(root.get(), "turn");
    action_pending_ = true;
  }
  state_.changed++;
  xSemaphoreGive(mutex_);
  return true;
}
void VoiceClient::Task(void *p) {
  auto *client = static_cast<VoiceClient *>(p);
  client->Run();
  xSemaphoreTake(client->mutex_, portMAX_DELAY);
  client->task_ = nullptr;
  client->active_ = false;
  client->automatic_ = client->next_turn_ = client->playback_ack_ = false;
  client->state_.ready = false;
  client->state_.listening = false;
  client->playback_allowed_ = false;
  client->state_.changed++;
  xSemaphoreGive(client->mutex_);
  vTaskDelete(nullptr);
}
void VoiceClient::Run() {
#ifdef XIAOKE_VOICE_AUDIO
  char token[513]{};
  if (!market_auth_get(token, sizeof(token)) || std::strpbrk(token, "\r\n")) {
    Status("Register to use voice");
    return;
  }
  if (!Board::GetInstance().NetworkConnected()) {
    Status("Connect network before voice");
    return;
  }
  VoiceAudioConfig profile;
  if (!Board::GetInstance().VoiceAudioProfile(profile))
    return;
  VoiceAudio audio;
  if (!audio.Open(profile)) {
    Status("Audio unavailable / use screen search");
    return;
  }
  const std::string base = PLATFORM_BASE_URL;
  http_parser_url u{};
  if (http_parser_parse_url(base.c_str(), base.size(), 0, &u) != 0)
    return;
  const auto field = [&](http_parser_url_fields f) {
    return base.substr(u.field_data[f].off, u.field_data[f].len);
  };
  if (field(UF_SCHEMA) != "https" || !(u.field_set & (1 << UF_HOST))) {
    Status("Voice requires trusted HTTPS");
    return;
  }
  const std::string host = field(UF_HOST);
  const int port = (u.field_set & (1 << UF_PORT)) ? u.port : 443;
  auto parent = CreateVoiceTransport(Board::GetInstance());
  if (!parent) {
    Status("Voice transport memory unavailable");
    return;
  }
  auto ws = esp_transport_ws_init(parent);
  if (!ws) {
    esp_transport_destroy(parent);
    return;
  }
  struct Cleanup {
    esp_transport_handle_t ws, parent;
    ~Cleanup() {
      esp_transport_close(ws);
      esp_transport_destroy(ws);
      esp_transport_destroy(parent);
    }
  } cleanup{ws, parent};
  std::string path = field(UF_PATH) + "/api/v1/device/voice?board_type=" +
                           query_value::encode(Board::GetInstance().name());
#if XIAOKE_CARD_ARTWORK
  path += "&card_icons=" + std::to_string(device_card_icon_side());
#endif
  esp_transport_ws_set_path(ws, path.c_str());
  char device[18] = {};
  if (!market_auth_identity(device, sizeof(device)))
    return;
  const std::string headers = std::string("Authorization: Bearer ") + token +
                              "\r\nDevice-Id: " + device + "\r\n";
  esp_transport_ws_set_headers(ws, headers.c_str());
  if (esp_transport_connect(ws, host.c_str(), port, 8000) < 0) {
    const int status = esp_transport_ws_get_upgrade_request_status(ws);
    const bool revoked = status == 401 && market_auth_clear_if(token);
    if (revoked) {
      xSemaphoreTake(mutex_, portMAX_DELAY);
      state_.registration_required = true;
      xSemaphoreGive(mutex_);
    }
    Status(revoked         ? "Register to use voice"
           : status == 403 ? "This board is not public to you"
           : status == 429 ? "Voice busy. Try again shortly"
                           : "Voice connection failed");
    return;
  }
  // The raw WS writer sends frame headers and payload separately. On native
  // sockets, Nagle/delayed ACK can stall these small 20-ms PCM messages.
  // A modem-owned transport has no host lwIP socket and keeps its own policy.
  if (!Board::GetInstance().NeedsHttpTransport() &&
      !VoiceLowLatencySocket(parent))
    ESP_LOGW("Voice", "Could not configure low-latency socket");
  const auto send = [&](cJSON *j) {
    char *raw = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    if (!raw)
      return false;
    const int n = std::strlen(raw);
    bool ok = VoiceSendMessage(ws, WS_TRANSPORT_OPCODES_TEXT, raw, n, 3000);
    cJSON_free(raw);
    return ok;
  };
  uint64_t wireTurn = 0;
  const auto command = [&](const char *type, int selection = 0,
                           uint64_t revision = 0, bool *sent = nullptr,
                           const char *favorite_target = nullptr,
                           uint64_t favorite_generation = 0) {
    if (sent)
      *sent = false;
    auto *j = cJSON_CreateObject();
    if (!j)
      return false;
    cJSON_AddStringToObject(j, "type", type);
    if (automatic_ && strcmp(type, "stop") && strcmp(type, "playback_done") &&
        strcmp(type, "focus"))
      cJSON_AddStringToObject(j, "mode", "auto");
    if (!strcmp(type, "favorite"))
      cJSON_AddStringToObject(j, "action",
                              selection > 0 ? "favorite" : "unfavorite");
    if (selection && strcmp(type, "favorite")) {
      cJSON_AddNumberToObject(j, "number", selection);
      // revision is included above for every command.
    }
    if (!std::strcmp(type, "start") || selection || !strcmp(type, "context") ||
        !strcmp(type, "favorite") || !strcmp(type, "browse") ||
        !strcmp(type, "focus")) {
      xSemaphoreTake(mutex_, portMAX_DELAY);
      if (!strcmp(type, "favorite") &&
          (!favorite_target || favorite_generation != generation_ ||
           strcmp(favorite_target, focus_))) {
        xSemaphoreGive(mutex_);
        cJSON_Delete(j);
        return true; // The tap's view changed before serialization.
      }
      auto *terminal = cJSON_AddObjectToObject(j, "terminal");
      if (audio_results_)
        cJSON_AddBoolToObject(terminal, "audio_results", true);
#ifdef XIAOKE_WIFI_VOICE_SETUP
      cJSON_AddBoolToObject(terminal, "voice_wifi_setup", true);
#endif
      cJSON_AddNumberToObject(terminal, "free_bytes", free_bytes_);
      cJSON_AddStringToObject(terminal, "column", column_);
      cJSON_AddBoolToObject(terminal, "at_root", at_root_);
      cJSON_AddBoolToObject(terminal, "app_detail", app_detail_);
      cJSON_AddNumberToObject(terminal, "generation", generation_);
      cJSON_AddNumberToObject(terminal, "view_revision", view_revision_);
      cJSON_AddStringToObject(terminal, "focus_id", focus_);
      cJSON_AddStringToObject(terminal, "focus_name", focus_name_);
      cJSON_AddStringToObject(terminal, "focus_version", focus_version_);
      cJSON_AddStringToObject(terminal, "focus_sha256", focus_sha_);
      if (search_[0]) {
        auto *filter = cJSON_Parse(search_);
        if (filter)
          cJSON_AddItemToObject(terminal, "search", filter);
        cJSON_AddNumberToObject(terminal, "result_page", result_page_);
        cJSON_AddNumberToObject(terminal, "result_epoch", result_epoch_);
        cJSON_AddNumberToObject(terminal, "external_revision",
                                external_revision_);
      }
      cJSON_AddStringToObject(terminal, "language", i18n_current_lang());
      cJSON_AddStringToObject(terminal, "version", firmware_);
      cJSON_AddStringToObject(terminal, "installation", installation_);
      cJSON_AddStringToObject(terminal, "app_id", install_id_);
      cJSON_AddStringToObject(terminal, "progress", progress_);
      if (visible_count_ > 0) {
        auto *visible = cJSON_AddArrayToObject(terminal, "visible");
        for (int i = 0; i < visible_count_; i++) {
          auto *a = cJSON_CreateObject();
          cJSON_AddStringToObject(a, "id", visible_[i].id);
          cJSON_AddStringToObject(a, "version", visible_[i].version);
          cJSON_AddStringToObject(a, "sha256", visible_[i].sha);
          cJSON_AddItemToArray(visible, a);
        }
      }
      xSemaphoreGive(mutex_);
    }
    if (!std::strcmp(type, "start") || selection || !strcmp(type, "context") ||
        !strcmp(type, "favorite") || !strcmp(type, "browse")) {
      auto *arr = cJSON_AddArrayToObject(j, "installed");
      std::unique_ptr<AppRegistry> installed(new (std::nothrow) AppRegistry{});
      if (!installed || !app_registry_load(installed.get())) {
        cJSON_Delete(j);
        return false;
      }
      for (uint32_t i = 0; i < installed->count; ++i) {
        auto *a = cJSON_CreateObject();
        cJSON_AddStringToObject(a, "id", installed->apps[i].id);
        cJSON_AddStringToObject(a, "name", installed->apps[i].name);
        cJSON_AddStringToObject(a, "version", installed->apps[i].version);
        char summary[128]{};
        if (app_registry_summary(installed->apps[i], summary, sizeof(summary)))
          cJSON_AddStringToObject(a, "summary", summary);
        cJSON_AddItemToArray(arr, a);
      }
    }
    if (std::strcmp(type, "stop")) {
      xSemaphoreTake(mutex_, portMAX_DELAY);
      if ((!std::strcmp(type, "start") || selection ||
           !strcmp(type, "context") || !strcmp(type, "favorite") ||
           !strcmp(type, "browse")) &&
          turn_ <= wireTurn)
        turn_++;
      wireTurn = turn_;
      xSemaphoreGive(mutex_);
    }
    cJSON_AddNumberToObject(j, "turn", wireTurn);
    cJSON_AddNumberToObject(j, "revision",
                            selection ? revision : displayed_.load());
    const bool ok = send(j);
    if (sent)
      *sent = ok;
    return ok;
  };
  bool previousHeld = false, waiting = false, recording = false;
  int64_t started = 0;
  int frameRemaining = 0;
  int messageType = 0;
  std::string message;
  message.reserve(8192);
  char input[1600];
  int16_t samples[640];
  while (active_) {
    if (context_dirty_.exchange(false)) {
      recording = waiting = false;
      audio.Recording(false);
      next_turn_ = false;
      playback_ack_ = false;
      focus_dirty_ = false;
      if (!command("context"))
        break;
    }
    if (focus_dirty_.exchange(false) && !command("focus"))
      break;
    const int browse = browse_.exchange(0);
    if (browse) {
      recording = waiting = false;
      audio.Recording(false);
      if (!command("browse", browse))
        break;
    }

    int favorite = 0;
    char favorite_target[64]{};
    uint64_t favorite_generation = 0;
    xSemaphoreTake(mutex_, portMAX_DELAY);
    favorite = favorite_.exchange(0);
    if (favorite) {
      Copy(favorite_target, sizeof(favorite_target), favorite_id_);
      favorite_generation = favorite_generation_;
    }
    xSemaphoreGive(mutex_);
    if (favorite) {
      bool sent = false;
      if (!command("favorite", favorite, 0, &sent, favorite_target,
                   favorite_generation))
        break;
      if (sent) {
        recording = waiting = false;
        next_turn_ = playback_ack_ = false;
        audio.Recording(false);
      }
    }

    if (automatic_ && TakePlaybackAck()) {
      // All preceding PCM has been synchronously written to the bounded I2S DMA
      // ring. Let its <=40ms tail finish before re-enabling the microphone.
      vTaskDelay(pdMS_TO_TICKS(kPlaybackTailUs / 1000));
      if (!active_)
        break;
      CommitPlayedResults();
      if (!command("playback_done"))
        break;
      next_turn_ = true;
    }
    if (automatic_ && next_turn_.exchange(false)) {
      if (!command("start"))
        break;
      waiting = true;
      recording = false;
      audio.Recording(true);
    }
    if (cancel_.exchange(false)) {
      if (!command("cancel"))
        break;
      recording = waiting = false;
      previousHeld = false;
      audio.Recording(true);
    }
    const int selection = selection_.exchange(0);
    if (selection) {
      if (!command("select", selection, revision_))
        break;
      recording = waiting = false;
      audio.Recording(true);
    }
    const bool held = held_;
    if (held && (!previousHeld || wireTurn != turn_)) {
      xSemaphoreTake(mutex_, portMAX_DELAY);
      state_.listening = false;
      assistant_ = false;
      xSemaphoreGive(mutex_);
      if (!command("start"))
        break;
      waiting = true;
      recording = false;
      audio.Recording(true);
      Status("Starting microphone...");
    }
    if (!automatic_ && !held && previousHeld) {
      if (recording) {
        if (!command("stop"))
          break;
        Status("Thinking... hold to interrupt");
      } else if (waiting) {
        if (!command("cancel"))
          break;
        Status("Hold until Listening, then speak");
      }
      waiting = recording = false;
      audio.Recording(true);
    }
    previousHeld = held;
    if (recording) {
      if (esp_timer_get_time() - started > 30000000) {
        if (!command("stop"))
          break;
        recording = false;
        held_ = false;
        audio.Recording(true);
        Status("30 seconds sent / thinking...");
      } else {
        int n = audio.Read(samples, 320);
#ifdef CONFIG_XIAOKE_LAB_DIAGNOSTICS
        if (n > 0) {
          xSemaphoreTake(mutex_, portMAX_DELAY);
          state_.recorded_samples += n;
          for (int i = 0; i < n; ++i) {
            unsigned level = samples[i] < 0 ? -int(samples[i]) : samples[i];
            state_.capture_peak = std::max(state_.capture_peak, level);
            if (level >= 32767)
              state_.clipped_samples++;
          }
          xSemaphoreGive(mutex_);
        }
#endif
        if (n < 0 || !VoiceSendMessage(ws, WS_TRANSPORT_OPCODES_BINARY,
                                       reinterpret_cast<const char *>(samples),
                                       n * 2, 1000))
          break;
      }
    }
    int poll = esp_transport_poll_read(ws, recording ? 0 : 10);
    if (poll < 0)
      break;
    if (poll == 0)
      continue;
    int n = esp_transport_read(ws, input, sizeof(input), 2000);
    if (VoiceReadEnded(ws, n))
      break;
    if (n == 0)
      continue;
    if (frameRemaining == 0) {
      frameRemaining = esp_transport_ws_get_read_payload_len(ws);
      int opcode = esp_transport_ws_get_read_opcode(ws);
      if (opcode == WS_TRANSPORT_OPCODES_TEXT ||
          opcode == WS_TRANSPORT_OPCODES_BINARY) {
        if (!message.empty())
          break;
        messageType = opcode;
      } else if (opcode != WS_TRANSPORT_OPCODES_CONT)
        break;
    }
    if (n > frameRemaining)
      break;
    frameRemaining -= n;
    message.append(input, n);
    constexpr size_t metadata_limit = 32 * 1024;
#if XIAOKE_CARD_ARTWORK
    const size_t text_limit = metadata_limit + VOICE_RESULT_MAX_APPS * CardIcon::encoded_size(device_card_icon_side());
#else
    constexpr size_t text_limit = metadata_limit;
#endif
    if (message.size() > text_limit ||
        (messageType == WS_TRANSPORT_OPCODES_BINARY && message.size() > 3200))
      break;
    if (frameRemaining == 0 && esp_transport_ws_get_fin_flag(ws)) {
      if (messageType == WS_TRANSPORT_OPCODES_TEXT) {
        if (!Event(message.c_str(), token))
          break;
        xSemaphoreTake(mutex_, portMAX_DELAY);
        bool listening = state_.listening;
        xSemaphoreGive(mutex_);
        if (automatic_ && recording && !listening) {
          recording = false;
          audio.Recording(false);
        }
        if (waiting && listening && (held_ || automatic_)) {
          waiting = false;
          recording = true;
          started = esp_timer_get_time();
          audio.Recording(true);
        }
      } else if (!recording && !waiting && !held_ && playback_allowed_) {
        audio.Recording(false);
        if (message.size() % 2 != 0 || message.size() > sizeof(samples))
          break;
        std::memcpy(samples, message.data(), message.size());
        if (!audio.Write(samples, message.size() / 2)) {
          ESP_LOGW("Voice", "Reply playback failed");
          break;
        }
#ifdef CONFIG_XIAOKE_LAB_DIAGNOSTICS
        xSemaphoreTake(mutex_, portMAX_DELAY);
        state_.played_samples += message.size() / 2;
        xSemaphoreGive(mutex_);
#endif
      }
      message.clear();
    }
  }
  if (active_)
    Status("Voice ended / hold to reconnect");
#endif
}
