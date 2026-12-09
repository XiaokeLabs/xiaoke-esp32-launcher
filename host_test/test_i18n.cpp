#include "test_harness.h"
#include "i18n_strings.h"

#include <cstdio>
#include <cstring>
#include <initializer_list>

static void test_backup_and_switch(TestStats *s)
{
    i18n_set_lang(nullptr);
    EXPECT_STREQ(s, i18n_current_lang(), I18N_BACKUP_LANG);
    EXPECT_STREQ(s, i18n_tr(I18N_READY), "Ready");

    i18n_set_lang("en");
    EXPECT_STREQ(s, i18n_current_lang(), "en");
    EXPECT_STREQ(s, i18n_tr(I18N_READY), "Ready");

    i18n_set_lang("zh-CN");
    EXPECT_STREQ(s, i18n_current_lang(), "zh-CN");
    EXPECT(s, i18n_tr(I18N_READY) != nullptr && i18n_tr(I18N_READY)[0] != '\0');
    EXPECT(s, std::strcmp(i18n_tr(I18N_READY), "Ready") != 0);

    i18n_set_lang("ja");
    EXPECT_STREQ(s, i18n_current_lang(), "ja");
    EXPECT(s, i18n_tr(I18N_TITLE) != nullptr && i18n_tr(I18N_TITLE)[0] != '\0');

    i18n_set_lang("");
    EXPECT_STREQ(s, i18n_current_lang(), I18N_BACKUP_LANG);

    i18n_set_lang("xx-NOPE");
    EXPECT_STREQ(s, i18n_current_lang(), I18N_BACKUP_LANG);
    EXPECT_STREQ(s, i18n_tr(I18N_READY), "Ready");
}

static void test_lang_table(TestStats *s)
{
    EXPECT(s, I18N_LANG_COUNT >= 1 && I18N_LANG_COUNT <= 10);
    EXPECT(s, i18n_lang_at(0) != nullptr);
    EXPECT(s, i18n_lang_at((size_t)I18N_LANG_COUNT) == nullptr);
    bool has_en = false;
    for (size_t i = 0; i < (size_t)I18N_LANG_COUNT; i++) {
        const char *c = i18n_lang_at(i);
        EXPECT(s, c != nullptr);
        if (c && std::strcmp(c, "en") == 0) {
            has_en = true;
        }
    }
    EXPECT(s, has_en);
}

static void test_keys_nonempty(TestStats *s)
{
    i18n_set_lang("en");
    for (int k = 0; k < I18N_KEY_COUNT; k++) {
        const char *str = i18n_tr((i18n_key_t)k);
        EXPECT(s, str != nullptr && str[0] != '\0');
    }
    EXPECT_STREQ(s, i18n_tr((i18n_key_t)I18N_KEY_COUNT), "");
    EXPECT_STREQ(s, i18n_tr((i18n_key_t)-1), "");
}

static void test_apps_format(TestStats *s)
{
    i18n_set_lang("en");
    char buf[32];
    std::snprintf(buf, sizeof(buf), i18n_tr(I18N_APPS_N), 3);
    EXPECT(s, std::strstr(buf, "3") != nullptr);
}

static void test_install_progress(TestStats *s)
{
    char progress[64];
    i18n_set_lang("zh-CN");
    std::snprintf(progress, sizeof(progress), "%s %u%%", i18n_text("Verify package"), 42u);
    EXPECT_STREQ(s, progress, "正在校验本地安装包 42%");
    EXPECT_STREQ(s, i18n_text("Install resources"), "安装资源");
    i18n_set_lang("en");
    std::snprintf(progress, sizeof(progress), "%s %u%%", i18n_text("Verify package"), 42u);
    EXPECT_STREQ(s, progress, "Verifying local package 42%");
    EXPECT_STREQ(s, i18n_text("Install resources"), "Install resources");
}

static void test_compact_control_labels(TestStats *s)
{
    i18n_set_lang("zh-CN");
    EXPECT_STREQ(s, i18n_compact(nullptr), "");
    EXPECT_STREQ(s, i18n_compact("Check registration"), "检查");
    EXPECT_STREQ(s, i18n_compact(i18n_text("Check registration")), "检查");
    EXPECT_STREQ(s, i18n_compact("Get registration code"), "取码");
    EXPECT_STREQ(s, i18n_compact("XiaoKe-1234"), "XiaoKe-1234");
    EXPECT_STREQ(s, i18n_compact(""), "");
}

static void test_complete_ui(TestStats *s) {
    const char *sources[] = {
        "APP",
        "APP DETAILS",
        "About this app",
        "Account connected / private apps ready",
        "All categories",
        "App changed / ask to search again",
        "App is not installed",
        "App no longer installed",
        "App or permission changed / search again",
        "Ask for an app, a category or a feature",
        "BROWSE",
        "Back",
        "Base and storage",
        "Base is up to date",
        "Browse earlier apps",
        "Browse more apps",
        "Browse options",
        "CANCEL DOWNLOAD",
        "CONNECT ACCOUNT",
        "Cancel installation",
        "Cancel reply or recording",
        "Cannot cancel. Retry later",
        "Cannot remove app",
        "Cannot save request",
        "Cannot start app",
        "Check for updates",
        "Check latest Base",
        "Choose an app to open",
        "Choose sort",
        "Confirm cancel",
        "Confirm download and reboot",
        "Confirm remove",
        "Connect account",
        "Connect account and refresh store",
        "Connect or change Wi-Fi",
        "Connecting to Hub...",
        "Conversation",
        "DOWNLOAD",
        "Device binding code / 10 minutes",
        "Downloading / verifying",
        "Enter code in your Hub account",
        "Factory unavailable",
        "Featured only",
        "Filter this category",
        "Free Flash space",
        "Hold microphone / button",
        "Hold to speak / find and install",
        "I have entered the code",
        "INSTALLED",
        "Install app",
        "Install the app first",
        "Keep app",
        "Keep browsing public apps",
        "Keep download",
        "Loading store...",
        "MY APPS",
        "Manage space",
        "My apps",
        "Name A-Z",
        "Native standalone app",
        "Network setup",
        "Network setup closed",
        "New Base %s",
        "Newest",
        "Next page",
        "No code",
        "No installation / keep searching",
        "No pending installation",
        "OFF / tap to enable",
        "ON / tap to disable",
        "OPEN",
        "OPEN installed",
        "Open installed",
        "Open installed apps",
        "Pairing failed / check network or device owner",
        "Partial app will be removed",
        "Pending install",
        "Popular",
        "Previous page",
        "Private and shared apps",
        "REMOVE",
        "REMOVE APP",
        "Recommended",
        "Recover Base",
        "Refresh store",
        "Reinstall Base from full.bin",
        "Release to send / say install number",
        "Remove an app",
        "Retry download",
        "Retry or cancel download",
        "Return to store",
        "SETTINGS",
        "Selected filter",
        "Selected sort",
        "Settings",
        "Settings / Connect account to reconnect",
        "Show all categories",
        "Sign in / Devices / enter code",
        "Sort and filter",
        "Start without downloading",
        "Storage unavailable",
        "Store unavailable. Try Refresh",
        "UPDATE",
        "Update / reinstall",
        "Update Base",
        "VOICE APPS",
        "Voice apps",
        "Voice audio is not available on this port",
        "Voice is finishing / try again",
        "XIAOKE",
        "Connecting...",
        "Core update paused",
        "Keep the staging image",
        "RECOVERY",
        "Restart to retry / USB recovery",
        "Saved network",
        "Starting Base...",
        "Welcome home",
        "Preparing your apps",
        "Preparing the store",
        "WIFI SETUP",
        "BACK: use offline",
        "BACK",
        "DOWN",
        "HOLD MIC",
        "HOLD. SPEAK. FIND YOUR APPS.",
        "NETWORK NAME",
        "OPEN IN BROWSER",
        "SET",
        "UP",
        "YOUR APPS",
        "YOUR DEVICE. YOUR APPS.",
    };
    for (const char *lang : {"en", "zh-CN", "ja", "zh-TW", "ko", "de", "fr", "es", "pt-BR", "ru"}) {
        i18n_set_lang(lang);
        for (const char *source : sources) {
            const char *translated = i18n_text(source);
            EXPECT(s, translated && translated[0]);
            EXPECT(s, !std::strchr(translated, '|'));
        }
    }
    i18n_set_lang("zh-CN"); EXPECT_STREQ(s,i18n_text("My apps"),"我的固件");
    i18n_set_lang("ja"); EXPECT_STREQ(s,i18n_text("My apps"),"マイファームウェア");
    EXPECT_STREQ(s,i18n_text(nullptr),"");
    EXPECT_STREQ(s,i18n_text("an unknown user app name"),"an unknown user app name");
    i18n_set_lang("en");
}

int run_i18n_tests(void)
{
    TestStats stats = {};
    test_backup_and_switch(&stats);
    test_lang_table(&stats);
    test_keys_nonempty(&stats);
    test_apps_format(&stats);
    test_install_progress(&stats);
    test_compact_control_labels(&stats);
    test_complete_ui(&stats);
    std::printf("i18n: %d passed, %d failed\n", stats.passed, stats.failed);
    return stats.failed;
}
