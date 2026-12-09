#pragma once
#include "esp_transport.h"
#include "lwip/sockets.h"
#include "lwip/tcp.h"

inline bool VoiceLowLatencySocket(esp_transport_handle_t transport) {
  const int fd = esp_transport_get_socket(transport);
  if (fd < 0)
    return false;
  const int enabled = 1;
  return setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &enabled, sizeof(enabled)) == 0;
}
