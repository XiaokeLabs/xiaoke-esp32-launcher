# atk-dnesp32s3-box2-4g Base

Native ESP-IDF 6.0.x 8-bit i80, 240×320, 20MHz.
RD stays high; RGB565 uses shared aligned internal DMA stripes, waiting for each completion.
Board directory owns vendor commands, orientation, XL9555 power outputs and key mapping.
L previous, M next, GPIO0 short confirm/hold back/settings. Mixed key polarities follow pinned upstream.
This dual-network hardware uses the Wi-Fi Base baseline; cellular operation is not implemented or advertised.
16MB Flash / octal PSRAM; five initial partitions follow physical Flash capacity.
No audio, chat, camera or App OTA is linked. Hardware verification remains pending.
