#pragma once

#include "esp_netif_ip_addr.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

#include <atomic>

/** Minimal captive-portal DNS: answer every A query with the SoftAP gateway. */
class DnsServer {
public:
    DnsServer() = default;
    ~DnsServer() { Stop(); if (stopped_) vSemaphoreDelete(stopped_); }

    void Start(esp_ip4_addr_t gateway);
    void Stop();

private:
    void Run();

    int port_ = 53;
    int fd_ = -1;
    esp_ip4_addr_t gateway_{};
    std::atomic<bool> running_{false};
    TaskHandle_t task_ = nullptr;
    SemaphoreHandle_t stopped_ = nullptr;
};
