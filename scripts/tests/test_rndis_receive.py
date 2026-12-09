"""Execute production USB RNDIS receive loop against fragmented/adversarial frames."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class RndisReceiveTests(unittest.TestCase):
    def test_receive_bounds_and_fragmentation(self):
        compiler = shutil.which('cc')
        if not compiler:
            self.skipTest('C compiler unavailable')
        source = (ROOT/'optional_components/iot_usbh_rndis/iot_usbh_rndis.c').read_text()
        a = source.index('static void _usbh_rndis_recv_data_cb(')
        b = source.index('\nstatic void _usbh_rndis_notif_cb', a)
        setup = r'''
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "rndis_packet_bounds.h"
typedef void *usbh_cdc_port_handle_t;
#define ESP_OK 0
#define pdMS_TO_TICKS(x) (x)
#define ESP_LOGW(...) ((void)0)
typedef struct Mediator {
 void (*stack_input_info)(struct Mediator*,uint8_t*,size_t,void*);
 void (*stack_input)(struct Mediator*,uint8_t*,size_t);
} Mediator;
typedef struct {
 Mediator *mediator; size_t rx_pending_data_len;
 uint8_t rx_message[XIAOKE_RNDIS_MAX_MESSAGE];
} usbh_rndis_t;
static uint8_t input[16384];static size_t at,end,packets,flushes;static int short_read;
static int usbh_cdc_get_rx_buffer_size(void *port,size_t *n){(void)port;*n=end-at;return 0;}
static int usbh_cdc_read_bytes(void *port,uint8_t *out,size_t *n,int timeout){
 (void)port;(void)timeout;assert(*n<=end-at);
 if(short_read && *n)--*n;
 memcpy(out,input+at,*n);at+=*n;return 0;
}
static void usbh_cdc_flush_rx_buffer(void *port){(void)port;at=end;++flushes;}
static void receive(Mediator *m,uint8_t *data,size_t n){
 (void)m;assert(n==60);for(size_t i=0;i<n;++i)assert(data[i]==(uint8_t)i);
 ++packets;free(data);
}
static void put32(size_t p,uint32_t v){for(unsigned i=0;i<4;i++)input[p+i]=(uint8_t)(v>>(8*i));}
static size_t frame(size_t p,size_t prefix,size_t suffix){
 memset(input+p,0,44+prefix+60+suffix);put32(p,1);put32(p+4,44+prefix+60+suffix);
 put32(p+8,36+prefix);put32(p+12,60);
 for(size_t i=0;i<60;++i)input[p+44+prefix+i]=(uint8_t)i;
 return 44+prefix+60+suffix;
}
'''
        test = r'''
int main(void){
 Mediator med={.stack_input=receive};usbh_rndis_t r={.mediator=&med};
 // Every split point, including partial header, payload and trailing padding.
 for(size_t split=0;split<120;split++){
  const size_t length=frame(0,8,8);at=0;end=split;packets=flushes=0;r.rx_pending_data_len=0;
  _usbh_rndis_recv_data_cb(NULL,&r);assert(packets==0 && flushes==0);
  end=length;_usbh_rndis_recv_data_cb(NULL,&r);assert(packets==1 && at==end && !flushes);
 }
 // Coalesced packets plus partial next header.
 size_t n=frame(0,4,12);n+=frame(n,0,0);n+=frame(n,12,4);
 at=0;end=n;packets=flushes=0;_usbh_rndis_recv_data_cb(NULL,&r);assert(packets==3 && !flushes);
 // Device-controlled integers cannot wrap pointer arithmetic or cause huge allocation.
 const uint32_t invalid[]={0,1,13,35,43,2049,0x7fffffff,0xfffffffc,0xffffffff};
 for(size_t field=4;field<=12;field+=4)for(size_t i=0;i<sizeof invalid/sizeof invalid[0];i++){
  if(field==12 && (invalid[i]==35 || invalid[i]==43))continue; // valid short Ethernet frames
  end=frame(0,0,0);put32(field,invalid[i]);at=0;r.rx_pending_data_len=0;packets=flushes=0;
  _usbh_rndis_recv_data_cb(NULL,&r);
  assert(!packets);
  assert(r.rx_pending_data_len<=2048);
 }
 for(size_t field=16;field<44;field+=4){
  end=frame(0,0,0);put32(field,0xffffffff);at=0;r.rx_pending_data_len=0;flushes=0;
  _usbh_rndis_recv_data_cb(NULL,&r);assert(flushes==1 && !r.rx_pending_data_len);
 }
 end=frame(0,0,0);at=0;r.rx_pending_data_len=0;short_read=1;flushes=0;
 _usbh_rndis_recv_data_cb(NULL,&r);assert(flushes==1 && !r.rx_pending_data_len);short_read=0;
 // Drop safely when the network stack isn't attached; no leaked payload.
 med.stack_input=NULL;end=frame(0,0,0);at=0;r.rx_pending_data_len=0;
 _usbh_rndis_recv_data_cb(NULL,&r);assert(at==end);
}
'''
        with tempfile.TemporaryDirectory(prefix='xiaoke-rndis-') as directory:
            path = Path(directory)
            (path/'test.c').write_text(setup+source[a:b]+test)
            subprocess.run([compiler,'-std=c11','-Wall','-Wextra','-Werror',
                            '-fsanitize=address,undefined','-I',
                            str(ROOT/'optional_components/iot_usbh_rndis/priv_include'),
                            str(path/'test.c'),'-o',str(path/'test')],
                           check=True,capture_output=True,text=True)
            result = subprocess.run([str(path/'test')],capture_output=True,text=True)
            self.assertEqual(result.returncode,0,result.stderr)


if __name__ == '__main__':
    unittest.main()
