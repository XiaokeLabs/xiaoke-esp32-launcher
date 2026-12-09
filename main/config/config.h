#pragma once

// Override via menuconfig CONFIG_OTA_BASE_URL when set in Base build.
#ifndef PLATFORM_BASE_URL
#define PLATFORM_BASE_URL "https://xiaoke.click"
#endif

#define DEVICE_OTA_URL PLATFORM_BASE_URL "/api/v1/device/ota"
#define MARKET_DEVICE_INDEX_URL PLATFORM_BASE_URL "/api/v1/device/index.json"
#define APP_PARTITION_NAME "app"
#define FACTORY_PARTITION_NAME "factory"
#ifndef XIAOKE_LAYOUT_ID
#error "Build must supply the shared partition layout ID"
#endif
