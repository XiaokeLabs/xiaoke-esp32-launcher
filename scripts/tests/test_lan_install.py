"""Exercise the actual LAN upload handlers with deterministic HTTP I/O."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from test_install_geometry import function

ROOT = Path(__file__).resolve().parents[2]


class LANInstallTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        source = (ROOT / "main/network/lan_install.cpp").read_text()
        declarations = source[source.index("constexpr size_t kManifestLimit"):source.index("bool terminal(")]
        production = "\n".join(function(source, name) for name in (
            "bool terminal(", "void format_pin(", "void rotate_pin(", "bool sync_pin(", "void restore_login(",
            "bool match_host(",
            "esp_err_t reply(", "esp_err_t problem(", "bool receive(", "bool authorized(",
            "esp_err_t login(", "esp_err_t start(", "esp_err_t state(",
            "esp_err_t chunk(", "bool read_range(", "void lan_install::stop(",
        ))
        stubs = r'''
#include <arpa/inet.h>
#include <sys/socket.h>
#include <atomic>
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include "manifest_parser.h"

#define __NOINIT_ATTR
#define CONFIG_IDF_TARGET "esp32s3"
#define XIAOKE_LAYOUT_ID "layout"
using esp_err_t = int;
using httpd_handle_t = void *;
namespace lan_install { void stop(); }
void httpd_stop(httpd_handle_t) {}
struct esp_ip4_addr_t { uint32_t addr; };
#define IPSTR "%u.%u.%u.%u"
#define IP2STR(ip) (ntohl((ip)->addr) >> 24) & 255, (ntohl((ip)->addr) >> 16) & 255, \
                   (ntohl((ip)->addr) >> 8) & 255, ntohl((ip)->addr) & 255
constexpr int ESP_OK = 0, ESP_FAIL = -1;
using EventBits_t = unsigned;
struct StaticEventGroup_t {
    std::mutex mutex;
    std::condition_variable event;
    EventBits_t bits = 0;
};
using EventGroupHandle_t = StaticEventGroup_t *;
constexpr bool pdTRUE = true, pdFALSE = false;
int pdMS_TO_TICKS(int ms) { return ms; }
void xEventGroupClearBits(EventGroupHandle_t group, EventBits_t bits) {
    std::lock_guard<std::mutex> lock(group->mutex);
    group->bits &= ~bits;
}
void xEventGroupSetBits(EventGroupHandle_t group, EventBits_t bits) {
    std::lock_guard<std::mutex> lock(group->mutex);
    group->bits |= bits;
    group->event.notify_all();
}
void xEventGroupWaitBits(EventGroupHandle_t group, EventBits_t bits, bool clear, bool, int ms) {
    std::unique_lock<std::mutex> lock(group->mutex);
    if (group->event.wait_for(lock, std::chrono::milliseconds(ms), [&] { return group->bits & bits; }) && clear)
        group->bits &= ~bits;
}
struct httpd_req_t {
    const char *uri = "/install/start";
    std::map<std::string, std::string> headers;
    size_t content_len = 0;
    std::string payload, status, response;
    size_t position = 0;
    void (*after_receive)() = nullptr;
};
int httpd_req_get_hdr_value_str(httpd_req_t *req, const char *name, char *dest, size_t max) {
    const auto it = req->headers.find(name);
    if (it == req->headers.end() || it->second.size() >= max) return ESP_FAIL;
    std::strcpy(dest, it->second.c_str());
    return ESP_OK;
}
int httpd_req_recv(httpd_req_t *req, char *out, size_t max) {
    const auto size = std::min(max, req->payload.size() - req->position);
    std::memcpy(out, req->payload.data() + req->position, size);
    req->position += size;
    if (req->after_receive && req->position == req->payload.size()) req->after_receive();
    return size;
}
void httpd_resp_set_status(httpd_req_t *req, const char *status) { req->status = status; }
void httpd_resp_set_type(httpd_req_t *, const char *) {}
void httpd_resp_set_hdr(httpd_req_t *, const char *, const char *) {}
int httpd_resp_send(httpd_req_t *req, const char *body, size_t length) {
    req->response.assign(body, length);
    return ESP_OK;
}
int64_t test_now = 0;
int64_t esp_timer_get_time() {
    if (test_now) return test_now;
    using namespace std::chrono;
    return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}
uint32_t esp_random() {
    static uint32_t next = 123456;
    return next++;
}
void esp_fill_random(void *data, size_t size) { std::memset(data, 0x35, size); }
constexpr int ESP_RST_SW = 3;
int reset_reason = 0;
int esp_reset_reason() { return reset_reason; }
int esp_flash_get_size(void *, uint32_t *size) { *size = 16 * 1024 * 1024; return ESP_OK; }
struct Board {
    static Board GetInstance() { return {}; }
    const char *name() { return "test-board"; }
};
void (*after_manifest)() = nullptr;
bool manifest_parse_local_app(const char *json, uint32_t, const char *, const char *, const char *, ManifestApp *) {
    if (after_manifest) after_manifest();
    return std::strcmp(json, "{}") == 0;
}
'''
        cases = r'''
httpd_req_t request(std::string data = "", const char *id = "1") {
    httpd_req_t req;
    req.headers = {{"Host","192.168.1.37"}, {"Origin","http://192.168.1.37"},
                   {"X-Xiaoke-Session","test-token"}, {"X-Xiaoke-Chunk",id}};
    req.payload = data;
    req.content_len = data.size();
    return req;
}
void await_range() {
    for (int i = 0; i < 1000; ++i) {
        {
            std::lock_guard<std::mutex> lock(transfer_mutex);
            if (transfer.phase == Phase::Read) return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    assert(false);
}
void check_pin_and_ipv4_boundary() {
    sta_address = inet_addr("192.168.255.254");
    test_now = 1000000;
    pin_number = 42;
    std::strcpy(access_code, "999999");
    assert(sync_pin() && std::strcmp(access_code, "000042") == 0);
    auto req = request();
    req.headers["Host"] = "192.168.255.254";
    req.headers["Origin"] = "http://192.168.255.254";
    req.headers["X-Xiaoke-PIN"] = access_code;
    login(&req);
    assert(req.status == "200 OK" && std::strlen(web_token) == 32);
    const std::string first_token = web_token;
    lan_install::stop();
    assert(!sta_address && !web_token[0] && !access_code[0] && login_until == 0);
    sta_address = inet_addr("192.168.255.254");
    assert(sync_pin() && std::strcmp(access_code, "000042") != 0);
    req.headers["X-Xiaoke-Session"] = first_token;
    start(&req);
    assert(req.status == "401 Unauthorized" && transfer.phase == Phase::Idle);
}

void check_sequential_reads() {
    sta_address = inet_addr("192.168.1.37");
    events = &event_buffer;
    std::strcpy(web_token, "test-token");
    std::strcpy(transfer.token, web_token);
    transfer.phase = transfer.active_stage = Phase::WritingApp;
    std::string first(kChunkLimit, 'x');
    uint8_t bytes[kChunkLimit + 1]{};
    bool read_ok = false;
    std::thread first_read([&] { read_ok = read_range(0, bytes, kChunkLimit, nullptr); });
    await_range();
    auto req = request(first, "1");
    chunk(&req);
    assert(req.status == "200 OK");
    first_read.join();
    assert(read_ok && std::memcmp(bytes, first.data(), kChunkLimit) == 0);

    std::thread last_read([&] { read_ok = read_range(kChunkLimit, bytes + kChunkLimit, 1, nullptr); });
    await_range();
    req = request();
    state(&req);
    assert(req.status == "200 OK" && req.response.find("\"length\":1,\"chunk\":2") != std::string::npos);
    req = request("z", "1");
    chunk(&req);
    assert(req.status == "409 Conflict");
    req = request("y", "2");
    chunk(&req);
    assert(req.status == "200 OK");
    last_read.join();
    assert(read_ok && bytes[kChunkLimit] == 'y');

    std::thread interrupted([&] { read_ok = read_range(0, bytes, 1, nullptr); });
    await_range();
    lan_install::stop();
    interrupted.join();
    assert(!read_ok && transfer.interrupted && transfer.destination == nullptr && !transfer.token[0]);
    assert(bytes[0] == 'x' && !read_range(0, bytes, 1, nullptr));
}

void check_session_at_commit(const std::string &scenario) {
    sta_address = inet_addr("192.168.1.37");
    events = &event_buffer;
    std::strcpy(web_token, "test-token");
    test_now = 99000000;
    login_until = 100;
    auto req = request("{}");
    if (scenario == "display-only") req.uri = "/install/display";
    if (scenario == "still-valid" || scenario == "display-only") {
        req.after_receive = [] { test_now = 99999999; };
    } else if (scenario == "expired") {
        req.after_receive = [] { test_now = 100000000; };
    } else if (scenario == "expired-in-validation") {
        after_manifest = [] { test_now = 100000000; };
    } else if (scenario == "rotated") {
        req.after_receive = [] { std::strcpy(web_token, "replacement-token"); };
    } else if (scenario == "address-changed") {
        req.after_receive = [] { sta_address = inet_addr("192.168.1.38"); };
    } else {
        assert(scenario == "busy");
        req.after_receive = [] {
            transfer.phase = Phase::Queued;
            transfer.queued_at = test_now - 100;
        };
    }
    start(&req);
    if (scenario == "still-valid" || scenario == "display-only") {
        assert(req.status == "202 Accepted" && transfer.phase == Phase::Queued);
        assert(transfer.display_only == (scenario == "display-only"));
        assert(transfer.queued_at == test_now && std::strcmp(transfer.token, "test-token") == 0);
    } else if (scenario == "busy") {
        assert(req.status == "409 Conflict" && transfer.phase == Phase::Queued);
        assert(transfer.queued_at == test_now - 100);
    } else {
        assert(req.status == "401 Unauthorized" && transfer.phase == Phase::Idle);
        assert(!transfer.token[0] && transfer.queued_at == 0 && login_until == 100);
    }
}
int main(int argc, char **argv) {
    if (argc == 2) {
        const std::string scenario(argv[1]);
        if (scenario == "pin-and-address") check_pin_and_ipv4_boundary();
        else if (scenario == "sequential-reads") check_sequential_reads();
        else check_session_at_commit(scenario);
        return 0;
    }
    sta_address = inet_addr("192.168.1.37");
    events = &event_buffer;
    test_now = 1000000;
    assert(sync_pin() && std::string(access_code) == "123456");
    test_now = 600 * 1000000;
    assert(!sync_pin() && std::string(access_code) == "123456");
    auto auth = request();
    auth.headers["X-Xiaoke-PIN"] = access_code;
    auth.headers["Origin"] = "http://another.example";
    login(&auth);
    assert(auth.status == "403 Forbidden" && pin_number == 123456);
    auth.headers["Origin"] = "http://192.168.1.37";
    login(&auth);
    assert(auth.status == "200 OK" && std::strlen(web_token) == 32);
    assert(sync_pin() && std::string(access_code) != auth.headers["X-Xiaoke-PIN"]);
    const std::string authenticated = web_token;
    auto rejected = request();
    rejected.headers["X-Xiaoke-PIN"] = auth.headers.at("X-Xiaoke-PIN");
    const auto used = pin_number;
    login(&rejected);
    assert(rejected.status == "403 Forbidden" && pin_number != used);
    assert(web_token == authenticated);
    const auto throttled = pin_number;
    assert(sync_pin());
    rejected.headers["X-Xiaoke-PIN"] = access_code;
    login(&rejected);
    assert(rejected.status == "429 Too Many Requests" && pin_number != throttled);
    test_now += 2 * 1000000;
    const auto before_missing = pin_number;
    auto missing = request();
    login(&missing);
    assert(missing.status == "403 Forbidden" && pin_number != before_missing);
    test_now += 2 * 1000000;
    assert(sync_pin());
    const std::string displayed = access_code;
    auto malformed = request("unexpected body");
    malformed.headers["X-Xiaoke-PIN"] = displayed;
    login(&malformed);
    assert(malformed.status == "403 Forbidden" && sync_pin());
    assert(std::string(access_code) != displayed && web_token == authenticated);
    auto upload = request("{}");
    upload.headers["X-Xiaoke-PIN"] = access_code;
    start(&upload);
    assert(upload.status == "401 Unauthorized" && transfer.phase == Phase::Idle);
    const auto before_install = pin_number;
    for (const auto size : {kManifestLimit, kManifestLimit + 1}) {
        auto sized = request(std::string(size, 'x'));
        sized.headers["X-Xiaoke-Session"] = authenticated;
        start(&sized);
        assert(sized.status == (size == kManifestLimit ? "400 Bad Request" : "413 Payload Too Large"));
        assert(transfer.phase == Phase::Idle && pin_number == before_install);
    }
    upload = request("invalid");
    upload.headers["X-Xiaoke-Session"] = authenticated;
    start(&upload);
    assert(upload.status == "400 Bad Request" && transfer.phase == Phase::Idle);
    upload = request("{}");
    upload.headers["X-Xiaoke-Session"] = authenticated;
    start(&upload);
    assert(upload.status == "202 Accepted" && transfer.phase == Phase::Queued);
    assert(pin_number == before_install);
    transfer.phase = Phase::Failed;
    upload.position = 0;
    start(&upload);
    assert(upload.status == "202 Accepted" && pin_number == before_install);
    test_now = int64_t(login_until) * 1000000;
    start(&upload);
    assert(upload.status == "401 Unauthorized");
    reboot_login.address = sta_address;
    restore_login(5, sta_address);
    assert(reboot_login.address == 0 && !web_token[0]);
    std::strcpy(web_token, authenticated.c_str());
    reset_reason = ESP_RST_SW;
    reboot_login.address = sta_address;
    restore_login(5, sta_address);
    assert(reboot_login.address == 0 && web_token == authenticated && login_until == kResumeWindow);
    restore_login(6, sta_address);
    assert(!web_token[0]);
    std::strcpy(web_token, authenticated.c_str());
    reboot_login.address = sta_address;
    restore_login(kResumeWindow, sta_address);
    assert(!web_token[0] && reboot_login.address == 0);
    test_now = 0;
    std::strcpy(transfer.token, "test-token");
    transfer.active_stage = Phase::Verifying;
    transfer.phase = Phase::Verifying;
    uint8_t bytes[4]{};
    bool read_ok = false;
    std::thread worker([&] { read_ok = read_range(4096, bytes, sizeof(bytes), nullptr); });
    await_range();
    auto req = request();
    state(&req);
    assert(req.status == "200 OK" && req.response.find("\"offset\":4096") != std::string::npos);
    req.headers["Host"] = "rebound.example";
    state(&req);
    assert(req.status == "403 Forbidden");
    req = request("abcd");
    req.headers["Origin"] = "http://another.example";
    chunk(&req);
    assert(req.status == "403 Forbidden");
    req = request("abcd");
    req.headers["X-Xiaoke-Session"] = "wrong";
    chunk(&req);
    assert(req.status == "401 Unauthorized");
    req = request("abcd", "2");
    chunk(&req);
    assert(req.status == "409 Conflict");
    req = request("abc");
    chunk(&req);
    assert(req.status == "409 Conflict");
    req = request("abcd");
    chunk(&req);
    assert(req.status == "200 OK");
    worker.join();
    assert(read_ok && std::memcmp(bytes, "abcd", sizeof(bytes)) == 0);
    req = request("abcd");
    chunk(&req);
    assert(req.status == "409 Conflict");
    req = request(std::string(4097, 'x'));
    chunk(&req);
    assert(req.status == "413 Payload Too Large");
    std::thread interrupted([&] { read_ok = read_range(0, bytes, sizeof(bytes), nullptr); });
    await_range();
    {
        std::lock_guard<std::mutex> lock(transfer_mutex);
        assert(transfer.phase == Phase::Read);
        sta_address = 0;
        xEventGroupSetBits(events, kChunkReady);
    }
    interrupted.join();
    assert(!read_ok && transfer.interrupted && transfer.destination == nullptr);
}
'''
        directory = tempfile.TemporaryDirectory()
        cls.addClassCleanup(directory.cleanup)
        path = Path(directory.name)
        cls.executable = path / "test"
        (path / "test.cc").write_text(stubs + declarations + production + cases)
        subprocess.run([
            shutil.which("c++"), "-std=c++17", "-pthread", "-Wall", "-Wextra", "-Werror",
            "-Wno-unused-const-variable", "-Wno-unused-variable", "-fsanitize=address,undefined",
            "-I" + str(ROOT / "main/manifest"), str(path / "test.cc"), "-o", str(cls.executable),
        ], check=True)

    def run_case(self, *args):
        subprocess.run([str(self.executable), *args], check=True, timeout=10)

    def test_origin_session_and_chunk_handoff(self):
        self.run_case()

    def test_start_honors_session_deadline_at_commit(self):
        for scenario in ("still-valid", "display-only", "expired", "expired-in-validation"):
            with self.subTest(scenario=scenario):
                self.run_case(scenario)

    def test_start_keeps_request_bound_to_session_and_address(self):
        for scenario in ("rotated", "address-changed"):
            with self.subTest(scenario=scenario):
                self.run_case(scenario)

    def test_concurrent_start_does_not_replace_queued_transfer(self):
        self.run_case("busy")

    def test_pin_retains_leading_zeroes_at_maximum_ipv4_text_width(self):
        self.run_case("pin-and-address")

    def test_exact_size_final_fragment_and_disconnect_cancel(self):
        self.run_case("sequential-reads")
