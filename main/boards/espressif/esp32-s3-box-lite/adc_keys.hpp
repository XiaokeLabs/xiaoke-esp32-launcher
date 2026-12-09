#pragma once
#include <cstdint>

// BOX-Lite 原生三键共用 ADC1_CH0；上游给出的范围是毫伏，不能当成原始 ADC 码。
// 输出同一键盘导航语义，30ms 去抖不允许阈值附近抖动产生重复确认。
class BoxLiteAdcKeys {
public:
    enum class Key { None, Previous, Confirm, Next };
    Key Update(int millivolts, int64_t now) {
        const int key = millivolts >= 2310 && millivolts <= 2510 ? 1 :
                        millivolts >= 1880 && millivolts <= 2080 ? 2 :
                        millivolts >= 720 && millivolts <= 920 ? 3 : 0;
        if (key != raw_) { raw_ = key; changed_ = now; }
        if (now - changed_ >= 30000) stable_ = raw_;
        return static_cast<Key>(stable_);
    }
private:
    int raw_ = 0, stable_ = 0;
    int64_t changed_ = 0;
};
