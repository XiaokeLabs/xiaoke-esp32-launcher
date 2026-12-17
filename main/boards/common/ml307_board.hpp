#pragma once
#include "ml307_network.hpp"
#include <utility>

// 传输与显示正交组合：OLED/SPI 板只提供 modem 引脚，不复制网络或商店业务。
// 每个独立 App 仍自行重建原生网络，本类只链接进 Base。
template <class DisplayBoard> class Ml307Board : public DisplayBoard {
public:
  template <class... Args>
  Ml307Board(int tx, int rx, int dtr, Args &&...args)
      : DisplayBoard(std::forward<Args>(args)...), network_(tx, rx, dtr) {}
  bool StartNetwork() override { return network_.Start(); }
  bool SupportsWifiSetup() const override { return false; }
  bool ConfigureNetwork() override { return network_.Start(); }
  bool NetworkConnected() const override { return network_.Connected(); }
  bool SynchronizeClock() override { return network_.SynchronizeClock(); }
  bool NeedsHttpTransport() const override { return true; }
  esp_transport_item_t *CreateHttpTransport() override {
    return network_.CreateTlsTransport();
  }
  const char *NetworkSetupHint() const override {
    return "Insert SIM / check mobile signal";
  }

private:
  mutable Ml307Network network_;
};
