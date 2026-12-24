#pragma once
#include <Windows.h>
#include <chrono>
#include <future>
#include <string>
#include <vector>
#include "dma_api.h"
#include "dma_input.h"
#include "dma_read_sharing.h"
#include <thread>
#include <mutex>
#include <atomic>

// C++20, Windows x64, BasePanel: single-target DMA client with automatic target
// re-discovery (game restart => new PID/base) and serialized backend access.
class DmaClient {
public:
    ~DmaClient();
    void Connect(std::string process);
    void Poll();
    void Disconnect();
    // Stop any DMA workers before Disconnect unloads the backend.
    bool Read(std::uint64_t address, void* data, unsigned size) const;
    bool Write(std::uint64_t address, const void* data, unsigned size) const;
    std::uint64_t ModuleBase(const char* name)const;
    bool ReadBatch(DmaRequest* requests, unsigned count, bool realtime=false) const;
    // One scatter call without range merging, for large sparse per-actor reads.
    bool ReadRawBatch(DmaRequest* requests, unsigned count, bool realtime=false) const;
    bool Maintain() const;
    // Low private committed memory maps of the target (for GObjects fallback scan).
    std::vector<DmaRegion> VirtualRegions() const;
    bool Busy() const { return pending_.valid(); }
    bool Connected() const { return connected_; }
    const std::string& Status() const { return status_; }
    const DmaInfo& Info() const { return info_; }
    std::uint32_t Generation() const { return generation_; }
    void SetInputKey(std::uint32_t key){inputKey_.store(key);}
    DmaInputSnapshot Input()const{std::lock_guard lock(inputMutex_);return input_;}
    DmaReadSharing::Statistics ReadStatistics()const{return readSharing_.Stats();}
    std::pair<std::uint64_t,std::uint64_t> BatchReadStatistics()const{return {batchRequested_.load(),batchPhysical_.load()};}
private:
    struct Result { bool ok{},keysReady{}; DmaInfo info{}; std::string message,keyMessage; };
    void StartInput();
    void CloseBackend();
    void ResetBackendLocked();
    bool LookupProcess(const std::string& process, DmaInfo& info) const;
    HMODULE module_{};
    DmaConnect connect_{};
    DmaRead read_{};
    DmaWrite write_{};
    DmaReadBatch readBatch_{};
    DmaDisconnect disconnect_{};
    DmaMaintenance maintenance_{};
    DmaModuleBase moduleBase_{};
    DmaInitKeys initKeys_{};
    DmaReadKey readKey_{};
    DmaReadInputs readInputs_{};
    DmaReadKeyBitmap readKeyBitmap_{};
    DmaProbeProcess probeProcess_{};
    DmaVirtualRegions virtualRegions_{};
    std::jthread inputWorker_;
    std::atomic_uint inputKey_{VK_RBUTTON};
    mutable std::mutex inputMutex_;
    DmaInputSnapshot input_;
    mutable std::mutex backendMutex_;
    std::future<Result> pending_;
    bool connected_{};
    DmaInfo info_{};
    std::string status_{"Disconnected"};
    std::string process_;
    bool autoReconnect_{true};
    bool targetLost_{};
    std::uint32_t generation_{};
    std::chrono::steady_clock::time_point nextProbe_{};
    std::chrono::steady_clock::time_point nextRetry_{};
    mutable DmaReadSharing readSharing_;
    mutable std::atomic_uint64_t batchRequested_{},batchPhysical_{};
};
