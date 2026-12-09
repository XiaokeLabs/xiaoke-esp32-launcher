#pragma once
using TaskHandle_t = void *;
constexpr int pdPASS = 1;
inline int xTaskCreate(void (*)(void *), const char *, int, void *, int,
                       TaskHandle_t *) { return 0; }
inline void vTaskDelay(int) {}
