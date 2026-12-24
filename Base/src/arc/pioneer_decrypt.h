#pragma once

#include <cstdint>
#include <string>

// C++20, Windows x64, BasePanel: ARC Raiders CL-1479628 compatibility wrappers.
// The live implementation lives in decrypt.cpp (namespace arc_live).

namespace PioneerDecrypt {

inline constexpr std::uint64_t kImageSize = 0x12AEC000ULL;

void ResetForNewProcess();
std::uint32_t ComparisonIndex(std::uint64_t object);
std::string FNameToString(std::uint32_t comparisonIndex);
std::string ObjectName(std::uint64_t object);
std::uint64_t ClassPointer(std::uint64_t object);
std::string ClassName(std::uint64_t object);
std::string DecodePlayerName(std::uint64_t playerState, std::uint64_t nameFieldOff = 0x470);

} // namespace PioneerDecrypt
