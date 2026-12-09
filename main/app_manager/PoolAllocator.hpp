#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

struct PoolRange { uint32_t address; uint32_t size; };

// 纯布局计算，无 Flash I/O。每次从真实表计算间隙：App 按 64 KiB 对齐，
// 数据按 4 KiB 对齐，可分别利用碎片，不要求整个 app/assets 连续。
inline bool allocate_pool_range(std::vector<PoolRange> occupied, uint32_t begin, uint32_t end,
                                uint32_t size, uint32_t alignment, uint32_t preferred, uint32_t *result)
{
    if (!result || begin >= end || !size || size > end - begin || !alignment ||
        (alignment & (alignment - 1))) return false;
    std::sort(occupied.begin(), occupied.end(), [](const auto &a, const auto &b) { return a.address < b.address; });
    uint32_t previous_end = 0;
    for (const auto &range : occupied) {
        if (!range.size || range.address > end || range.size > end - range.address || range.address < previous_end) return false;
        previous_end = range.address + range.size;
    }
    uint32_t cursor = begin, chosen = 0, smallest_waste = UINT32_MAX;
    bool found = false;
    const auto gap = [&](uint32_t low, uint32_t high) {
        if (preferred && preferred >= low && preferred <= high && !(preferred & (alignment - 1)) && size <= high - preferred) {
            chosen = preferred; smallest_waste = 0; found = true; return;
        }
        if (low > UINT32_MAX - (alignment - 1)) return;
        const uint32_t address = (low + alignment - 1) & ~(alignment - 1);
        if (address > high || size > high - address) return;
        const uint32_t waste = high - address - size;
        if (!found || waste < smallest_waste) { chosen = address; smallest_waste = waste; found = true; }
    };
    for (const auto &range : occupied) {
        if (range.address + range.size <= begin) continue;
        if (range.address > cursor) gap(cursor, range.address);
        cursor = std::max(cursor, range.address + range.size);
    }
    if (cursor < end) gap(cursor, end);
    if (found) *result = chosen;
    return found;
}
