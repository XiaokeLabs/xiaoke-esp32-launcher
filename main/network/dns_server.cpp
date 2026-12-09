#include "dns_server.h"

#include <cerrno>
#include <cstring>
#include <unistd.h>

#include "esp_log.h"
#include "esp_netif.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"

static const char *TAG = "dns_portal";

void DnsServer::Start(esp_ip4_addr_t gateway)
{
    if (running_) {
        Stop();
    }
    gateway_ = gateway;
    if (!stopped_) stopped_ = xSemaphoreCreateBinary();
    if (!stopped_) return;
    (void)xSemaphoreTake(stopped_, 0);

    fd_ = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd_ < 0) {
        ESP_LOGE(TAG, "socket failed");
        return;
    }

    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = gateway_.addr;
    addr.sin_port = htons(port_);
    if (bind(fd_, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) < 0) {
        ESP_LOGE(TAG, "bind :%d failed", port_);
        close(fd_);
        fd_ = -1;
        return;
    }

    timeval timeout = {0, 100000};
    if (setsockopt(fd_, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) != 0) {
        close(fd_); fd_ = -1; return;
    }
    running_ = true;
    if (xTaskCreate(
        [](void *arg) {
            static_cast<DnsServer *>(arg)->Run();
            vTaskDelete(nullptr);
        },
        "dns_portal", 4096, this, 5, &task_) != pdPASS) {
        running_ = false; close(fd_); fd_ = -1; return;
    }
    ESP_LOGI(TAG, "captive DNS on :53 -> " IPSTR, IP2STR(&gateway_));
}

void DnsServer::Stop()
{
    if (!running_) {
        return;
    }
    running_ = false;
    // recv 超时后退出，由通知确认任务不再使用 fd/this；固定延时无法证明这一点。
    if (task_) {
        (void)xSemaphoreTake(stopped_, portMAX_DELAY);
        task_ = nullptr;
    }
    if (fd_ >= 0) { close(fd_); fd_ = -1; }
}

void DnsServer::Run()
{
    char buf[512];
    while (running_) {
        sockaddr_in client = {};
        socklen_t clen = sizeof(client);
        int len = recvfrom(fd_, buf, sizeof(buf), 0, reinterpret_cast<sockaddr *>(&client), &clen);
        if (len < 0) {
            if (!running_) {
                break;
            }
            continue;
        }
        if (!running_ || len < 12) {
            continue;
        }

        // 仅回答单个、未压缩的 IN/A 查询。丢弃附加记录，避免把远端任意
        // 数据反射回网络，也不信任报文内的记录计数。
        if ((static_cast<uint8_t>(buf[2]) & 0xf8) || buf[4] != 0 || buf[5] != 1) continue;
        int end = 12;
        while (end < len && buf[end] != 0) {
            const unsigned label_length = static_cast<uint8_t>(buf[end]);
            if (label_length > 63 || label_length >= static_cast<unsigned>(len - end)) { end = len; break; }
            end += label_length + 1;
        }
        if (end + 5 > len || buf[end + 1] != 0 || buf[end + 2] != 1 || buf[end + 3] != 0 || buf[end + 4] != 1) continue;
        len = end + 5;
        buf[2] = static_cast<char>(0x81); buf[3] = static_cast<char>(0x80);
        buf[6] = 0; buf[7] = 1;
        buf[8] = buf[9] = buf[10] = buf[11] = 0;

        if (len + 16 > static_cast<int>(sizeof(buf))) {
            continue;
        }
        memcpy(&buf[len], "\xc0\x0c", 2);
        len += 2;
        memcpy(&buf[len], "\x00\x01\x00\x01\x00\x00\x00\x1c\x00\x04", 10);
        len += 10;
        memcpy(&buf[len], &gateway_.addr, 4);
        len += 4;
        sendto(fd_, buf, len, 0, reinterpret_cast<sockaddr *>(&client), clen);
    }
    xSemaphoreGive(stopped_);
}
