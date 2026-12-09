#include "test_harness.h"
#include "../main/app_manager/PoolAllocator.hpp"
#include <cstdio>

int run_pool_allocator_tests()
{
    TestStats s{};
    uint32_t address = 0;
    const std::vector<PoolRange> fixed{{0x9000,0x6000},{0xf000,0x2000},{0x11000,0x1000},{0x20000,0x200000}};
    EXPECT(&s, allocate_pool_range(fixed,0x220000,0x1000000,0x10000,0x10000,0,&address));
    EXPECT(&s, address==0x220000);
    auto used=fixed; used.push_back({0x230000,0x10000}); used.push_back({0x280000,0x10000});
    EXPECT(&s, allocate_pool_range(used,0x220000,0x1000000,0x10000,0x10000,0,&address));
    EXPECT(&s,address==0x220000); // best fit preserves the large tail for a heavy App
    EXPECT(&s,allocate_pool_range(used,0x220000,0x1000000,0x10000,0x10000,0x250000,&address));
    EXPECT(&s,address==0x250000); // update reuses its old position when available
    used.push_back({0x220000,0xf000});
    EXPECT(&s,allocate_pool_range(used,0x220000,0x1000000,0x1000,0x1000,0,&address));
    EXPECT(&s,address==0x22f000); // resource data may use 4 KiB gaps
    EXPECT(&s,!allocate_pool_range(used,0x220000,0x290000,0x50000,0x10000,0,&address));
    EXPECT(&s,!allocate_pool_range({{0x220000,0x20000},{0x230000,0x20000}},0x220000,0x1000000,0x1000,0x1000,0,&address));
    EXPECT(&s,!allocate_pool_range({{0xfffff000,0x2000}},0x220000,UINT32_MAX,0x1000,0x1000,0,&address));
    EXPECT(&s,!allocate_pool_range({},0xfffff001,UINT32_MAX,1,0x10000,0,&address));
    EXPECT(&s,!allocate_pool_range({},0x220000,0x1000000,0,0x10000,0,&address));
    EXPECT(&s,!allocate_pool_range({},0x220000,0x1000000,4096,3,0,&address));
    std::printf("pool_allocator: %d passed, %d failed\n",s.passed,s.failed);
    return s.failed;
}
