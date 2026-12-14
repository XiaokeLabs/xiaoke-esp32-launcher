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
            "esp_err_t chunk(", "bool read_range(", "void finish(", "void lan_install::stop(", "bool lan_install::run(",
        ))
        header = (ROOT / 'main/app_manager/AppManager.hpp').read_text()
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
#include "http_client.h"
#include "AppRegistry.hpp"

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
size_t httpd_req_get_hdr_value_len(httpd_req_t *req, const char *name) {
    const auto it = req->headers.find(name);
    return it == req->headers.end() ? 0 : it->second.size();
}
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
        stubs += function(header, 'struct PendingLayout') + ';\n'
        stubs += r'''
struct Part { uint32_t address, size; uint8_t subtype; };
Part installed_part{0x200000,0x40000,16};
unsigned display_saves=0, tail_checks=0;
bool tail_ok=false;
bool http_reconcile_installed_tail(AppManager *, const InstalledAppRecord &, const ManifestApp &) {
    ++tail_checks;
    return tail_ok;
}
bool partition_image_digest(const Part* part, size_t size, char* out) {
    if (part!=&installed_part || size!=installed_part.size) return false;
    memset(out,'a',64); out[64]=0; return true;
}
bool app_registry_load(AppRegistry* registry) {
    auto& r=registry->apps[0];
    r.valid=1; r.address=0x200000; r.size=0x40000; r.subtype=16;
    strcpy(r.id,"test"); strcpy(r.version,"1"); strcpy(r.label,"app");
    registry->count=1; return true;
}
const InstalledAppRecord* app_registry_find(const AppRegistry& registry,const char* id) {
    return !strcmp(registry.apps[0].id,id) ? &registry.apps[0] : nullptr;
}
bool app_registry_save_display(const InstalledAppRecord&,const char*,const char*,const CardIcon*,uint32_t length) {
    assert(length==installed_part.size); ++display_saves; return true;
}
class AppManager {
public:
    bool queued=false, read_error=false, staged=false;
    int writes=0, cancels=0, installs=0;
    ManifestApp request{};
    InstallTask owner{};
    PendingLayout layout{};
    bool running_from_factory() const {return true;}
    bool load_pending_layout(PendingLayout* out,bool* absent) {
        *absent=!staged && !read_error; *out=layout; return staged;
    }
    bool take_pending_install(ManifestApp* out, InstallTask* task, bool* absent) {
        *absent=!queued && !read_error;
        if (queued) {*out=request; *task=owner;}
        return queued;
    }
    bool queue_install(const ManifestApp& app,const InstallTask& task) {
        ++writes; queued=true; request=app; owner=task; return true;
    }
    bool set_install_phase(InstallPhase phase) {owner.phase=phase;return true;}
    const Part* find_app_partition(const char* label) {return !strcmp(label,"app") ? &installed_part : nullptr;}
};
bool local_install_artifact(const ManifestApp&, AppManager* manager, LocalInstallRead,
                            InstallProgress,void*,const CardIcon*,bool replace) {
    ++manager->installs;
    assert(replace==manager->owner.replace);
    return replace;
}
const char* http_install_error() {return kInstallReplaceRequired;}
const char* http_handle_failed_install(const ManifestApp&,AppManager* m,const InstallTask*,const char*) {
    m->owner.phase=InstallPhase::Replace; return "replace";
}
bool http_cancel_install(AppManager* m,bool*) {
    assert(m->owner.phase==InstallPhase::Cancelling);
    ++m->cancels; m->queued=false; return true;
}
void vTaskDelay(int) {}
void esp_restart() {assert(false);}
namespace lan_install {bool run(AppManager*,ManifestApp&,InstallProgress,void*,bool&,const char*&);}
'''
        declarations += function(source, 'struct ProgressObserver') + ';\n'
        declarations += function(source, 'void update_browser_progress(') + '\n' + function(source, 'void progress(')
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
    if (scenario == "replace" || scenario == "cancel" || scenario == "unsupported" || scenario == "display-decision") {
        req.headers["X-Xiaoke-Decision"] = scenario == "display-decision" ? "replace" : scenario;
        if (scenario == "display-decision") req.uri = "/install/display";
        start(&req);
        if (scenario == "unsupported" || scenario == "display-decision") {
            assert(req.status == "400 Bad Request" && transfer.phase == Phase::Idle);
        } else {
            assert(req.status == "202 Accepted" && transfer.phase == Phase::Queued);
            assert(transfer.decision == (scenario == "cancel" ? ReplaceDecision::Cancel : ReplaceDecision::Confirm));
        }
        return;
    }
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
void check_display_only() {
    check_session_at_commit("display-only");
    strcpy(upload_manifest.id,"test"); strcpy(upload_manifest.version,"1");
    memset(upload_manifest.sha256,'a',64);
    memset(upload_manifest.app_sha256,'a',64);
    upload_manifest.size=upload_manifest.app_image_size=installed_part.size;
    AppManager manager;
    const auto run=[&] {
        ManifestApp app{};
        bool cancelled=false;
        const char* error=nullptr;
        transfer.phase=Phase::Queued;
        return lan_install::run(&manager,app,nullptr,nullptr,cancelled,error);
    };
    upload_manifest.sha256[0]=upload_manifest.app_sha256[0]='b';
    assert(!run() && !strcmp(transfer.error,"checksum"));
    upload_manifest.sha256[0]=upload_manifest.app_sha256[0]='a';
    ++installed_part.address;
    assert(!run() && !strcmp(transfer.error,"checksum"));
    --installed_part.address;
    ++upload_manifest.version[0];
    assert(!run() && !strcmp(transfer.error,"checksum"));
    --upload_manifest.version[0];
    manager.queued=true;
    assert(!run() && !strcmp(transfer.error,"pending"));
    manager.queued=false;
    assert(tail_checks==0 && !run() && !strcmp(transfer.error,"storage"));
    tail_ok=true;
    upload_manifest.description[0]=upload_manifest.publisher[0]=0;
    assert(run() && tail_checks==2 && !display_saves);
    strcpy(upload_manifest.description,"existing app");
    assert(run() && tail_checks==3 && display_saves==1 && transfer.phase==Phase::Done);
    assert(!manager.writes && !manager.installs);
}
void check_paused_request() {
    sta_address=inet_addr("192.168.1.37");
    strcpy(upload_manifest.bin_url,kLANInstallSource);
    strcpy(upload_manifest.id,"test"); strcpy(upload_manifest.version,"1");
    memset(upload_manifest.sha256,'a',64);
    AppManager manager;
    ManifestApp app{};
    const char* error=nullptr;
    bool cancelled=false;
    const auto run=[&](ReplaceDecision decision) {
        transfer=Transfer{}; transfer.phase=Phase::Queued; transfer.decision=decision;
        return lan_install::run(&manager,app,nullptr,nullptr,cancelled,error);
    };
    const auto approve=ReplaceDecision::Confirm, cancel=ReplaceDecision::Cancel, normal=ReplaceDecision::None;
    assert(!run(approve) && !manager.installs && !manager.writes);
    manager.read_error=true;
    assert(!run(normal) && !strcmp(transfer.error,"storage") && !manager.writes);
    manager.read_error=false;
    assert(!run(normal) && !strcmp(transfer.error,"replace") && manager.queued);
    assert(!run(normal) && manager.installs==1 && manager.writes==1);
    manager.owner.user=2; manager.owner.device=3;
    assert(!run(approve) && !run(cancel) && !manager.cancels && manager.writes==1);
    manager.owner.user=manager.owner.device=0;
    manager.request.sha256[0]='c';
    assert(!run(approve) && !run(cancel) && !manager.cancels && manager.writes==1);
    manager.request.sha256[0]='A';
    assert(run(cancel) && cancelled && !manager.queued && manager.cancels==1);
    assert(!run(approve) && !manager.queued && manager.writes==1);
    assert(!run(normal) && manager.queued);
    assert(run(approve) && !cancelled && manager.owner.replace && manager.installs==3);
    assert(run(normal) && manager.owner.replace && manager.installs==4);
}
int main(int argc, char **argv) {
    if (argc == 2) {
        const std::string scenario(argv[1]);
        if (scenario == "paused-request") check_paused_request();
        else if (scenario == "display-repair") check_display_only();
        else if (scenario == "pin-and-address") check_pin_and_ipv4_boundary();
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
            "-I" + str(ROOT / "main/manifest"), "-I" + str(ROOT / "main/network"),
            "-I" + str(ROOT / "main/app_manager"), str(path / "test.cc"), "-o", str(cls.executable),
        ], check=True)

    def run_case(self, *args):
        subprocess.run([str(self.executable), *args], check=True, timeout=10)

    def test_display_repair_only_passes_a_verified_slot_and_length(self):
        self.run_case("display-repair")

    def test_paused_replacement_is_scoped_and_resumes(self):
        self.run_case("paused-request")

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

    def test_only_install_endpoint_accepts_explicit_replacement_decision(self):
        for scenario in ("replace", "cancel", "unsupported", "display-decision"):
            with self.subTest(scenario=scenario):
                self.run_case(scenario)

    def test_concurrent_start_does_not_replace_queued_transfer(self):
        self.run_case("busy")

    def test_pin_retains_leading_zeroes_at_maximum_ipv4_text_width(self):
        self.run_case("pin-and-address")

    def test_exact_size_final_fragment_and_disconnect_cancel(self):
        self.run_case("sequential-reads")

    @unittest.skipUnless(shutil.which("node"), "Node.js is required for the upload page")
    def test_browser_replacement_retry_and_decline(self):
        source = (ROOT / "main/network/local_web/install.js").read_text()
        begin = source.index("async function install(release)")
        install = source[begin:source.index("for (const input of [binary, manifest])", begin)]
        harness = r"""
const assert = require('node:assert/strict');
const Done = 8, Restart = 7, Failed = 10;
const progress = {removeAttribute() {}}, localCatalogs = {en: {replace: '', space: '', cancelled: ''}};
const setStatus = () => {}, reconnect = async () => {}, t = value => value, failure = code => ({code});
let states, starts, confirmations, answer;
const window = {confirm(message) {assert.equal(message, 'replace'); confirmations++; return answer;}};
async function call(path, data) {
    if (path === 'state') {assert.ok(states.length); return states.shift();}
    assert.equal(path, 'start');
    assert.equal(data.body, 'same-manifest');
    starts.push(data.decision);
}
async function scenario(results, confirm, decisions, prompts, expectedError) {
    states = results.map(value => typeof value === 'string' ? {phase: Failed, error: value} : {phase: value});
    starts = []; confirmations = 0; answer = confirm;
    const attempt = install({json: 'same-manifest'});
    if (expectedError) await assert.rejects(attempt, e => e.code === expectedError);
    else await attempt;
    assert.deepEqual(starts, decisions);
    assert.equal(confirmations, prompts);
    assert.equal(states.length, 0);
}
(async () => {
    await scenario(['replace', Restart, Done], true, [undefined, 'replace', undefined], 1);
    await scenario(['replace', 'cancelled'], false, [undefined, 'cancel'], 1, 'cancelled');
    await scenario(['space'], true, [undefined], 0, 'space');
    await scenario(['replace', 'replace'], true, [undefined, 'replace'], 1, 'replace');
})().catch(e => {console.error(e); process.exitCode = 1;});
"""
        subprocess.run([shutil.which("node"), "-e", install + harness], check=True, timeout=10)
