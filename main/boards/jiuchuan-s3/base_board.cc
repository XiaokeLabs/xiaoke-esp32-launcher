#include "voice/audio.hpp"
// 板级显示、按键、供电和 SDMMC 配置。
#include "spi_board.hpp"
#include "esp_lcd_panel_gc9301.h"
#include "driver/rtc_io.h"
#include "driver/sdmmc_host.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
namespace {
constexpr char kSdMount[] = "/sdcard";
const SpiBoardConfig kConfig{
 .type = "jiuchuan-s3",
 .width = 240,
 .height = 296,
 .mosi = 40,
 .sclk = 41,
 .cs = 9,
 .dc = 39,
 .reset = -1,
 .backlight = 46,
 .spi_mode = 3,
 .clock_hz = 80000000,
 .offset_x = 0,
 .offset_y = 0,
 .mirror_x = true,
 .mirror_y = false,
 .swap_xy = false,
 .invert = false,
 .bgr = true,
 .backlight_active_low = false,
 .action = 0,
 .up = 6,
 .down = 7,
 .back = -1,
 .quad_mode = false,
 .data1 = -1,
 .data2 = -1,
 .data3 = -1,
 .queue_depth = 10,
};
}
class HardwareBoard final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {VoiceAudioConfig::Codec::Es8311, 1, 2, 38, 14, 13, 12, 11, 42, 0x30, true};
    return true;
  }
 HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_gc9309na) {}
 ~HardwareBoard() override {
  if (sd_card_) esp_vfs_fat_sdcard_unmount(kSdMount, sd_card_);
 }
 bool ButtonRead(BoardButton button) override {
  return button == BoardButton::Left ? power_key_.Read(BoardButton::Ok)
                                    : SpiBoard::ButtonRead(button);
 }
protected:
 void InitializeInputs() override {
  SpiBoard::InitializeInputs();
  power_key_.Initialize();
  MountSdCard();
 }
 void InitializePower() override {
  // 自保持电源使用本板 RTC IO；不启动小智的电池/聊天业务任务。
  ESP_ERROR_CHECK(rtc_gpio_init(GPIO_NUM_5));
  ESP_ERROR_CHECK(rtc_gpio_set_level(GPIO_NUM_5, 1));
  ESP_ERROR_CHECK(rtc_gpio_set_direction(GPIO_NUM_5, RTC_GPIO_MODE_OUTPUT_ONLY));
 }
private:
 void MountSdCard() {
  sdmmc_host_t host = SDMMC_HOST_DEFAULT();
  host.slot = SDMMC_HOST_SLOT_0;
  host.flags = (host.flags & ~(SDMMC_HOST_FLAG_4BIT | SDMMC_HOST_FLAG_8BIT)) | SDMMC_HOST_FLAG_1BIT;
  host.max_freq_khz = SDMMC_FREQ_HIGHSPEED;

  sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
  slot.width = 1;
  slot.clk = GPIO_NUM_47;
  slot.cmd = GPIO_NUM_48;
  slot.d0 = GPIO_NUM_21;
  slot.d1 = slot.d2 = slot.d3 = GPIO_NUM_NC;
  slot.cd = SDMMC_SLOT_NO_CD;
  slot.wp = SDMMC_SLOT_NO_WP;

  esp_vfs_fat_sdmmc_mount_config_t mount{};
  mount.max_files = 8;
  mount.allocation_unit_size = 16 * 1024;
  sdmmc_card_t *card = nullptr;
  const esp_err_t status = esp_vfs_fat_sdmmc_mount(kSdMount, &host, &slot, &mount, &card);
  if (status == ESP_OK) {
   sd_card_ = card;
  } else {
   ESP_LOGW("jiuchuan-s3", "SD card unavailable: %s", esp_err_to_name(status));
  }
 }

 sdmmc_card_t *sd_card_ = nullptr;
 NavigationInput power_key_{GPIO_NUM_3, -1, -1, true};
};
DECLARE_BOARD(HardwareBoard)
