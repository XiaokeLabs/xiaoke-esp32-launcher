"""Exercise the vendored RPC codec and checked copy boundary with hostile data."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class HostedProtocolTests(unittest.TestCase):
    def test_codec_and_fixed_buffer_bounds(self):
        compiler = shutil.which('cc')
        if not compiler:
            self.skipTest('C compiler unavailable')
        hosted = ROOT / 'optional_components/esp_hosted'
        with tempfile.TemporaryDirectory(prefix='xiaoke-hosted-') as directory:
            path = Path(directory)
            (path/'test.c').write_text(r'''
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include "esp_hosted_rpc.pb-c.h"
#include "rpc_checked_bytes.h"
int main(void) {
    struct { uint8_t before[8], bytes[6], after[8]; } buffer;
    memset(&buffer, 0xa5, sizeof buffer);
    uint8_t input[2048]; memset(input, 0x5a, sizeof input);
    assert(!rpc_checked_bytes(buffer.bytes, sizeof buffer.bytes, input, 7));
    assert(!rpc_checked_bytes(buffer.bytes, sizeof buffer.bytes, NULL, 1));
    for (size_t i=0;i<sizeof buffer;i++) assert(((uint8_t *)&buffer)[i]==0xa5);
    assert(rpc_checked_bytes(buffer.bytes, sizeof buffer.bytes, input, 6));
    assert(!memcmp(buffer.bytes,input,6));
    assert(rpc_checked_bytes(buffer.bytes, sizeof buffer.bytes, NULL, 0));
    for (size_t i=0;i<6;i++) assert(!buffer.bytes[i]);
    for (size_t i=0;i<8;i++) assert(buffer.before[i]==0xa5 && buffer.after[i]==0xa5);

    // Generated 1.4.1 descriptors must work with the maintained 1.5.2 runtime.
    Rpc message=RPC__INIT;
    RpcEventStaConnected event=RPC__EVENT__STA_CONNECTED__INIT;
    WifiEventStaConnected station=WIFI_EVENT_STA_CONNECTED__INIT;
    station.ssid.data=input;station.ssid.len=sizeof input;station.ssid_len=sizeof input;
    event.sta_connected=&station;
    message.msg_type=RPC_TYPE__Event;message.msg_id=RPC_ID__Event_StaConnected;
    message.payload_case=RPC__PAYLOAD_EVENT_STA_CONNECTED;message.event_sta_connected=&event;
    uint8_t encoded[4096];size_t size=rpc__get_packed_size(&message);
    assert(size<sizeof encoded && rpc__pack(&message,encoded)==size);
    Rpc *decoded=rpc__unpack(NULL,size,encoded);assert(decoded);
    assert(decoded->event_sta_connected->sta_connected->ssid.len==sizeof input);
    assert(!rpc_checked_bytes(buffer.bytes,sizeof buffer.bytes,
        decoded->event_sta_connected->sta_connected->ssid.data,
        decoded->event_sta_connected->sta_connected->ssid.len));
    rpc__free_unpacked(decoded,NULL);
    // Truncation and deterministic malformed wire inputs run under ASan/UBSan.
    for(size_t n=0;n<size;n++) {
        decoded=rpc__unpack(NULL,n,encoded);if(decoded)rpc__free_unpacked(decoded,NULL);
    }
    uint32_t seed=0x78a901;
    for(unsigned round=0;round<6000;round++) {
        size_t n=round%sizeof input;
        for(size_t i=0;i<n;i++){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;input[i]=(uint8_t)seed;}
        decoded=rpc__unpack(NULL,n,input);if(decoded)rpc__free_unpacked(decoded,NULL);
    }
    return 0;
}
''')
            command = [compiler, '-std=c11', '-g', '-fsanitize=address,undefined',
                       '-fno-omit-frame-pointer',
                       '-I'+str(hosted/'common/protobuf-c'),
                       '-I'+str(hosted/'common/proto'),
                       '-I'+str(hosted/'host/drivers/rpc/core'),
                       str(path/'test.c'),
                       str(hosted/'common/protobuf-c/protobuf-c/protobuf-c.c'),
                       str(hosted/'common/proto/esp_hosted_rpc.pb-c.c'),
                       '-o', str(path/'test')]
            subprocess.run(command, check=True, capture_output=True, text=True)
            subprocess.run([str(path/'test')], check=True, capture_output=True, text=True)


if __name__ == '__main__':
    unittest.main()
