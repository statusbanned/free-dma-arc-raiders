// C++20, Windows x64, BasePanel ARC module: DMA read adapter used by ported ARC decryption code.
#pragma once
#include <cstddef>
#include <cstdint>

class DmaClient;
struct DmaRequest;

class MemoryReader {
public:
    bool Read(std::uint64_t address, void* buffer, std::size_t size);
    // Raw scatter batch: every request is one DMA read in a single transaction.
    bool ReadBatch(DmaRequest* requests, unsigned count);
};

extern MemoryReader mem;

namespace arc_dma {
void bind(const DmaClient* dma, std::uint64_t base, std::uint64_t size);
void unbind();
} // namespace arc_dma
