#include "test_harness.h"
#include "manifest_parser.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include "../main/app_manager/ReleaseVersion.hpp"
#include "../main/network/HttpRange.hpp"
#include "../main/network/HttpsRedirect.hpp"
#include "../main/network/QueryValue.hpp"

static const char *board = "bread-compact-wifi-128x64";
static const char *target = "esp32s3";
static const char *layout = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
static const std::string sha(64, 'a');

static std::string artifact(const std::string &extra = "") {
    std::string s = "{\"id\":\"xiaozhi\",\"name\":\"Xiaozhi\",\"version\":\"2.5.3\",\"supported_boards\":[\"";
    s += board;
    s += "\"],\"target\":\"esp32s3\",\"language\":\"en\",\"theme\":\"light\",\"languages\":[\"en\"],\"themes\":[\"light\"],\"layout_id\":\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\",\"size\":16777216,\"sha256\":\"";
    s += sha;
    s += "\",\"bin_url\":\"https://example/xiaozhi.bin\",\"install\":{\"app\":{\"source_offset\":2228224,\"image_size\":4096,\"partition_size\":6291456,\"sha256\":\"";
    s += sha;
    s += "\"},\"partitions\":[{\"type\":\"data\",\"subtype\":\"spiffs\",\"label\":\"assets\",\"source_offset\":8519680,\"copy_size\":100,\"size\":8257536,\"sha256\":\"";
    s += sha + "\"}]}}" + extra;
    return s;
}
static std::string index(const std::string &apps) { return "{\"version\":2,\"apps\":[" + apps + "]}"; }
static bool parse(const std::string &json, ManifestIndex *out) { return manifest_parse(json.c_str(), 16777216, board, target, layout, out); }
static std::string replace(std::string value, const std::string &before, const std::string &after) { auto at=value.find(before); if(at!=std::string::npos)value.replace(at,before.size(),after); return value; }

static std::string aggregated_artifact()
{
    std::string value = artifact();
    const size_t end = value.rfind('}');
    const std::string variant = ",\"variants\":[{\"supported_boards\":[\"" + std::string(board) +
        "\"],\"version\":\"3.0.0\",\"size\":16777216,\"sha256\":\"" + sha +
        "\",\"bin_url\":\"https://example/xiaozhi-v3.bin\"}]";
    value.insert(end, variant);
    return value;
}

static std::string replace_all(std::string value, const std::string &before, const std::string &after)
{
    for (size_t at = 0; (at = value.find(before, at)) != std::string::npos; at += after.size())
        value.replace(at, before.size(), after);
    return value;
}

int run_manifest_parser_tests() {
    TestStats s = {};
    EXPECT(&s, query_value::encode("games&featured=1#next") == "games%26featured%3D1%23next");
    EXPECT(&s, query_value::encode("2.0.0+build /%\r\n") == "2.0.0%2Bbuild%20%2F%25%0D%0A");
    EXPECT(&s, query_value::encode("中文") == "%E4%B8%AD%E6%96%87");
    EXPECT(&s, query_value::encode(nullptr).empty());
    ManifestIndex out{};
    out.count = out.category_count = 1;
    out.has_more = true;
    out.epoch = 7;
    std::strcpy(out.apps[0].id, "previous-app");
    std::strcpy(out.categories[0], "previous-category");
#if XIAOKE_CARD_ARTWORK
    out.card_icons[0].state = CardIcon::Available;
    out.card_icons[0].data.reset(new uint8_t[CardIcon::bytes(64)]);
#endif
    manifest_clear(nullptr);
    manifest_clear(&out);
    EXPECT(&s, out.count == 0 && out.category_count == 0 && out.epoch == 0);
    EXPECT(&s, !out.has_more && !out.apps[0].id[0] && !out.categories[0][0]);
#if XIAOKE_CARD_ARTWORK
    for (const auto &icon : out.card_icons) {
        EXPECT(&s, icon.state == CardIcon::Unspecified);
        EXPECT(&s, !icon.data && !icon.side);
    }
#endif
    EXPECT(&s, parse(index(artifact()), &out));
    EXPECT(&s, out.count == 1 && out.apps[0].install_partition_count == 1);
    const auto multi_profile = replace(artifact(), "\"languages\":[\"en\"]", "\"languages\":[\"en\",\"zh-CN\"]");
    EXPECT(&s, parse(index(multi_profile), &out) && out.apps[0].language_count == 2 &&
               !strcmp(out.apps[0].languages[1], "zh-CN"));
    EXPECT_STREQ(&s, out.apps[0].install_partitions[0].label, "assets");
    EXPECT(&s, out.apps[0].app_source_offset == 2228224);
    const auto independent_app = replace(artifact(), "\"id\":\"xiaozhi\"", "\"id\":\"other-app\"");
    const auto private_nvs = replace(independent_app, "\"subtype\":\"spiffs\"", "\"subtype\":\"nvs\"");
    const auto mapped_nvs = replace(private_nvs, "\"partitions\":[",
        "\"nvs\":{\"partition\":\"assets\",\"namespace\":\"station\",\"keys\":{"
        "\"wifi_ssid\":\"network_name\",\"unknown_source\":\"ignored\"}},\"partitions\":[");
    EXPECT(&s, parse(index(mapped_nvs), &out) && out.count == 1);
    EXPECT_STREQ(&s, out.apps[0].nvs.partition, "assets");
    EXPECT_STREQ(&s, out.apps[0].nvs.name_space, "station");
    EXPECT_STREQ(&s, out.apps[0].nvs.ssid_key, "network_name");
    EXPECT(&s, out.apps[0].nvs.password_key[0] == '\0');
    EXPECT(&s, parse(index(replace(mapped_nvs, "\"subtype\":\"nvs\"", "\"subtype\":\"spiffs\"")), &out) && out.count == 0);
    EXPECT(&s, parse(index(replace(mapped_nvs, "\"wifi_ssid\"", "\"unknown_other_source\"")), &out) &&
               out.count == 1 && !out.apps[0].nvs.partition[0]);
    const auto display = replace(mapped_nvs, "\"wifi_ssid\":\"network_name\"",
        "\"language\":\"locale\",\"theme\":\"appearance\"");
    EXPECT(&s, parse(index(display), &out) && out.count == 1);
    EXPECT_STREQ(&s, out.apps[0].nvs.language_key, "locale");
    EXPECT_STREQ(&s, out.apps[0].nvs.theme_key, "appearance");
    EXPECT(&s, wifi_share_fields(out.apps[0].nvs) == 0);
    // The retained prefix must fit through the terminating byte. Test a
    // full mixed UTF-8 name and reject the first byte beyond the limit.
    const std::string mixed_name = "本地混排应用 Wi-Fi 802.11n ESP32-S3 图像语音与离线";
    EXPECT(&s, mixed_name.size() == sizeof(ManifestApp::name) - 1);
    for (const auto &name : {mixed_name, mixed_name + "x", std::string{}}) {
        const auto build = replace(artifact(), "\"name\":\"Xiaozhi\"", "\"name\":\"" + name + "\"");
        EXPECT(&s, parse(index(build), &out));
        EXPECT(&s, out.count == (name == mixed_name ? 1 : 0));
        if (out.count)
            EXPECT_STREQ(&s, out.apps[0].name, mixed_name.c_str());
    }
    const auto local = replace(artifact(), "\"bin_url\":\"https://example/xiaozhi.bin\"", "\"schema_version\":2");
    ManifestApp local_app{};
    const auto parse_local = [&](const std::string &text) {
        return manifest_parse_local_app(text.c_str(), 16777216, board, target, layout, &local_app);
    };
    EXPECT(&s, parse_local(local));
    EXPECT_STREQ(&s, local_app.bin_url, kLANInstallSource);
    EXPECT(&s, local_app.install_partition_count == 1 && local_app.app_source_offset == 2228224);
    EXPECT(&s, !parse_local(replace(local, board, "other-board")));
    EXPECT(&s, !parse_local(replace(local, "esp32s3", "esp32c3")));
    EXPECT(&s, parse_local(replace(local, "\"id\":\"xiaozhi\"", "\"id\":\"xiaoke-base\"")));
    EXPECT(&s, !parse_local(replace(local, "\"schema_version\":2", "\"schema_version\":2,\"variants\":[]")));
    EXPECT(&s, !parse_local(replace(local, "\"schema_version\":2", "\"schema_version\":1")));
    EXPECT(&s, !parse_local(local + " trailing"));
#if XIAOKE_CARD_ARTWORK
    CardIcon local_icon;
    const auto parse_lan_icon = [&](const std::string &text) {
        return manifest_parse_local_app(text.c_str(), 16777216, board, target, layout, &local_app, local_icon);
    };
    std::string encoded_icon(CardIcon::encoded_size(16), 'A');
    encoded_icon.replace(encoded_icon.size() - 2, 2, "==");
    const auto icon_field = [&](const std::string &value) {
        return replace(local, "\"schema_version\":2", "\"schema_version\":2,\"card_icon\":\"" + value + "\"");
    };
    EXPECT(&s, parse_lan_icon(icon_field(encoded_icon)));
    EXPECT(&s, local_icon.state == CardIcon::Available && local_icon.side == 16 && local_icon.pixel(0, 0) == 0);
    EXPECT_STREQ(&s, local_app.bin_url, kLANInstallSource);
    EXPECT(&s, parse_lan_icon(icon_field("broken")));
    EXPECT(&s, local_icon.state == CardIcon::Unspecified);
    EXPECT(&s, !manifest_parse_local_app(icon_field("broken").c_str(), 16777216, board, target, layout,
                                         &local_app, local_icon, 48, true));
    EXPECT(&s, local_icon.state == CardIcon::Unspecified);
    EXPECT(&s, parse_lan_icon(icon_field("")));
    EXPECT(&s, local_icon.state == CardIcon::Missing);
    EXPECT(&s, !parse_lan_icon(replace(icon_field(encoded_icon), board, "other-board")));
    EXPECT(&s, local_icon.state == CardIcon::Unspecified);
#endif
    // Hub 聚合对象只展示一个 App；设备端按自己的 board 精确选择 variant，
    // 并继承父对象的 id/name/install 描述，避免误装另一块板的 bin。
    EXPECT(&s, parse(index(aggregated_artifact()), &out));
    EXPECT(&s, out.count == 1 && !strcmp(out.apps[0].version, "3.0.0") &&
               !strcmp(out.apps[0].bin_url, "https://example/xiaozhi-v3.bin"));
    EXPECT(&s, out.apps[0].install_partition_count == 1 && !strcmp(out.apps[0].id, "xiaozhi"));
    const auto no_variant = replace_all(aggregated_artifact(), board, "other-board");
    EXPECT(&s, parse(index(no_variant), &out) && out.count == 0);
    for (const auto &bad : {replace(artifact(), "\"version\":\"2.5.3\"", "\"version\":\"\""),
                            replace(artifact(), "\"target\":\"esp32s3\"", "\"target\":\"esp32c3\""),
                            replace(artifact(), "\"version\":\"2.5.3\"", "\"version\":null"),
                            replace(artifact(), "\"subtype\":\"spiffs\"", "\"subtype\":\"factory\""),
                            replace(artifact(), "\"copy_size\":100", "\"copy_size\":9000000"),
                            replace(artifact(), "\"bin_url\":\"https://", "\"bin_url\":\"http://")}) {
        EXPECT(&s, parse(index(bad), &out)); EXPECT(&s, out.count == 0);
    }
    EXPECT(&s, !parse("{\"version\":1,\"apps\":[]}", &out));
    auto valid = out;
    EXPECT(&s, !manifest_validate_artifact(nullptr, 16777216, board, target, layout));
    EXPECT(&s, !manifest_validate_artifact(&valid.apps[0], 16777216, board, target, layout));
    EXPECT(&s, parse(index(artifact()), &out));
    valid = out;
    valid.apps[0].install_partitions[0].label[0] = 0;
    EXPECT(&s, !manifest_validate_artifact(&valid.apps[0], 16777216, board, target, layout));
    {
        auto app = out.apps[0];
        app.install_partition_count = 2;
        auto &first = app.install_partitions[0];
        auto &second = app.install_partitions[1];
        first.copy_size = 4096;
        second = first;
        second.source_offset = first.source_offset + first.copy_size;
        second.partition_size = second.copy_size;
        std::strcpy(second.label, "locale");
        EXPECT(&s, manifest_validate_artifact(&app, 16777216, board, target, layout));
        std::strcpy(second.label, first.label);
        EXPECT(&s, !manifest_validate_artifact(&app, 16777216, board, target, layout));
        std::strcpy(second.label, "locale");
        ++first.copy_size;
        // Both starts are valid sector addresses. An extra byte in the first
        // resource makes the source ranges overlap.
        EXPECT(&s, !manifest_validate_artifact(&app, 16777216, board, target, layout));
        --first.copy_size;
        std::swap(first, second);
        EXPECT(&s, manifest_validate_artifact(&app, 16777216, board, target, layout));
    }
    // 清单可由远端发布者输入，覆盖 URL、查询参数与 Flash 范围的攻击边界。
    for (const auto &bad : {
        replace(artifact(), "\"name\":\"Xiaozhi\"", "\"name\":null"),
        replace(artifact(), "\"id\":\"xiaozhi\"", "\"id\":\"bad app\""),
        replace(artifact(), "\"size\":16777216", "\"size\":-1"),
        replace(artifact(), "\"size\":16777216", "\"size\":1.2"),
        replace(artifact(), "\"size\":16777216", "\"size\":4294967296"),
        replace(artifact(), "\"size\":16777216", "\"size\":0"),
        replace(artifact(), "\"size\":16777216", "\"size\":\"1\""),
        replace(artifact(), "\"label\":\"assets\"", "\"label\":\"../nvs\""),
        replace(artifact(), "\"label\":\"assets\"", "\"label\":\"assets/x\""),
        replace(artifact(), "\"source_offset\":8519680", "\"source_offset\":2228224"),
        replace(artifact(), "\"source_offset\":8519680", "\"source_offset\":8519681"),
        replace(artifact(), "\"source_offset\":8519680", "\"source_offset\":16777216"),
        replace(artifact(), "\"copy_size\":100", "\"copy_size\":0"),
        replace(artifact(), "\"partition_size\":6291456", "\"partition_size\":1"),
        replace(artifact(), "\"source_offset\":2228224", "\"source_offset\":0"),
        replace(artifact(), "https://example/xiaozhi.bin", "https://example/x.bin#ignored"),
        replace(artifact(), "https://example/xiaozhi.bin", "https://user@example/x.bin"),
        replace(artifact(), "https://example/xiaozhi.bin", "https:///no-host"),
        replace(artifact(), "https://example/xiaozhi.bin", "https://example/has space"),
        replace(artifact(), "\"target\":\"esp32s3\"", "\"category\":\"games&featured=1\",\"target\":\"esp32s3\""),
        replace(artifact(), sha, std::string(64, 'g')),
        replace(artifact(), sha, std::string(63, 'a')),
        replace(artifact(), "\"install\":{", "\"install_wrong\":{")}) {
        EXPECT(&s, parse(index(bad), &out));
        EXPECT(&s, out.count == 0);
    }
    for (const char *minimum : {"-1", "1.5", "4294967296", "33554432", "\"16MB\"", "null"}) {
        const auto bad = replace(artifact(), "\"id\":\"xiaozhi\"", std::string("\"min_flash_size\":") + minimum + ",\"id\":\"xiaozhi\"");
        EXPECT(&s, parse(index(bad), &out) && out.count == 0);
    }
    const auto inherited_min = replace(aggregated_artifact(), "\"id\":\"xiaozhi\"", "\"min_flash_size\":33554432,\"id\":\"xiaozhi\"");
    EXPECT(&s, parse(index(inherited_min), &out) && out.count == 0);
    // Header 的区间不能只凭 206 状态码信任：错误偏移、截短、多区间、
    // 溢出数字和未知总长都必须在任何写盘前拒绝。
    EXPECT(&s, http_range::matches("bytes 8192-12287/16777216", 8192, 4096));
    EXPECT(&s, http_range::matches("bytes 0-0/1", 0, 1));
    EXPECT(&s, https_redirect::safe("https://objects.example/app.bin?signature=abc"));
    for (const char *bad : {"http://example/app.bin", "https:///app", "https://?x", "https://user:pass@example/app", "https://example/app#frag", "https://example/has space", "https://example/\\app", "https://example/\r\nHeader:bad"})
        EXPECT(&s, !https_redirect::safe(bad));
    EXPECT(&s, !https_redirect::safe(nullptr));

    for (const char *bad : {"", "bytes", "bytes ", "bytes 8192", "bytes 8192-", "bytes 8192-12287/",
            "bytes 8193-12288/16777216", "bytes 8192-12286/16777216", "bytes 8192-12287/*",
            "bytes 8192-12287/12287", "bytes 8192-12287/16777216,1-2/3", "bytes 8192-12287/4294967296",
            "bytes 4294975488-12287/16777216", "bytes 8192-4294979583/16777216", "bytes -1-12287/16777216"})
        EXPECT(&s, !http_range::matches(bad, 8192, 4096));
    EXPECT(&s, !http_range::matches("bytes 4294967295-0/1", UINT32_MAX, 2));
    EXPECT(&s, !http_range::matches("bytes 0-0/1", 0, 0));
    for (const char *bad : {"null", "[]", "{}", "{", "{\"version\":2,\"apps\":[] }garbage"})
        EXPECT(&s, !parse(bad, &out));
    const auto ota = replace(artifact(), "\"id\":\"xiaozhi\"", "\"id\":\"xiaoke-base\",\"base_code\":\"test-core\"");
    const auto paged = "{\"version\":2,\"page\":2,\"total\":33,\"has_more\":true,\"categories\":[\"games\",\"tools\",\"bad&x\"],\"apps\":[]}";
    EXPECT(&s, parse(paged, &out));
    EXPECT(&s, out.page == 2 && out.total == 33 && out.has_more && out.category_count == 2);
    const auto missing_identity = "{\"version\":2,\"base\":" + ota + "}";
    const auto update = replace(missing_identity, "\"id\":\"xiaoke-base\"", "\"id\":\"xiaoke-base\",\"ota_identity\":2");
    ManifestApp candidate{};
    const ManifestCoreProfile profile{"test-core", "en", "light"};
    auto check_ota = [&](const std::string &raw) {
        return manifest_parse_ota(raw.c_str(),16777216,board,target,layout,&profile,&candidate);
    };
    EXPECT(&s, !check_ota(missing_identity));
    EXPECT(&s, check_ota(update) && candidate.is_base && candidate.ota_identity == XIAOKE_OTA_LAUNCHER_CODE
               && !strcmp(candidate.version, "2.5.3"));
    EXPECT(&s, !check_ota(replace(update, "\"ota_identity\":2", "\"ota_identity\":1")));
    EXPECT(&s, !check_ota(replace(update, "\"ota_identity\":2", "\"ota_identity\":3")));
    const auto update_for_32m = replace(update, "\"id\":\"xiaoke-base\"",
                                        "\"id\":\"xiaoke-base\",\"min_flash_size\":33554432");
    EXPECT(&s, !check_ota(update_for_32m));
    EXPECT(&s, manifest_parse_ota(update_for_32m.c_str(), 32u << 20, board, target, layout, &profile, &candidate)
               && candidate.is_base && candidate.min_flash_size == (32u << 20));
    EXPECT(&s, check_ota("{\"version\":2,\"base\":null}") && !candidate.is_base);
    EXPECT(&s, !parse(update, &out) && !check_ota(paged));
    EXPECT(&s, !manifest_parse(nullptr, 0, board, target, layout, &out));
    for (const auto &bad : {replace(update, "test-core", "other-core"), replace(update, "base_code", "other_key"),
                            replace(update, "\"theme\":\"light\"", "\"theme\":\"dark\""),
                            replace(update, "\"themes\":[\"light\"]", "\"themes\":[\"dark\"]"),
                            replace(update, "\"language\":\"en\"", "\"language\":\"ja\"")}) {
        EXPECT(&s, !check_ota(bad));
    }
    for (const auto &pair : {std::pair<const char *, const char *>{"1.10.0", "1.9.0"},
            {"2.0.0", "2.0.0-rc.1"}, {"2.0.0-rc.10", "2.0.0-rc.2"},
            {"999999999999999999999.0.0", "10.0.0"}}) {
        EXPECT(&s, release_version::newer(pair.first, pair.second));
        EXPECT(&s, !release_version::newer(pair.second, pair.first));
    }
    EXPECT(&s, !release_version::newer("1.0.0+new", "1.0.0+old"));
    EXPECT(&s, release_version::newer("1.0.0-rc.01.3", "1.0.0-rc.1.2"));
    EXPECT(&s, !release_version::newer("2.0.0-rc..1", "1.0.0"));
    EXPECT(&s, !release_version::newer("2.0.0+", "1.0.0"));
    std::printf("manifest_parser: %d passed, %d failed\n", s.passed, s.failed);
    return s.failed;
}
