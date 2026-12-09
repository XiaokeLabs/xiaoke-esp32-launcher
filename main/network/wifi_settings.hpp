#pragma once
#include <string>
#include <vector>

namespace wifi_settings {
struct Network {
  std::string ssid;
  std::string password;
  std::string bssid;
};
struct Settings {
  std::vector<Network> networks;
  int max_tx_power = 80;
  bool remember_bssid = false;
  bool sleep_mode = true;
};
bool Load(Settings &settings, bool *legacy = nullptr);
bool Save(const Settings &settings);
bool Add(Settings &settings, const Network &network);
bool Select(Settings &settings, size_t index);
bool Remove(Settings &settings, size_t index);
} // namespace wifi_settings
