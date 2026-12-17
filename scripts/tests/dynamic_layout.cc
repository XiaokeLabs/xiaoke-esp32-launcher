#include "install_geometry_stubs.hpp"
#include "app_manager/AppRegistry.hpp"
#include "app_manager/PoolAllocator.hpp"
#include "network/InstallPackageCache.hpp"
#include "network/http_client.h"
#include <zlib.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <set>
#include <string>
#include <utility>

constexpr uint8_t ESP_PARTITION_SUBTYPE_APP_OTA_MIN = 16;
constexpr uint8_t ESP_PARTITION_SUBTYPE_APP_OTA_MAX = 32;
constexpr const char *APP_PARTITION_NAME = "app";
const char *install_error = nullptr;
std::vector<esp_partition_info_t> live;
AppRegistry registry;
std::vector<std::pair<uint32_t, uint32_t>> erased;
unsigned reboot_count = 0;
bool fail_registry_remove = false;

#include "pending_layout.inc"
class AppManager {
public:
    bool running_from_factory() const { return true; }
    PendingLayout pending{};
    bool load_pending_layout(PendingLayout *out, bool *absent) const {
        *out = pending;
        *absent = !pending.app_id[0];
        return !*absent;
    }
    bool save_pending_layout(const PendingLayout &layout) { pending = layout; return true; }
    bool clear_pending_layout() { pending = {}; return true; }
};

bool app_registry_forget_display(const char*) { return true; }
bool core_update_active() { return false; }
bool read_current_table(std::vector<esp_partition_info_t> *entries, uint32_t flash) {
    assert(flash == physical_flash);
    *entries = live;
    return true;
}
bool app_registry_load(AppRegistry *output) {
    *output = registry;
    return true;
}
const InstalledAppRecord *app_registry_find(const AppRegistry &input, const char *id) {
    for (uint32_t i = 0; i < input.count; ++i)
        if (std::strcmp(input.apps[i].id, id) == 0) return &input.apps[i];
    return nullptr;
}
bool app_registry_remove(const char *id) {
    if (fail_registry_remove) return false;
    const auto *record = app_registry_find(registry, id);
    if (!record) return false;
    const size_t index = record - registry.apps;
    for (size_t i = index + 1; i < registry.count; ++i)
        registry.apps[i - 1] = registry.apps[i];
    registry.apps[--registry.count] = {};
    return true;
}
int esp_ota_set_boot_partition(const esp_partition_t *partition) {
    assert(partition == &fixed[3]);
    return ESP_OK;
}
int esp_flash_read(void *, void *data, uint32_t offset, size_t size) {
    const bool blank = std::any_of(erased.begin(), erased.end(), [&](const auto &range) {
        return offset >= range.first && offset + size <= range.first + range.second;
    });
    std::memset(data, blank ? 0xff : 0, size);
    return ESP_OK;
}
int esp_flash_erase_region(void *, uint32_t offset, uint32_t size) {
    assert(size == kSector);
    // Coalesce adjacent erase blocks within a single partition.
    const auto first = std::find_if(live.begin(),live.end(),[&](const auto& e){ return e.pos.offset == offset; });
    if (first != live.end()) erased.emplace_back(offset, size);
    else {
        assert(!erased.empty() && erased.back().first + erased.back().second == offset);
        erased.back().second += size;
    }
    return ESP_OK;
}
void esp_restart() { ++reboot_count; }
bool write_dynamic_table(const std::vector<esp_partition_info_t> &replacement);

void vTaskDelay(unsigned) {}
uint32_t esp_crc32_le(uint32_t seed, const uint8_t *data, size_t size) {
    return crc32(seed, data, size);
}
#include "production_layout.inc"

bool write_dynamic_table(const std::vector<esp_partition_info_t> &replacement) {
    if (!valid_table_geometry(replacement, physical_flash)) return false;
    live = replacement;
    return true;
}

static esp_partition_info_t fixed_entry(const esp_partition_t &partition) {
    esp_partition_info_t entry{};
    entry.magic = ESP_PARTITION_MAGIC;
    entry.type = partition.type;
    entry.subtype = partition.subtype;
    entry.pos = {partition.address, partition.size};
    std::strcpy(reinterpret_cast<char *>(entry.label), partition.label);
    return entry;
}

static void reset(uint32_t flash = 16u << 20, uint32_t factory_size = 0) {
    registry = {};
    live.clear();
    erased.clear();
    reboot_count = 0;
    fail_registry_remove = false;
    physical_flash = flash;
    fixed[3].size = factory_size ? factory_size : (flash == (4u << 20) ? 0x160000 : 0x1c0000);
    for (const auto &partition : fixed)
        live.push_back(fixed_entry(partition));
    install_error = nullptr;
}

static ManifestApp release(const char *id, uint32_t size, const char *resource = nullptr) {
    ManifestApp app{};
    std::strcpy(app.id, id);
    app.app_image_size = size;
    if (resource) {
        app.install_partition_count = 1;
        std::strcpy(app.install_partitions[0].label, resource);
        std::strcpy(app.install_partitions[0].subtype, "spiffs");
        app.install_partitions[0].partition_size = 0x5000;
    }
    return app;
}

static DynamicPlan place(const ManifestApp &app) {
    DynamicPlan plan;
    if (!build_dynamic_table(app, physical_flash, &plan)) {
        std::fprintf(stderr, "Cannot plan %s with %u installed: %s\n", app.id, registry.count,
                     install_error ? install_error : "no error text");
        std::abort();
    }
    assert(valid_table_geometry(plan.entries, physical_flash));
    assert(std::memcmp(plan.entries.data(), live.data(), fixed.size() * sizeof(live[0])) == 0);
    assert(plan.previous_entries.size() == live.size());
    assert(std::memcmp(plan.previous_entries.data(), live.data(), live.size() * sizeof(live[0])) == 0);
    for (const auto &peer : registry.apps) {
        if (!peer.valid || std::strcmp(peer.id, app.id) == 0) continue;
        const auto entry = std::find_if(plan.entries.begin(), plan.entries.end(),
                                        [&](const auto &item) { return same_label(item, peer.label); });
        assert(entry != plan.entries.end() && entry->pos.offset == peer.address && entry->pos.size == peer.size);
        for (size_t i = 0; i < peer.data_count; ++i) {
            const auto same = [&](const auto &item) { return same_label(item, peer.data_labels[i]); };
            const auto before = std::find_if(live.begin(), live.end(), same);
            const auto after = std::find_if(plan.entries.begin(), plan.entries.end(), same);
            assert(before != live.end() && after != plan.entries.end());
            assert(std::memcmp(&*before, &*after, sizeof(*before)) == 0);
        }
    }
    uint8_t subtype = ESP_PARTITION_SUBTYPE_APP_OTA_MIN;
    for (const auto &entry : plan.entries)
        if (dynamic_app(entry)) assert(entry.subtype == subtype++);
    return plan;
}

static void commit(const ManifestApp &app, const DynamicPlan &plan) {
    size_t index = 0;
    while (index < registry.count && std::strcmp(registry.apps[index].id, app.id) != 0) ++index;
    assert(index < XIAOKE_MAX_INSTALLED_APPS);
    if (index == registry.count) ++registry.count;
    auto &record = registry.apps[index];
    record = {};
    record.valid = 1;
    record.subtype = plan.app.subtype;
    record.address = plan.app.pos.offset;
    record.size = plan.app.pos.size;
    record.data_count = static_cast<uint8_t>(plan.data_labels.size());
    std::strcpy(record.id, app.id);
    std::strcpy(record.version, app.version);
    std::strcpy(record.label, reinterpret_cast<const char *>(plan.app.label));
    for (size_t i = 0; i < plan.data_labels.size(); ++i) {
        std::strcpy(record.data_labels[i], plan.data_labels[i].c_str());
        std::strcpy(record.source_labels[i], app.install_partitions[i].label);
    }
    live = plan.entries;
}

static void install(const ManifestApp &app) { commit(app, place(app)); }

static void rejects(const ManifestApp &app, const char *message) {
    const auto table = live;
    const auto saved = registry;
    DynamicPlan plan;
    assert(!build_dynamic_table(app, physical_flash, &plan));
    assert(install_error && std::strcmp(install_error, message) == 0);
    assert(live.size() == table.size() && std::memcmp(live.data(), table.data(), live.size() * sizeof(live[0])) == 0);
    assert(std::memcmp(&saved, &registry, sizeof(registry)) == 0);
}

static void remove(const ManifestApp &app, bool interrupt_registry_save = false) {
    const auto *record = app_registry_find(registry, app.id);
    assert(record);
    const auto before = live;
    const auto old_count = registry.count;
    std::vector<std::pair<uint32_t, uint32_t>> owned;
    std::vector<esp_partition_info_t> retained;
    for (const auto &entry : before) {
        bool selected = same_label(entry, record->label);
        for (size_t i = 0; i < record->data_count; ++i)
            selected = selected || same_label(entry, record->data_labels[i]);
        if (selected) owned.emplace_back(entry.pos.offset, entry.pos.size);
        else retained.push_back(entry);
    }
    assert(owned.size() == static_cast<size_t>(1 + record->data_count));
    uint8_t subtype = ESP_PARTITION_SUBTYPE_APP_OTA_MIN;
    for (auto &entry : retained) {
        if (dynamic_app(entry)) entry.subtype = subtype++;
    }
    erased.clear();
    const unsigned before_reboot = reboot_count;
    AppManager manager;
    if (interrupt_registry_save) {
        fail_registry_remove = true;
        assert(!http_uninstall_artifact(app.id, &manager));
        fail_registry_remove = false;
        assert(erased == owned && reboot_count == before_reboot);
        assert(registry.count == old_count && app_registry_find(registry, app.id));
        assert(live.size() == retained.size() && std::memcmp(live.data(), retained.data(), live.size() * sizeof(live[0])) == 0);
        erased.clear();
    }
    assert(http_uninstall_artifact(app.id, &manager));
    assert((interrupt_registry_save ? erased.empty() : erased == owned) && reboot_count == before_reboot);
    assert(live.size() == retained.size());
    assert(std::memcmp(live.data(), retained.data(), live.size() * sizeof(live[0])) == 0);
    assert(registry.count == old_count - 1 && !app_registry_find(registry, app.id));
}

static std::vector<ManifestApp> read_packages(const char *input, const char *board, const char *target,
                                              uint32_t flash) {
    std::ifstream manifests(input);
    std::vector<ManifestApp> apps;
    std::set<std::string> identities;
    const std::string layout(64, '0');
    auto index = std::make_unique<ManifestIndex>();
    for (std::string line; std::getline(manifests, line);) {
        if (!manifest_parse(line.c_str(), flash, board, target, layout.c_str(), index.get()) || index->count != 1)
            return {};
        if (!identities.insert(index->apps[0].id).second) return {};
        apps.push_back(index->apps[0]);
    }
    return manifests.eof() ? apps : std::vector<ManifestApp>{};
}

static int repository_matrix(const char *input, const char *board, const char *target,
                             uint32_t flash, uint32_t factory_size, const char *update_input) {
    const auto apps = read_packages(input, board, target, flash);
    if (apps.size() < 2) return 3;
    const size_t slots = std::min(apps.size(), XIAOKE_MAX_INSTALLED_APPS);
    const bool extra_available = apps.size() > slots;
    const auto peer = [&](size_t candidate, size_t position, size_t rank) -> const ManifestApp & {
        const size_t i = (candidate + position * 17 + rank) % (apps.size() - 1);
        return apps[i < candidate ? i : i + 1];
    };
    const auto populate = [&](size_t candidate, size_t position) {
        reset(flash, factory_size);
        size_t rank = 0;
        for (size_t slot = 0; slot < slots; ++slot)
            install(slot == position ? apps[candidate] : peer(candidate, position, rank++));
        assert(registry.count == slots);
    };

    unsigned initial = 0, replan = 0, capacity = 0, uninstalled = 0, reinstalled = 0, replaced = 0, retried = 0;
    for (size_t candidate = 0; candidate < apps.size(); ++candidate) {
        for (size_t position = 0; position < slots; ++position) {
            populate(candidate, position);
            ++initial;
            const uint32_t address = app_registry_find(registry, apps[candidate].id)->address;
            install(apps[candidate]);
            assert(registry.count == slots && app_registry_find(registry, apps[candidate].id)->address == address);
            ++replan;
            if (extra_available) {
                rejects(peer(candidate, position, slots - 1), "App slots full. Remove one");
                ++capacity;
            }
            const auto before_removal = live;
            const auto before_registry = registry;
            remove(apps[candidate]);
            ++uninstalled;
            live = before_removal;
            registry = before_registry;
            remove(apps[candidate], true);
            ++retried;
            install(apps[candidate]);
            assert(registry.count == slots);
            ++reinstalled;
            remove(peer(candidate, position, 0));
            install(peer(candidate, position, extra_available ? slots - 1 : 0));
            assert(registry.count == slots && app_registry_find(registry, apps[candidate].id));
            ++replaced;
        }
    }

    unsigned upgraded = 0, previous_after_remove = 0;
    if (update_input) {
        const auto updates = read_packages(update_input, board, target, flash);
        if (updates.empty()) return 3;
        for (const auto &update : updates) {
            const auto original = std::find_if(apps.begin(), apps.end(), [&](const auto &app) {
                return std::strcmp(app.id, update.id) == 0;
            });
            if (original == apps.end() || std::strcmp(original->sha256, update.sha256) == 0) return 3;
            const size_t candidate = original - apps.begin();
            for (size_t position = 0; position < slots; ++position) {
                populate(candidate, position);
                const auto old = *app_registry_find(registry, original->id);
                install(update);
                const auto *current = app_registry_find(registry, update.id);
                assert(current && registry.count == slots && std::strcmp(current->label, old.label) == 0);
                assert(std::strcmp(current->version, update.version) == 0 && current->size >= update.app_image_size);
                ++upgraded;
                remove(update);
                install(*original);
                const auto *restored = app_registry_find(registry, original->id);
                assert(restored && registry.count == slots && std::strcmp(restored->version, original->version) == 0);
                ++previous_after_remove;
            }
        }
    }
    std::printf("%zu %zu %u %u %u %u %u %u %u %u %u\n", apps.size(), slots,
                initial, replan, capacity, uninstalled, reinstalled, replaced, upgraded, previous_after_remove, retried);
    return 0;
}

int main(int argc, char **argv) {
    if (argc == 6 || argc == 7)
        return repository_matrix(argv[1], argv[2], argv[3], std::stoul(argv[4]), std::stoul(argv[5]),
                                 argc == 7 ? argv[6] : nullptr);
    if (argc != 1) return 2;
    {
        // A 320 KiB gap fits the update plus its split download, but only if the
        // app length is sector-rounded. Preserve both the old app and its neighbor.
        reset();
        install(release("active", 0x40000));
        const uint32_t pool = fixed[3].address + fixed[3].size;
        install(release("neighbor", physical_flash - pool - 0x90000));
        auto update = release("active", 0x20f00, "assets");
        auto &asset = update.install_partitions[0];
        asset.source_offset = 0x50000;
        asset.partition_size = asset.copy_size = 0x16000;
        update.app_source_offset = 0x20000;
        update.size = asset.source_offset + asset.copy_size;
        InstallPackageCache cache(update, 0x8000);
        const LayoutRequirements online{nullptr, &cache, pool};
        DynamicPlan plan;
        const auto full_bytes = cache.size;
        assert(!build_dynamic_table(update, physical_flash, &plan, true, 0x2000, online));
        assert(cache.size == full_bytes && !cache.app_slot && !cache.address);
        assert(build_dynamic_table(update, physical_flash, &plan, true, 0, online));
        assert(plan.replaced.empty() && plan.previous_label[0] && plan.app.pos.size == 0x21000);
        assert(cache.app_slot == plan.app.pos.offset && cache.size == 0x18000);
        assert(cache.address >= plan.data[0].pos.offset + asset.partition_size &&
               cache.address + cache.size <= physical_flash);
        // On retry the original table may still be live. Only the exact journaled
        // layout can be committed, even when the uncompressed slot also fits.
        PendingLayout pending{};
        pending.planned_table_crc = layout_crc(plan.entries);
        const LayoutRequirements resume{&pending};
        assert(!build_dynamic_table(update, physical_flash, &plan, true, 0x2000, resume));
        assert(build_dynamic_table(update, physical_flash, &plan, true, 0, resume));
        assert(plan.app.pos.size == 0x21000 && layout_crc(plan.entries) == pending.planned_table_crc);
        assert(build_dynamic_table(update, physical_flash, &plan, true, 0));
        assert(plan.app.pos.size == 0x30000);
    }
    {
        // A valid journal may have chosen a companion instead of the first-fit tail.
        reset();
        auto update = release("app", 0x21000);
        DynamicPlan companion, resumed;
        assert(plan_app_partitions(update, physical_flash, &companion, true, 0x2000, true));
        PendingLayout pending{};
        pending.planned_table_crc = layout_crc(companion.entries);
        assert(build_dynamic_table(update, physical_flash, &resumed, true, 0x2000, {&pending}));
        assert(resumed.display.type == ESP_PARTITION_TYPE_DATA && layout_crc(resumed.entries) == pending.planned_table_crc);
        ++pending.planned_table_crc;
        assert(!build_dynamic_table(update, physical_flash, &resumed, true, 0x2000, {&pending}));
    }
    {
        reset(16u << 20);
        install(release("current", 0x40000));
        install(release("neighbor", physical_flash - fixed[3].address - fixed[3].size - 0x80000));
        auto update = release("current", 0x30f00, "assets");
        update.install_partitions[0].partition_size = 0xf000;
        DynamicPlan rich, plain;
        assert(!build_dynamic_table(update, physical_flash, &rich, true, 0x2000));
        assert(build_dynamic_table(update, physical_flash, &plain, true, 0));
        assert(plain.replaced.empty() && plain.app.pos.size == 0x31000 &&
               plain.app.pos.offset == 0xfc0000 && valid_table_geometry(plain.entries, physical_flash));
    }
    for (const uint32_t flash : {4u << 20, 16u << 20}) {
        reset(flash);
        const auto first = release("first", 0x22345, "assets");
        const auto plan = place(first);
        assert(plan.app.pos.size == (flash == (4u << 20) ? 0x23000 : 0x30000));
        commit(first, plan);
        install(release("second", 0x20000, "other_data"));
        install(release("third", 0x20000, "assets"));
        install(release("fourth", 0x20000, "app1"));
        assert(strcmp(registry.apps[0].data_labels[0], registry.apps[2].data_labels[0]));
    }

    reset();
    for (unsigned n = 0; n < XIAOKE_MAX_INSTALLED_APPS; ++n) {
        char id[16];
        std::snprintf(id, sizeof(id), "app-%u", n);
        install(release(id, 0x40000));
    }
    rejects(release("seventeenth", 0x20000), "App slots full. Remove one");
    const auto old_address = registry.apps[0].address;
    install(release("app-0", 0x50000, "assets"));
    assert(registry.count == XIAOKE_MAX_INSTALLED_APPS && registry.apps[0].address != old_address);

    reset();
    install(release("large", 8u << 20));
    rejects(release("too-large", 7u << 20), "Not enough space. Remove app");

    reset();
    install(release("peer", 0x40000));
    const auto candidate = release("incoming", 0x40000, "app1");
    DynamicPlan plan;
    assert(build_dynamic_table(candidate, physical_flash, &plan));
    if (!valid_table_geometry(plan.entries, physical_flash)) {
        std::fputs("A published resource label collides with the planner's generated App slot\n", stderr);
        return 1;
    }
    assert(same_label(plan.app, "app2") && plan.data_labels.size() == 1 && plan.data_labels[0] != "app1");
    commit(candidate, plan);
    install(release("incoming", 0x50000, "app2"));

    reset();
    auto stock = release("xiaozhi", 0x260000, "nvs");
    strcpy(stock.install_partitions[0].subtype, "nvs");
    stock.install_partitions[0].partition_size = 0x4000;
    install(stock);
    const std::string private_label = registry.apps[0].data_labels[0];
    auto peer = stock;
    strcpy(peer.id, "peer");
    install(peer);
    assert(private_label != registry.apps[1].data_labels[0]);
    for (bool keep_old : {false, true}) {
        DynamicPlan upgrade;
        assert(build_dynamic_table(stock, physical_flash, &upgrade, keep_old));
        assert(upgrade.preserved_data == 1 && upgrade.data_labels[0] == private_label);
        assert(upgrade.previous_data_labels.empty());
        const auto same = [&](const auto &e) { return same_label(e, private_label.c_str()); };
        assert(std::count_if(upgrade.entries.begin(), upgrade.entries.end(), same) == 1);
        assert(std::find_if(live.begin(), live.end(), same)->pos.offset == upgrade.data[0].pos.offset);
    }
    stock.install_partitions[0].partition_size *= 2;
    rejects(stock, "NVS size changed. Remove app first");

    // The owner's original labels survive reordering, relocation and a peer
    // with an identical layout. New data and old data never share a slot.
    reset();
    auto files = release("storage", 0x60000, "config");
    strcpy(files.install_partitions[0].subtype, "nvs");
    files.install_partition_count = 2;
    auto &volume = files.install_partitions[1];
    strcpy(volume.subtype, "fat");
    strcpy(volume.label, "user_files");
    volume.partition_size = 0x200000;
    auto initial = place(files);
    assert(!initial.preserved_data && !initial.replaces_files);
    commit(files, initial);
    auto other = files;
    strcpy(other.id, "other");
    auto separate = place(other);
    assert(!separate.preserved_data && !separate.replaces_files);
    commit(other, separate);
    std::swap(files.install_partitions[0], files.install_partitions[1]);
    for (bool keep : {false, true}) {
        DynamicPlan next;
        assert(build_dynamic_table(files, physical_flash, &next, keep));
        assert(next.preserved_data == 3 && !next.replaces_files);
        assert(next.previous_data_labels.empty());
        for (int i = 0; i < 2; ++i) {
            assert(!memcmp(&next.data[i], &initial.data[1-i], sizeof(next.data[i])));
            assert(next.data_labels[i] != separate.data_labels[1-i]);
        }
        for (const auto &part : next.replaced) assert(dynamic_app(part));
        for (int change = 0; change < 5; ++change) {
            auto different = files;
            auto &part = different.install_partitions[0];
            if (change == 0) part.copy_size = 1;
            if (change == 1) part.partition_size += 4096;
            if (change == 2) strcpy(part.label, "other_label");
            if (change == 3) strcpy(part.subtype, "spiffs");
            if (change == 4) different.install_partition_count = 0;
            DynamicPlan replacement;
            assert(build_dynamic_table(different, physical_flash, &replacement, keep));
            assert(replacement.replaces_files && !(replacement.preserved_data & 1));
        }
    }
    // Both the new executable and its online staging space fit only when
    // the existing volume stays in place. A retry must reproduce the layout.
    reset();
    files.install_partitions[0].partition_size = 0x9e0000;
    files.app_image_size = 0x147330;
    files.app_source_offset = 0x10000;
    files.size = files.app_source_offset + files.app_image_size;
    install(files);
    InstallPackageCache staged_cache(files, 0x8000);
    DynamicPlan staged, resumed;
    const auto pool = fixed[3].address + fixed[3].size;
    assert(build_dynamic_table(files, physical_flash, &staged, true, 0, {nullptr, &staged_cache, pool}));
    assert(staged.preserved_data == 3 && !staged.replaces_files && staged.replaced.empty());
    assert(staged.app.pos.offset != registry.apps[0].address && staged_cache.size);
    PendingLayout resume;
    resume.planned_table_crc = layout_crc(staged.entries);
    assert(build_dynamic_table(files, physical_flash, &resumed, true, 0, {&resume}));
    assert(resumed.preserved_data == 3 && resumed.data_labels == staged.data_labels);

    // A legacy executable ends immediately before its private save. A large resource
    // fills most of the other gap, leaving room for display banks but not a second executable.
    reset(16u << 20, 0x1c0000);
    auto tight = release("tight-upgrade", 3599600, "save");
    strcpy(tight.install_partitions[0].subtype,"nvs");
    tight.install_partitions[0].partition_size=0x4000;
    tight.install_partition_count=2;
    strcpy(tight.install_partitions[1].label,"assets");
    strcpy(tight.install_partitions[1].subtype,"spiffs");
    tight.install_partitions[1].partition_size=0x800000;
    install(tight);
    const auto before=live;
    auto core=tight;
    core.is_base=true;
    core.install_partition_count=0;
    core.app_image_size=0x20000;
    DynamicPlan core_plan;
    assert(build_dynamic_table(core,physical_flash,&core_plan,false,0));
    assert(core_plan.replaced.empty() && core_plan.app.pos.offset!=registry.apps[0].address);
    for (const auto& part:before)
        assert(std::any_of(core_plan.entries.begin(),core_plan.entries.end(),[&](const auto& e) {
            return part.pos.offset==e.pos.offset && part.pos.size==e.pos.size && !memcmp(part.label,e.label,sizeof(e.label));
        }));
    DynamicPlan upgraded;
    assert(!plan_app_partitions(tight,physical_flash,&upgraded,false,16384,false));
    install_error=nullptr;
    assert(build_dynamic_table(tight,physical_flash,&upgraded,false,16384) && !install_error);
    assert(upgraded.preserved_data==1 && upgraded.app.pos.offset==registry.apps[0].address);
    const auto side=std::find_if(upgraded.entries.begin(),upgraded.entries.end(),[&](const auto &e) {
        return app_display_partition::belongs_to(e,upgraded.app.pos.offset);
    });
    assert(side!=upgraded.entries.end() && side->pos.size==16384);
    assert(std::any_of(before.begin(),before.end(),[&](const auto &e) {
        return !memcmp(&e,&upgraded.data[0],sizeof(e));
    }));
    commit(tight,upgraded);
    AppManager owner;
    assert(http_uninstall_artifact(tight.id,&owner));
    assert(std::none_of(live.begin(),live.end(),[&](const auto &e) {
        return app_display_partition::belongs_to(e,upgraded.app.pos.offset);
    }));
    // Each icon needs two sectors and each image ends near an MMU page boundary.
    // Growing each executable by a page used to crowd out the third local App.
    reset(16u << 20, 0x1c0000);
    install(release("resident", physical_flash - fixed[3].address - fixed[3].size - 0xb0000));
    const auto resident = registry.apps[0];
    for (const char *id : {"lan-a", "lan-b", "lan-c"}) {
        const auto incoming = release(id, 0x2f500, "assets");
        DynamicPlan local;
        assert(build_dynamic_table(incoming, physical_flash, &local, true, 8192));
        assert(valid_table_geometry(local.entries, physical_flash));
        assert(!(local.app.pos.offset & (kAppAlignment - 1)));
        assert(std::any_of(local.entries.begin(), local.entries.end(), [&](const auto &entry) {
            return app_display_partition::belongs_to(entry, local.app.pos.offset) && entry.pos.size == 8192;
        }));
        commit(incoming, local);
    }
    assert(registry.count == 4 && registry.apps[0].address == resident.address &&
           registry.apps[0].size == resident.size);
    std::puts("Dynamic layouts, private resource labels and NVS upgrade retention passed");
}
