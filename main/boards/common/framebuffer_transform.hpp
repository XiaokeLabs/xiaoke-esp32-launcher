#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

// CPU 复制时完成旋转，输出始终是 RGB 驱动的原生物理帧缓冲。
// 不能对驱动自己的帧缓冲调用 swap_xy 后期待再次旋转：IDF 会跳过复制。
// mirror_x/y 作用于交换后的物理轴，与 esp_lcd RGB 的坐标语义一致。
struct FramebufferTransform {
    bool swap_xy = false, mirror_x = false, mirror_y = false;
    int Width(int physical_width, int physical_height) const { return swap_xy ? physical_height : physical_width; }
    int Height(int physical_width, int physical_height) const { return swap_xy ? physical_width : physical_height; }

    // 顺序写入型 QSPI 面板只接受从首行开始的连续帧。按物理条带反查逻辑像素，
    // 避免为了转屏再申请一个全屏缓冲；边界由持有真实屏幕尺寸的调用方检查。
    void CopyRows(uint16_t *destination, const uint16_t *source, int physical_width,
                  int physical_height, int first_row, int rows) const {
        const int logical_width = Width(physical_width, physical_height);
        for (int row = 0; row < rows; ++row) {
            const int py = mirror_y ? physical_height - 1 - first_row - row : first_row + row;
            for (int x = 0; x < physical_width; ++x) {
                const int px = mirror_x ? physical_width - 1 - x : x;
                const int sx = swap_xy ? py : px;
                const int sy = swap_xy ? px : py;
                destination[size_t(row) * physical_width + x] = source[size_t(sy) * logical_width + sx];
            }
        }
    }

    void Copy(uint16_t *destination, const uint16_t *source, int physical_width, int physical_height) const {
        if (!swap_xy && !mirror_x && !mirror_y) {
            std::memcpy(destination, source, size_t(physical_width) * physical_height * sizeof(uint16_t));
            return;
        }
        const int width = Width(physical_width, physical_height);
        const int height = Height(physical_width, physical_height);
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                int px = swap_xy ? y : x;
                int py = swap_xy ? x : y;
                if (mirror_x) px = physical_width - 1 - px;
                if (mirror_y) py = physical_height - 1 - py;
                destination[size_t(py) * physical_width + px] = source[size_t(y) * width + x];
            }
        }
    }
};
