#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#if defined(__cplusplus) && XIAOKE_CARD_ARTWORK
#include "card_icon.hpp"
#endif

/* Launcher 2.8 风格的合并镜像安装描述。 */
// The UI derives the page size from the current display capacity. Keep the
// parser bound above the old eight-item default so larger screens do not
// paginate early merely because the response buffer was too small.
#define MANIFEST_MAX_APPS 16
#define MANIFEST_MAX_INSTALL_PARTITIONS 4
#define MANIFEST_MAX_LANGUAGES 16
#define MANIFEST_MAX_THEMES 4
#define MANIFEST_URL_LEN 512
enum { XIAOKE_OTA_LEGACY = 1, XIAOKE_OTA_LAUNCHER_CODE = 2 };

typedef struct {
    char type[8];
    char subtype[16];
    char label[16];
    uint32_t source_offset;
    uint32_t copy_size;
    uint32_t partition_size;
    char sha256[65];
} ManifestInstallPartition;

typedef struct {
    char partition[16];
    char name_space[16];
    char ssid_key[16];
    char password_key[16];
    char language_key[16];
    char theme_key[16];
} ManifestNVS;

typedef struct ManifestApp {
    char id[64];
    char name[64];
    char version[32];
    char board[96];
    char target[16];
    char language[17];
    char theme[8];
    uint8_t language_count;
    uint8_t theme_count;
    char languages[MANIFEST_MAX_LANGUAGES][17];
    char themes[MANIFEST_MAX_THEMES][8];
    char layout_id[65];       /* 源分区表摘要；不作为目标动态表的固定约束 */
    char sha256[65];          /* 合并镜像整体摘要 */
    char bin_url[MANIFEST_URL_LEN];
    char category[24];
    char description[128];
    char publisher[64];
    uint8_t featured;
    bool favorited;
    bool is_base;
    uint32_t min_flash_size;
    size_t size;
    char source_app_label[16];
    uint32_t app_source_offset;
    uint32_t app_image_size;
    uint32_t app_partition_size;
    char app_sha256[65];
    // Reuse one byte of alignment padding in the persisted pending manifest.
    uint8_t ota_identity;
    int install_partition_count;
    ManifestInstallPartition install_partitions[MANIFEST_MAX_INSTALL_PARTITIONS];
    ManifestNVS nvs;
} ManifestApp;

typedef struct {
    int version;
    int count;
    uint32_t page;
    uint64_t epoch;
    uint32_t total;
    bool has_more;
    int category_count;
    char categories[MANIFEST_MAX_APPS][24];
    ManifestApp apps[MANIFEST_MAX_APPS];
#if defined(__cplusplus) && XIAOKE_CARD_ARTWORK
    CardIcon card_icons[MANIFEST_MAX_APPS];
#endif
} ManifestIndex;

#ifdef __cplusplus
#include <cstring>
#include <strings.h>
inline bool same_install_release(const ManifestApp &app, const char *id, const char *version, const char *sha256) {
    return !std::strncmp(app.id, id, sizeof(app.id)) &&
           !std::strncmp(app.version, version, sizeof(app.version)) &&
           !strncasecmp(app.sha256, sha256, sizeof(app.sha256));
}
inline bool same_install_release(const ManifestApp &a, const ManifestApp &b) {
    return same_install_release(a, b.id, b.version, b.sha256);
}
inline constexpr char kLANInstallSource[] = "https://lan-install.invalid/";
inline bool is_local_install(const ManifestApp &app) {
    return !std::strncmp(app.bin_url, kLANInstallSource, sizeof(app.bin_url));
}
inline bool same_install_request(const ManifestApp &a, const ManifestApp &b) {
    return same_install_release(a, b) && a.is_base == b.is_base && is_local_install(a) == is_local_install(b);
}
enum : uint8_t { kShareWifiName = 1, kShareWifiPassword = 2, kShareLanguage = 4, kShareTheme = 8 };
inline uint8_t wifi_share_fields(const ManifestNVS &rule) {
    return (rule.ssid_key[0] ? kShareWifiName : 0) |
           (rule.password_key[0] ? kShareWifiPassword : 0);
}
inline uint8_t settings_share_fields(const ManifestNVS &rule) {
    return wifi_share_fields(rule) | (rule.language_key[0] ? kShareLanguage : 0) |
           (rule.theme_key[0] ? kShareTheme : 0);
}
extern "C" {
#endif
typedef struct {
    const char *base_code;
    const char *language;
    const char *theme;
} ManifestCoreProfile;

void manifest_clear(ManifestIndex *index);
bool manifest_parse(const char *json, size_t max_image_size, const char *board,
                    const char *target, const char *layout_id, ManifestIndex *out);
bool manifest_parse_ota(const char *json, size_t max_image_size, const char *board,
                        const char *target, const char *layout_id, const ManifestCoreProfile *profile, ManifestApp *out);
bool manifest_validate_artifact(const ManifestApp *app, size_t max_image_size, const char *board,
                                const char *target, const char *layout_id);
bool manifest_parse_local_app(const char *json, size_t max_image_size, const char *board,
                              const char *target, const char *layout_id, ManifestApp *out);
#ifdef __cplusplus
}
#if XIAOKE_CARD_ARTWORK
bool manifest_parse_local_app(const char *json, size_t max_image_size, const char *board,
                              const char *target, const char *layout_id, ManifestApp *out, CardIcon &icon,
                              unsigned icon_side = 0, bool display_only = false);
#endif
#endif
