#pragma once
#include <chrono>
#include <cstdint>
#include <string>
#include "dma_key_bitmap.h"
struct DmaInputSnapshot {
    bool initialized{},valid{},down{};
    bool capsLock{},space{},mouse4{};
    std::uint32_t key{};
    // Full async key-state bitmap read by the input worker in the same DMA read
    // as `down`; two bits per virtual key (bit 0 = key held).
    DmaKeyBitmap keys{};
    std::chrono::steady_clock::time_point captured{};
    std::string status{"DMA disconnected"};
    bool KeyDown(unsigned virtual_key) const {
        return valid&&DmaKeyPressed(keys,virtual_key);
    }
    bool Held(std::uint32_t expected,std::chrono::steady_clock::time_point now)const {
        return initialized&&valid&&down&&key==expected&&now>=captured&&now-captured<=std::chrono::milliseconds(40);
    }
    bool Fresh(std::chrono::steady_clock::time_point now)const {
        return initialized&&valid&&now>=captured&&now-captured<=std::chrono::milliseconds(40);
    }
    bool JumpChord(std::chrono::steady_clock::time_point now)const{return Fresh(now)&&mouse4&&space;}
};
