// C++20, Windows x64, BasePanel ARC module: DMA read adapter used by ported ARC decryption code.
#include "MemoryController.h"
#include "Global.h"
#include "../dma_client.h"
#include <atomic>

namespace globals {
std::uint64_t target_base = 0;
std::uint64_t target_size = 0;
}

namespace {
std::atomic<const DmaClient*> g_dma{nullptr};
}

MemoryReader mem;

namespace arc_dma {

void bind(const DmaClient* dma, std::uint64_t base, std::uint64_t size) {
    g_dma.store(dma, std::memory_order_release);
    globals::target_base = base;
    globals::target_size = size;
}

void unbind() {
    g_dma.store(nullptr, std::memory_order_release);
}

} // namespace arc_dma

bool MemoryReader::Read(std::uint64_t address, void* buffer, std::size_t size) {
    const DmaClient* dma = g_dma.load(std::memory_order_acquire);
    if (!dma || !address || !buffer || !size || size > 0xFFFFFFFFull)
        return false;
    return dma->Read(address, buffer, static_cast<unsigned>(size));
}

bool MemoryReader::ReadBatch(DmaRequest* requests, unsigned count) {
    const DmaClient* dma = g_dma.load(std::memory_order_acquire);
    if (!dma || !requests || !count || count > 8192) return false;
    return dma->ReadRawBatch(requests, count, false);
}
