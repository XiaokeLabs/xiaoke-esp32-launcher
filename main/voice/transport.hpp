#pragma once
#include "esp_transport_ssl.h"
#include "esp_crt_bundle.h"
// AT modules already implement verified TLS in their native transport. SSL
// configuration APIs must only receive ESP-IDF's SSL transport context.
template<class BoardType>
esp_transport_handle_t CreateVoiceTransport(BoardType &board){
 if(board.NeedsHttpTransport())return board.CreateHttpTransport();
 auto parent=esp_transport_ssl_init();
 if(parent)esp_transport_ssl_crt_bundle_attach(parent,esp_crt_bundle_attach);
 return parent;
}
