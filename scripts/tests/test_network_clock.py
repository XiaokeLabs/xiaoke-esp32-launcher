"""Test Core clock initialization, timeout and retry without an external NTP server."""

from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from test_install_geometry import function

ROOT = Path(__file__).resolve().parents[2]


class NetworkClockTests(unittest.TestCase):
    def test_firmware_defaults_require_certificate_validity_dates(self):
        defaults = (ROOT / 'sdkconfig.defaults').read_text().splitlines()
        self.assertIn('CONFIG_MBEDTLS_HAVE_TIME=y', defaults)
        self.assertIn('CONFIG_MBEDTLS_HAVE_TIME_DATE=y', defaults)

    def test_hub_date_is_bounded_utc_and_used_only_on_an_unset_clock(self):
        network = ROOT / "main/network"
        with tempfile.TemporaryDirectory() as name:
            directory = Path(name)
            fixture = directory / "test.cpp"
            fixture.write_text(r'''
#include "HubClock.hpp"
#include <cassert>
#include <initializer_list>

int main() {
  using namespace hub_clock;
  assert(parse_date("Mon, 01 Jan 2024 00:00:00 GMT") == kFirstValidUtc);
  assert(parse_date("Thu, 29 Feb 2024 23:59:59 GMT") == 1709251199);
  assert(parse_date("Fri, 01 Mar 2024 00:00:00 GMT") == 1709251200);
  assert(parse_date("Tue, 10 Nov 2026 00:00:00 GMT") == 1794268800);
  for (const char* bad : {static_cast<const char*>(nullptr), "", "Tue, 10 Nov 2026 00:00:00 PST",
                         "Mon, 10 Nov 2026 00:00:00 GMT", "Wed, 29 Feb 2023 00:00:00 GMT",
                         "Sat, 29 Feb 2025 00:00:00 GMT", "Tue, 31 Apr 2029 00:00:00 GMT",
                         "Tue, 10 Nov 2026 00:00:60 GMT", "Tue, 10 Nov 2026 24:00:00 GMT",
                         "Sun, 31 Dec 2023 23:59:59 GMT", "Fri, 01 Jan 2100 00:00:00 GMT"}) {
    assert(parse_date(bad) == 0);
  }
  DateHeader date;
  assert(!date.fallback(0));
  date.observe("Mon, 01 Jan 2024 00:00:00 GMT");
  assert(date.fallback(0) == kFirstValidUtc);
  assert(!date.fallback(kFirstValidUtc));
  assert(!date.fallback(kFirstValidUtc + 3600));
  date.observe("Mon, 01 Jan 2024 00:00:00 GMT");
  assert(!date.fallback(0));
  DateHeader malformed;
  malformed.observe("invalid");
  malformed.observe("Mon, 01 Jan 2024 00:00:00 GMT");
  assert(!malformed.fallback(0));
}
''')
            executable = directory / "clock"
            subprocess.run([shutil.which("c++"), "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            "-I" + str(network), str(fixture), "-o", str(executable)], check=True)
            subprocess.run([str(executable)], check=True, timeout=10)

    def test_clock_starts_without_random_delay(self):
        defaults = (ROOT / "sdkconfig.defaults").read_text().splitlines()
        self.assertIn("CONFIG_LWIP_SNTP_STARTUP_DELAY=n", defaults)
        self.assertIn("CONFIG_LWIP_SNTP_MAX_SERVERS=2", defaults)

    def test_wifi_and_wired_clock_waits_and_retries(self):
        network = ROOT / "main/network"
        source = (network / "wifi_manager.cpp").read_text()
        wifi = function(source, "static bool begin_wifi_clock(") + "\n" + function(source, "bool wifi_manager_sync_time(")
        with tempfile.TemporaryDirectory() as name:
            directory = Path(name)
            (directory / "esp_netif_sntp.h").write_text(r'''
#pragma once
constexpr int ESP_OK = 0;
struct esp_sntp_config_t { int count; const char* servers[2]; };
#define ESP_SNTP_SERVER_LIST(...) {__VA_ARGS__}
#define ESP_NETIF_SNTP_DEFAULT_CONFIG_MULTIPLE(n,servers) esp_sntp_config_t{n,servers}
#define pdMS_TO_TICKS(ms) ((ms) / 10)
int esp_netif_sntp_init(const esp_sntp_config_t*);
int esp_netif_sntp_sync_wait(int ticks);
''')
            (directory / "test.cpp").write_text(r'''
#include "esp_netif_sntp.h"
#include "network_clock.h"
#include <cassert>
#include <cstring>

bool s_connected = false;
int init_count = 0, wait_count = 0;
bool init_fails = false, timeout = false;

int esp_netif_sntp_init(const esp_sntp_config_t* config) {
  assert(config->count==2);
  assert(std::strcmp(config->servers[0], "pool.ntp.org") == 0);
  assert(std::strcmp(config->servers[1], config->servers[0]) != 0);
  ++init_count;
  return init_fails ? 1 : ESP_OK;
}
int esp_netif_sntp_sync_wait(int ticks) {
  assert(ticks == pdMS_TO_TICKS(15000));
  ++wait_count;
  return timeout ? 1 : ESP_OK;
}
''' + wifi + r'''
int main() {
  assert(!wifi_manager_sync_time() && init_count == 0 && wait_count == 0);
  s_connected = true;
  init_fails = true;
  assert(!wifi_manager_sync_time() && init_count == 1 && wait_count == 0);
  init_fails = false;
  timeout = true;
  assert(!wifi_manager_sync_time() && init_count == 2 && wait_count == 1);
  timeout = false;
  assert(wifi_manager_sync_time() && init_count == 2 && wait_count == 2);
  s_connected = false;
  assert(!wifi_manager_sync_time() && init_count == 2 && wait_count == 2);
  s_connected = true;
  assert(wifi_manager_sync_time() && init_count == 2 && wait_count == 3);

  init_fails = true;
  assert(!network_clock_sync() && init_count == 3 && wait_count == 3);
  init_fails = false;
  timeout = true;
  assert(!network_clock_sync() && init_count == 4 && wait_count == 4);
  timeout = false;
  assert(network_clock_sync() && init_count == 4 && wait_count == 5);
}
''')
            executable = directory / "clock"
            subprocess.run([shutil.which("c++"), "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            "-I" + str(directory), "-I" + str(network), str(directory / "test.cpp"),
                            str(network / "network_clock.cpp"), "-o", str(executable)], check=True)
            subprocess.run([str(executable)], check=True, timeout=10)
