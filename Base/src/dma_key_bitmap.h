#pragma once
#include <array>
#include <cstdint>
using DmaKeyBitmap=std::array<std::uint8_t,64>;
inline bool DmaKeyPressed(const DmaKeyBitmap& bitmap,unsigned key){
    // Two bits per virtual key; the second bit is toggle state, not physical key-down.
    return key<256&&(bitmap[key/4]&(1u<<((key%4)*2)))!=0;
}
