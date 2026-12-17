#pragma once

#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif
#include <stdint.h>

struct ManifestApp;
struct VoiceAudioConfig;
struct esp_transport_item_t;
struct PrimaryButtonInput;

enum class StoreSort : uint8_t { Featured, Popular, Name, Newest, Likes, Favorites };

enum class BoardButton : uint8_t {
    Up,
    Down,
    Left,
    Right,
    Ok,
    Back,
};

// 只在 Base 的板级驱动和界面之间传递原生输入；独立 App 不依赖此接口。
struct BoardPointer {
    int x = 0, y = 0;
    bool down = false;
};

class Board {
public:
    virtual ~Board() = default;
    virtual void Initialize() = 0;
    virtual const char *name() const = 0;
    virtual const char *type() const = 0;
    virtual int DisplayWidth() const = 0;
    virtual int DisplayHeight() const = 0;

    /*
     * 板卡目录可以为本板提供商店体验优化，但不能改变安装安全边界。
     * 过滤仍必须由 Hub 的 supported_boards 和 manifest 校验完成；这里仅
     * 允许例如触摸屏偏好的分类排序。
     */
    virtual bool AppVisible(const ManifestApp &) const { return true; }
    virtual int AppSortScore(const ManifestApp &) const { return 0; }
    virtual StoreSort DefaultStoreSort() const { return StoreSort::Featured; }
    virtual bool MonochromeDisplay() const { return false; }
    virtual bool RoundDisplay() const { return false; }
    // 圆角矩形面板的物理裁切安全边距；圆屏仍使用内接矩形。
    virtual int DisplaySafeInset() const { return 0; }
    virtual bool VoiceAudioProfile(VoiceAudioConfig &) const { return false; }
#ifdef CONFIG_XIAOKE_LAB_DIAGNOSTICS
    virtual void LabPollInput() {}
    virtual bool LabPulseDirectionKey(int, int) { return false; }
    virtual bool LabSetPanelScanTiming(bool) { return false; }
#endif
    virtual bool HasPointer() const { return false; }
    virtual bool HasPhysicalColumnGesture() const { return true; }
    // 返回 false 表示本次采样失败，不等同于松手，防止 I2C 错误触发误安装。
    virtual bool ReadPointer(BoardPointer &) { return false; }
    virtual const char *PhysicalNavigationHint() const { return NavigationHint(); }
    virtual const char *NavigationHint() const { return "Arrows: choose; confirm: open; back: return"; }
    virtual const char *PrimaryControlLabel() const { return nullptr; }
    virtual const char *NextControlLabel() const { return nullptr; }
    // 默认端口使用原生 Wi-Fi；4G/远程 Wi-Fi 板在本板目录覆写并发布同一
    // xiaoke_net 配置契约。公共主程序不因某个 modem/power 芯片分叉。
    virtual bool StartNetwork();
    virtual bool ConfigureNetwork();
    virtual bool SupportsWifiSetup() const { return true; }
    virtual bool NetworkConnected() const;
    virtual bool SynchronizeClock();
    virtual const char *NetworkSetupHint() const { return "Connect or change Wi-Fi"; }
    // 原生 Wi-Fi/RNDIS 使用 IDF sockets；AT-only 模组选择同一 HTTP 客户端的
    // 自定义 TLS transport，保持市场/配对/Range 安装业务只有一份。
    virtual bool NeedsHttpTransport() const { return false; }
    virtual esp_transport_item_t *CreateHttpTransport() { return nullptr; }

    // Base 公共 I/O；实现位于 boards/common，pin map 由当前板卡目录提供。
    void DisplayInit();
#if XIAOKE_CARD_ARTWORK
    bool DisplayAppThumbnail(int x, int y, int side, const struct CardIcon &art);
#endif
    void DisplayClear(uint16_t color);
    void DisplayRect(int x, int y, int width, int height, uint16_t color);
    void DisplayRoundedRect(int x, int y, int width, int height, int radius,
                            uint16_t color, uint16_t background);
    void DisplayProgressRing(int x, int y, int diameter, int percent,
                             uint16_t ink, uint16_t track, uint16_t background);
    void DisplayText(int x, int y, const char *text, uint16_t color, uint8_t size);
    void DisplayHeading(int x, int y, const char *text, uint16_t color,
                        uint16_t background, int size, bool app_title = false);
    void DisplayFlush();
    virtual void FlushDisplay(const uint16_t *pixels) = 0;
    virtual bool SupportsPartialFlush() const { return false; }
    virtual bool AllowsTextAnimation() const { return true; }
    void DisplayTextClipped(int x, int y, const char *text, uint16_t color,
                            int left, int right, int top = 0, int bottom = 0x7fffffff);
    void DisplayFlushRows(int y, int rows);
    virtual void FlushDisplayRows(const uint16_t *, int, int) {}
    virtual bool ButtonRead(BoardButton button);
    virtual bool ButtonPressed(BoardButton button);
    virtual void DiscardDirectionEdges() {
        ButtonPressed(BoardButton::Up);
        ButtonPressed(BoardButton::Down);
    }
    // A lost navigation sample must not be interpreted as a key release.
    virtual bool TakeNavigationCancellation(BoardButton) { return false; }
    virtual bool TakePrimaryButtonInput(PrimaryButtonInput &) { return false; }
    virtual bool TakeDirectionButtonInput(PrimaryButtonInput &, PrimaryButtonInput &) { return false; }
    virtual uint8_t PrimaryButtonSource() const { return 0; }

    static Board &GetInstance();
};

// 由当前 CMake 选中的 boards/<board> 目录提供；提前声明以符合 C++ 声明顺序。
Board *create_board();

#define DECLARE_BOARD(CLASS_NAME) \
    Board *create_board() { \
        /* 板级对象与固件同寿命，使用函数内静态对象避免每次启动在堆上泄漏。 */ \
        static CLASS_NAME instance; \
        return &instance; \
    }
