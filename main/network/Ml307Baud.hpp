#pragma once
#include <initializer_list>
namespace ml307 {
// 16 kHz PCM plus hexadecimal AT framing exceeds a 115200-baud UART.
// Negotiate the native ML307's supported 921600 rate once during setup;
// acknowledge at the old rate, switch the host, then verify at the new rate.
template<class Select, class Probe, class Upgrade>
bool ConfigureBaud(Select select, Probe probe, Upgrade upgrade) {
  for (int rate : {921600, 115200}) {
    if (!select(rate)) return false;
    if (!probe()) continue;
    if (rate == 921600) return true;
    return upgrade() && select(921600) && probe();
  }
  return false;
}
} // namespace ml307
