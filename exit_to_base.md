# App 退出回到基座

App 是完整的 ESP-IDF 固件，基座安装时会为其分配动态 OTA 槽位；不能假定自己总在
初始 `app`（`ota_0`）槽位。App 不应
尝试调用基座内部 C++ 类；退出时只依赖 ESP-IDF 的分区和 OTA API，把启动指针
切回 `factory`，然后重启。

退出输入必须与 Core 精确板型契约一致。下面以真实连接独立 BOOT 键的 GPIO0 为例，
不能套用到 GPIO0 已用于 RGB 数据或 ADC 电阻键盘的板。建议在 App 主循环中每
20～50 ms 调用一次下面的函数。GPIO 0 使用低电平有效、
内部上拉，连续按下 3 秒后才触发，避免误触造成退出。`factory` 找不到或设置启动
分区失败时函数会停留在当前 App，不会盲目重启。

```cpp
#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "esp_timer.h"

static const char *TAG = "app_exit";

static void exit_to_xiaoke_base_if_held(void)
{
    static int64_t pressed_at_us = 0;
    const bool pressed = gpio_get_level(GPIO_NUM_0) == 0;
    if (!pressed) {
        pressed_at_us = 0;
        return;
    }
    if (pressed_at_us == 0) {
        pressed_at_us = esp_timer_get_time();
        return;
    }
    if (esp_timer_get_time() - pressed_at_us < 3 * 1000 * 1000LL) {
        return;
    }

    const esp_partition_t *factory = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, NULL);
    if (!factory) {
        ESP_LOGE(TAG, "factory partition not found");
        return;
    }
    esp_err_t err = esp_ota_set_boot_partition(factory);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "set factory boot partition failed: %s", esp_err_to_name(err));
        return;
    }
    ESP_LOGI(TAG, "returning to xiaoke Base");
    esp_restart();
}
```

仅在该 GPIO 尚未由 App 的按键驱动初始化时，在 `app_main` 配置输入；已有
`iot_button` 或中断驱动的板应复用输入，不能再次 `gpio_config` 清除其原中断：

```cpp
gpio_config_t io = {};
io.pin_bit_mask = 1ULL << GPIO_NUM_0;
io.mode = GPIO_MODE_INPUT;
io.pull_up_en = GPIO_PULLUP_ENABLE;
io.pull_down_en = GPIO_PULLDOWN_DISABLE;
io.intr_type = GPIO_INTR_DISABLE;
ESP_ERROR_CHECK(gpio_config(&io));
```

然后把 `exit_to_xiaoke_base_if_held();` 放进 App 的主循环。该代码使用的
`esp_partition_find_first(... ESP_PARTITION_SUBTYPE_APP_FACTORY, NULL)`、
`esp_ota_set_boot_partition()` 和 `esp_restart()` 与 ESP-IDF 6.0.x API 一致。

只有触摸输入的板，退出动作由 App 自己的原生触摸采样负责。例如太极派使用原来
10ms 的 CST816S 采样回调，在持续按住三秒时选择 factory；单击聊天行为保留。
小智 App 的 `xiaoke/exit_hold.hpp` 只处理计时与释放后的重新触发，不创建任务、
不接管 I2C、不提供 OTA。采样间断超过 250ms 或时钟回退会重新计时，避免陈旧
样本误触退出。Core 契约使用 `exit_gpio=-1`、`exit_method=touch-hold-3s`，
不是让 App 放弃退出。其他独立 App 必须用自己的触摸输入完成相同生命周期操作。

AI Passport 的 GPIO0 是三个按键共用的 ADC 电阻梯；不能使用上面的数字 GPIO 示例。
在独立小智 App 中，原有 `PassportAdcButton` 的 OK 注册
`BUTTON_LONG_PRESS_START`，使用 `button_event_args_t.long_press.press_time = 3000`，
回调先检查唤醒按键屏蔽，再通过 `Application::Schedule` 调用返回 factory。
Core 的契约为 `exit_gpio=-1`、`exit_method=adc-ok-hold-3s`。其他 App 必须自行
读取相同电阻梯或复用自己的原生输入驱动，不链接 Base 的 ADC 或导航类。

微雪4.3C/7C的GPIO0实际连接RGB屏幕数据线。独立小智App用
`xiaoke/touch_exit.hpp` 包装本板原有LVGL读回调：保留原始触控驱动及读取结果，
检测屏内持续按住三秒后调度回factory；采样间断重新计时。不能增加一个数字GPIO0
轮询任务，也不能在两个任务中同时读取GT911。


DF-K10 的 GPIO0 是 I2S BCLK，使用原生 TCA9555 的 B 键(bit12)三秒长按；
契约为 `exit_gpio=-1`、`exit_method=expander-key-hold-3s`。小智 App 复用 iot_button
的原有采样和注册事件，不额外轮询扩展器；读取错误按松开处理。

CyberVoCat 2.1 的 GPIO0 不是用户键，GPIO40 按住两秒是原生关机。退出采用
头部触摸 GPIO20 连续按住三秒，契约为 `head-touch-hold-3s`；复用 App 原有任务，
采样间断取消计时。M5Stack Stopwatch 则使用 GPIO2 侧键返回。其它 App 应按各板
契约实现自己的退出输入，不能以共享 Base 驱动或复制一个 GPIO0 任务替代。


Korvo2 V3 的 GPIO5 是 ADC 电阻梯，GPIO0 是 LCD MOSI，都不是可独立配置的退出键。
使用 `exit_gpio=-1`、`exit_method=adc-set-hold-3s`：SET 1015–1215mV 连续三秒返回。
小智 App 在原生 ADC 按键组件上注册独立长按事件，在 Application 主任务中切回 factory。

本批有真实数字退出键的新增端口：C5 3.5 英寸、S3 3.5B、LilyGO MVSR LoRa、ATK BOX3、
微雪 RLCD 4.2 / S3 1.54 / S3 3.97、SenseCAP、Zectrix 使用 GPIO0；微雪 C6 1.54 和
Maza S3 使用 GPIO9。构建脚本从 Core 契约导出精确值，不按芯片家族猜测 BOOT 脚。
电子纸 App 的退出事件不依赖一次屏幕刷新完成；仅设置 factory 启动并重启，安装仍归 Base。
