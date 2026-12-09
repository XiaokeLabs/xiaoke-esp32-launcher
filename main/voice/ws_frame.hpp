#pragma once
#include "esp_transport_ws.h"

// ESP-IDF consumes ping/pong frames and reports zero payload bytes.
inline bool VoiceReadEnded(esp_transport_handle_t ws, int size) {
  return size < 0 || (size == 0 && esp_transport_ws_get_read_opcode(ws) ==
                                       WS_TRANSPORT_OPCODES_CLOSE);
}

// Every command and PCM chunk is a complete WebSocket message. ESP-IDF's raw
// writer preserves the supplied FIN bit; it does not add it for the caller.
inline bool VoiceSendMessage(esp_transport_handle_t ws,
                             ws_transport_opcodes_t opcode, const char *data,
                             int size, int timeout_ms) {
  if (opcode != WS_TRANSPORT_OPCODES_TEXT &&
      opcode != WS_TRANSPORT_OPCODES_BINARY)
    return false;
  const auto complete = static_cast<ws_transport_opcodes_t>(
      opcode | WS_TRANSPORT_OPCODES_FIN);
  return esp_transport_ws_send_raw(ws, complete, data, size, timeout_ms) == size;
}
