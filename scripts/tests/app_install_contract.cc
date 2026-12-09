// Host artifact gate using the production parser and dynamic pool allocator.
#include "manifest/manifest_parser.h"
#include "app_manager/PoolAllocator.hpp"
#include <cassert>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <set>
#include <string>
#include "installer_geometry_host.hpp"

int main(int argc, char **argv) {
    assert((argc >= 6 && argc <= 9) || argc == 13);
    std::ifstream input(argv[1]);
    assert(input.good());
    const std::string json((std::istreambuf_iterator<char>(input)), {});
    const auto flash = static_cast<uint32_t>(std::stoul(argv[4]));
    const auto expected = std::stoi(argv[5]);
    auto index = std::make_unique<ManifestIndex>();
    const std::string layout(64, '0'); // Source and target layouts may differ.
    const bool ota = argc == 13;
    if (ota) {
        const ManifestCoreProfile profile{argv[10],argv[11],argv[12]};
        auto &candidate = index->apps[0];
        const bool parsed = manifest_parse_ota(json.c_str(),flash,argv[2],argv[3],layout.c_str(),&profile,&candidate);
        if (parsed && candidate.is_base) index->count = 1;
    } else {
        assert(manifest_parse(json.c_str(), flash, argv[2], argv[3], layout.c_str(), index.get()));
    }
    assert(index->count == expected);
    const uint32_t factory_size = argc >= 7 ? static_cast<uint32_t>(std::stoul(argv[6])) : 0x200000;
    const uint32_t app_alignment = argc >= 8 ? static_cast<uint32_t>(std::stoul(argv[7])) : 0x10000;
    assert(app_alignment == 0x1000 || app_alignment == 0x10000);
    assert(factory_size >= 0x100000 && factory_size <= 0x200000 && !(factory_size & 0xffff));
    const uint32_t pool_begin = 0x20000 + factory_size;
    physical_flash = flash;
    fixed[3].size = factory_size;
    if (argc >= 9 && index->count) {
        std::ifstream source(argv[8], std::ios::binary);
        const std::vector<uint8_t> table((std::istreambuf_iterator<char>(source)), {});
        partition_table::RawTable raw;
        assert(table.size() == sizeof(raw));
        std::memcpy(raw.data(), table.data(), sizeof(raw));
        assert(index->count == 1);
        const auto &candidate = index->apps[0];
        assert(source_table_matches(raw, candidate));
        if (ota) {
            assert(std::string(candidate.sha256) == argv[9]);
            assert(candidate.app_image_size <= factory_size && candidate.install_partition_count == 0);
        }
    }
    std::vector<PoolRange> occupied{{0x9000, 0x6000}, {0xf000, 0x2000},
                                    {0x11000, 0x1000}, {0x20000, factory_size}};
    for (int i = 0; i < index->count; ++i) {
        const auto &app = index->apps[i];
        uint32_t address = 0;
        // Identical alignment policy to the production install plan.
        const auto size = (app.app_image_size + app_alignment - 1) & ~(app_alignment - 1);
        assert(allocate_pool_range(occupied, pool_begin, flash, size, 0x10000, 0, &address));
        assert(address >= pool_begin && address % 0x10000 == 0);
        occupied.push_back({address, size});
        std::set<std::string> data_labels; // labels in this firmware's boot table
        for (int p = 0; p < app.install_partition_count; ++p) {
            // The App locates resources by their original compiled label.
            assert(data_labels.insert(app.install_partitions[p].label).second);
            const auto bytes = app.install_partitions[p].partition_size;
            assert(allocate_pool_range(occupied, pool_begin, flash, bytes, 4096, 0, &address));
            assert(address >= pool_begin && address % 4096 == 0);
            occupied.push_back({address, bytes});
        }
    }
    std::cout << index->count << " accepted and allocated\n";
}
