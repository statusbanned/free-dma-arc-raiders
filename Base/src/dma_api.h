#pragma once
#include <cstdint>
struct DmaInfo { std::uint32_t pid{}; std::uint64_t base{}; std::uint64_t size{}; };
struct DmaRequest { std::uint64_t address{}; void* data{}; std::uint32_t size{}; std::uint32_t bytesRead{}; };
struct DmaRegion { std::uint64_t base{}; std::uint64_t size{}; std::uint32_t protect{}; std::uint32_t type{}; };
using DmaConnect = bool (*)(const char*, DmaInfo*, char*, unsigned);
using DmaRead = bool (*)(std::uint64_t, void*, unsigned);
using DmaWrite = bool (*)(std::uint64_t, const void*, unsigned);
using DmaReadBatch = bool (*)(DmaRequest*, unsigned, bool);
using DmaMaintenance = bool (*)();
using DmaModuleBase = std::uint64_t (*)(const char*);
using DmaInitKeys = bool (*)(char*, unsigned);
using DmaReadKey = bool (*)(std::uint32_t, bool*);
using DmaReadInputs = bool (*)(std::uint32_t, bool*, bool*, bool*, bool*);
using DmaReadKeyBitmap = bool (*)(std::uint8_t*, unsigned);
using DmaDisconnect = void (*)();
using DmaProbeProcess = bool (*)(const char*, DmaInfo*);
using DmaVirtualRegions = bool (*)(DmaRegion*, unsigned, unsigned*);
