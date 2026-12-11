#pragma once

#include <stdint.h>

enum class InstallPhase : uint8_t { Waiting, Restart, Space, Replace, Cancelling, ShareSettings };

struct InstallTask {
    // Older records used only the low bits to describe requested fields.
    static constexpr uint8_t kShareChoiceRecorded = 0x80;

    uint64_t user = 0, device = 0;
    InstallPhase phase = InstallPhase::Waiting;
    bool replace = false;
    uint8_t settings_share = 0;

    bool has_share_choice() const { return settings_share & kShareChoiceRecorded; }

    bool allows_sharing(uint8_t fields) const {
        return fields && settings_share == (kShareChoiceRecorded | fields);
    }

    bool belongs_to(uint64_t owner, uint64_t binding) const {
        return owner && binding && user == owner && device == binding;
    }
};

// Local uploads have no Hub binding. A partial binding is never a valid owner.
inline bool same_install_owner(const InstallTask *task, uint64_t user, uint64_t device) {
    if (!task || (!task->user && !task->device)) return !user && !device;
    return task->belongs_to(user, device);
}
