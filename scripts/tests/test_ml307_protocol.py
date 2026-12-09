"""Run actual ML307 parsers with UART-controlled payloads under sanitizers."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class Ml307ProtocolTests(unittest.TestCase):
    def test_at_fields_payloads_and_injection(self):
        compiler = shutil.which('c++')
        if not compiler:
            self.skipTest('C++ compiler unavailable')
        source = r'''
#include "Ml307Protocol.hpp"
#include <cassert>
#include <cstring>
#include <string>
int main(){
 using namespace ml307;
 for(auto s:{"xiaoke.click","cdn.xiaoke.click","192.168.1.1","a-b.test"})assert(Hostname(s));
 for(auto s:{"",".a","a.","a..b","-a.com","a-.com","a\";AT+MREBOOT=0","a\r\nAT","user@host","host:443","../foo"})assert(!Hostname(s));
 assert(!Hostname(std::string(64,'a')+".com"));
 uint32_t n=7;assert(Unsigned("4294967295",n)&&n==UINT32_MAX);
 for(auto s:{"-1","+1","1e2","4294967296","999999999999999",""})assert(!Unsigned(s,n));
 Fields f;assert(f.Parse(" \"rtcp\",0,4,\"0041ff80\"\r"));
 struct {uint64_t before;uint8_t bytes[8];uint64_t after;} out;
 memset(&out,0xa5,sizeof(out));size_t length=0;
 assert(TcpPayload(f,out.bytes,8,length)&&length==4);
 assert(out.bytes[0]==0 && out.bytes[1]==65 && out.bytes[2]==255 && out.bytes[3]==128);
 for(auto s:{"\"rtcp\",0,4,\"0041ff8z\"","\"rtcp\",0,5,\"0041ff80\"","\"rtcp\",1,4,\"0041ff80\"","\"rtcp\",0,4294967295,\"00\"","\"rtcp\",0,0,\"\"","\"rtcp\",0,4,\"0041ff80\",0"}){
  assert(f.Parse(s));auto previous=out;
  assert(!TcpPayload(f,out.bytes,8,length));assert(!memcmp(&previous,&out,sizeof out));
 }
 for(auto s:{"\"rtcp,0,4,\"00","\"rtcp\"garbage,0","a,b,c,d,e,f,g,h,i","a\"b"})assert(!f.Parse(s));
 // Every prefix is either a fully valid field list or a safely rejected partial response.
 const std::string line="\"rtcp\",0,4,\"0041ff80\"";
 for(size_t i=0;i<=line.size();i++)if(f.Parse(std::string_view(line).substr(0,i))){
  uint8_t b[8]={};size_t count=0;
  const bool ok=TcpPayload(f,b,sizeof b,count);assert(!ok || (i==line.size() && count==4));
 }
 assert(out.before==UINT64_C(0xa5a5a5a5a5a5a5a5)&&out.after==out.before);
}
'''
        with tempfile.TemporaryDirectory(prefix='xiaoke-ml307-') as directory:
            path = Path(directory)
            (path/'test.cpp').write_text(source)
            subprocess.run([compiler,'-std=c++20','-Wall','-Wextra','-Werror',
                            '-fsanitize=address,undefined','-I',str(ROOT/'main/network'),
                            str(path/'test.cpp'),'-o',str(path/'test')],
                           check=True,capture_output=True,text=True)
            result = subprocess.run([str(path/'test')],capture_output=True,text=True)
            self.assertEqual(result.returncode,0,result.stderr)

    def test_single_at_tls_channel_reads_writes_and_releases(self):
        source = (ROOT / 'main/network/ml307_network.cpp').read_text()
        start = source.index('int Ml307Network::Send(')
        core = source[start:source.index('esp_transport_handle_t Ml307Network::CreateTlsTransport()', start)]
        with tempfile.TemporaryDirectory(prefix='xiaoke-ml307-channel-') as directory:
            path = Path(directory)
            fixture = path / 'test.cpp'
            fixture.write_text(r'''
#include <algorithm>
#include <array>
#include <cassert>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

constexpr int MBEDTLS_ERR_SSL_INTERNAL_ERROR = -1, MBEDTLS_ERR_SSL_TIMEOUT = -2;
constexpr int MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY = -3, MBEDTLS_ERR_SSL_WANT_READ = -4;
constexpr int MBEDTLS_ERR_SSL_WANT_WRITE = -5, MBEDTLS_SSL_IS_CLIENT = 0;
constexpr int MBEDTLS_SSL_TRANSPORT_STREAM = 0, MBEDTLS_SSL_PRESET_DEFAULT = 0;
constexpr int MBEDTLS_SSL_VERIFY_REQUIRED = 2, ESP_OK = 0, PSA_SUCCESS = 0;
#define ESP_LOGW(...) ((void)0)

struct mbedtls_ssl_config { bool verify = false; };
struct mbedtls_ssl_context {
  void *bio = nullptr;
  int (*send)(void *, const unsigned char *, size_t) = nullptr;
  int (*receive)(void *, unsigned char *, size_t) = nullptr;
};
using esp_transport_handle_t = void *;
void *esp_transport_get_context_data(void *t) { return t; }
int64_t Deadline(unsigned timeout) { return timeout; }
unsigned Remaining(int64_t until) { return static_cast<unsigned>(until); }
bool rejected_certificate = false;
int psa_crypto_init() { return PSA_SUCCESS; }
int esp_crt_bundle_attach(mbedtls_ssl_config *) { return ESP_OK; }
void mbedtls_ssl_init(mbedtls_ssl_context *s) { *s = {}; }
void mbedtls_ssl_free(mbedtls_ssl_context *) {}
void mbedtls_ssl_config_init(mbedtls_ssl_config *c) { *c = {}; }
void mbedtls_ssl_config_free(mbedtls_ssl_config *) {}
int mbedtls_ssl_config_defaults(mbedtls_ssl_config *, int, int, int) { return 0; }
void mbedtls_ssl_conf_authmode(mbedtls_ssl_config *cfg, int mode) {
  cfg->verify = mode == MBEDTLS_SSL_VERIFY_REQUIRED;
}
int mbedtls_ssl_setup(mbedtls_ssl_context *, const mbedtls_ssl_config *cfg) {
  assert(cfg->verify);
  return 0;
}
int mbedtls_ssl_set_hostname(mbedtls_ssl_context *, const char *host) {
  return std::strcmp(host, "hub.test");
}
void mbedtls_ssl_set_bio(mbedtls_ssl_context *s, void *bio,
                         decltype(s->send) send, decltype(s->receive) receive, void *) {
  *s = {bio, send, receive};
}
int mbedtls_ssl_handshake(mbedtls_ssl_context *) { return 0; }
uint32_t mbedtls_ssl_get_verify_result(const mbedtls_ssl_context *) {
  return rejected_certificate;
}
size_t mbedtls_ssl_get_bytes_avail(mbedtls_ssl_context *) { return 0; }
int mbedtls_ssl_read(mbedtls_ssl_context *s, unsigned char *out, size_t n) {
  return s->receive(s->bio, out, n);
}
int mbedtls_ssl_write(mbedtls_ssl_context *s, const unsigned char *in, size_t n) {
  return s->send(s->bio, in, n);
}

struct Ml307Network {
  struct Session;
  bool leased_ = false, socket_ = false, fault_ = false, sent_ = false;
  bool modem_responds = true;
  size_t size_ = 0, read_ = 0, expected_send_ = 0;
  std::array<unsigned char, 8> received_ = {};
  std::string last_command;
  int closes = 0;
  bool Open(const char *, int) { return socket_ = true; }
  void Close() { socket_ = false; ++closes; }
  bool Command(const char *line, int) { last_command = line; return true; }
  bool Wait(const bool &, int) { return modem_responds; }
  bool Pump(unsigned) { socket_ = false; return true; }
  int Send(const unsigned char *, size_t);
  int Receive(unsigned char *, size_t, unsigned);
};
''' + core + r'''
int main() {
  Ml307Network modem;
  Ml307Network::Session voice(modem), catalog(modem);
  using Session = Ml307Network::Session;
  assert(Session::Connect(&voice, "hub.test", 443, 200) == 0 && voice.owns);
  assert(Session::Connect(&catalog, "hub.test", 443, 200) < 0 && errno == EBUSY);
  assert(!catalog.owns && modem.closes == 0 && Session::PollWrite(&voice, 10) == 1);
  const char pcm[] = {0, 1, char(0xff), 0x7f};
  assert(Session::Write(&voice, pcm, sizeof pcm, 30) == 4);
  assert(modem.last_command == "AT+MIPSEND=0,4,0001FF7F");
  std::array<char, 731> limit{};
  assert(Session::Write(&voice, limit.data(), limit.size(), 30) == 730);
  assert(modem.expected_send_ == 730);
  modem.modem_responds = false;
  assert(Session::Write(&voice, pcm, sizeof pcm, 30) < 0);
  modem.modem_responds = true;
  modem.read_ = 7;
  modem.size_ = 4;
  for (size_t i = 0; i < sizeof pcm; ++i)
    modem.received_[(7 + i) % modem.received_.size()] = pcm[i];
  char data[4]{};
  assert(Session::PollRead(&voice, 30) == 1);
  assert(Session::Read(&voice, data, 2, 30) == 2);
  assert(Session::Read(&voice, data + 2, 2, 30) == 2);
  assert(std::memcmp(data, pcm, sizeof pcm) == 0);
  assert(Session::Read(&voice, data, 4, 30) == 0);
  assert(Session::PollWrite(&voice, 30) < 0);
  voice.Close();
  rejected_certificate = true;
  assert(Session::Connect(&catalog, "hub.test", 443, 200) < 0 && !modem.leased_);
  rejected_certificate = false;
  assert(Session::Connect(&catalog, "hub.test", 443, 200) == 0 && catalog.owns);
  assert(Session::Write(&catalog, "GET", 3, 30) == 3);
  assert(modem.last_command == "AT+MIPSEND=0,3,474554");
}
''')
            subprocess.run([shutil.which('c++'), '-std=c++20', '-Wall', '-Wextra', '-Werror',
                            '-fsanitize=address,undefined', str(fixture), '-o', str(path/'test')], check=True)
            subprocess.run([str(path/'test')], check=True, timeout=10)


if __name__ == '__main__':
    unittest.main()
