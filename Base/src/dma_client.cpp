// C++20, Windows x64, BasePanel: single-target DMA client with automatic
// reconnect after game restarts (PID/base changes) and serialized backend access.
#include "dma_client.h"
#include "diag_log.h"
#include <filesystem>
#include <chrono>
#include <vector>
#include "frame_pacer.h"

namespace {
using Clock = std::chrono::steady_clock;
constexpr auto kTargetProbeInterval = std::chrono::milliseconds(1000);
constexpr auto kReconnectInterval = std::chrono::milliseconds(2000);
bool same_target(const DmaInfo& a, const DmaInfo& b) {
    return a.pid == b.pid;
}
}

DmaClient::~DmaClient() {
    autoReconnect_ = false;
    if (pending_.valid()) { pending_.wait(); Poll(); }
    Disconnect();
}
void DmaClient::ResetBackendLocked() {
    if (disconnect_) disconnect_();
    // Do not FreeLibrary while backendMutex_ is held by us if we might call back
    // into this DLL; FreeLibrary is safe here because no other thread can be in
    // a backend call without holding backendMutex_.
    if (module_) FreeLibrary(module_);
    module_ = nullptr; connect_ = nullptr; read_ = nullptr; write_ = nullptr;
    readBatch_ = nullptr; disconnect_ = nullptr; maintenance_ = nullptr;
    moduleBase_ = nullptr; initKeys_ = nullptr; readKey_ = nullptr;
    readInputs_ = nullptr; readKeyBitmap_ = nullptr; probeProcess_ = nullptr;
    virtualRegions_ = nullptr;
    connected_ = false; info_ = {}; status_ = "Disconnected";
    { std::lock_guard lock(inputMutex_); input_ = {}; }
}
void DmaClient::CloseBackend() {
    if (inputWorker_.joinable()) {
        inputWorker_.request_stop();
        inputWorker_.join();
    }
    {
        std::lock_guard lock(backendMutex_);
        readSharing_.Invalidate();
        ResetBackendLocked();
    }
}
bool DmaClient::LookupProcess(const std::string& process, DmaInfo& info) const {
    std::lock_guard lock(backendMutex_);
    if (!probeProcess_) return false;
    DmaInfo fresh{};
    if (!probeProcess_(process.c_str(), &fresh) || !fresh.pid)
        return false;
    info = fresh;
    return true;
}
void DmaClient::Connect(std::string process) {
    if (Busy() || connected_) return;
    if (process.empty()) { status_ = "Process name is empty"; return; }
    wchar_t path[32768]{};
    GetModuleFileNameW(nullptr, path, 32768);
    auto folder = std::filesystem::path(path).parent_path();
    // Keep the DLL search in the executable directory and Windows system folders.
    for (const auto* name : { L"vmm.dll", L"leechcore.dll", L"FTD3XX.dll", L"dma_backend.dll" }) {
        if (!std::filesystem::exists(folder / name)) {
            status_ = "Missing runtime file: " + std::filesystem::path(name).string();
            return;
        }
    }
    {
        std::lock_guard lock(backendMutex_);
        module_ = LoadLibraryExW((folder / L"dma_backend.dll").c_str(), nullptr,
            LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        if (!module_) { status_ = "Backend load failed, Windows error " + std::to_string(GetLastError()); return; }
        connect_ = reinterpret_cast<DmaConnect>(GetProcAddress(module_, "BackendConnect"));
        read_ = reinterpret_cast<DmaRead>(GetProcAddress(module_, "BackendRead"));
        write_ = reinterpret_cast<DmaWrite>(GetProcAddress(module_, "BackendWrite"));
        readBatch_ = reinterpret_cast<DmaReadBatch>(GetProcAddress(module_, "BackendReadBatch"));
        maintenance_ = reinterpret_cast<DmaMaintenance>(GetProcAddress(module_, "BackendMaintenance"));
        moduleBase_ = reinterpret_cast<DmaModuleBase>(GetProcAddress(module_, "BackendModuleBase"));
        disconnect_ = reinterpret_cast<DmaDisconnect>(GetProcAddress(module_, "BackendDisconnect"));
        initKeys_ = reinterpret_cast<DmaInitKeys>(GetProcAddress(module_, "BackendInitKeys"));
        readKey_ = reinterpret_cast<DmaReadKey>(GetProcAddress(module_, "BackendReadKey"));
        readInputs_ = reinterpret_cast<DmaReadInputs>(GetProcAddress(module_, "BackendReadInputsEx"));
        readKeyBitmap_ = reinterpret_cast<DmaReadKeyBitmap>(GetProcAddress(module_, "BackendReadKeyBitmap"));
        probeProcess_ = reinterpret_cast<DmaProbeProcess>(GetProcAddress(module_, "BackendProbeProcess"));
        virtualRegions_ = reinterpret_cast<DmaVirtualRegions>(GetProcAddress(module_, "BackendVirtualRegions"));
        if (!maintenance_ || !connect_ || !read_ || !write_ || !readBatch_ || !disconnect_ || !initKeys_ || !readKey_ || !readInputs_ || !readKeyBitmap_ || !probeProcess_ || !virtualRegions_) {
            ResetBackendLocked();
            status_ = "Backend API mismatch";
            return;
        }
        status_ = "Connecting...";
    }
    process_ = process;
    autoReconnect_ = true;
    targetLost_ = false;
    pending_ = std::async(std::launch::async, [this, process = std::move(process)] {
        Result result; char error[512]{};
        {
            std::lock_guard lock(backendMutex_);
            if (!connect_) { result.message = "Backend unloaded"; return result; }
            result.ok = connect_(process.c_str(), &result.info, error, sizeof(error));
            result.message = result.ok ? "Connected" : error;
            if (result.ok) {
                error[0] = 0;
                result.keysReady = initKeys_(error, sizeof(error));
                result.keyMessage = result.keysReady ? "DMA input ready" : error;
            }
        }
        return result;
    });
}
void DmaClient::Poll() {
    if (pending_.valid()) {
        if (pending_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        Result result = pending_.get();
        if (result.ok) {
            {
                std::lock_guard lock(backendMutex_);
                connected_ = true;
                info_ = result.info;
                status_ = std::move(result.message);
                ++generation_;
                { std::lock_guard ilock(inputMutex_); input_ = {}; input_.initialized = result.keysReady; input_.status = std::move(result.keyMessage); }
            }
            if (result.keysReady) StartInput();
            nextProbe_ = Clock::now() + kTargetProbeInterval;
            targetLost_ = false;
            diag::info("DMA connected pid=%u base=0x%llX size=0x%llX generation=%u",
                result.info.pid, static_cast<unsigned long long>(result.info.base),
                static_cast<unsigned long long>(result.info.size), generation_);
        } else {
            const std::string failed = result.message.empty() ? "DMA connect failed" : result.message;
            CloseBackend();
            diag::warn("DMA connect failed: %s", failed.c_str());
            if (autoReconnect_ && !process_.empty()) {
                targetLost_ = true;
                status_ = "Target unavailable; waiting for " + process_;
                nextRetry_ = Clock::now() + kReconnectInterval;
            } else {
                status_ = failed;
            }
        }
        return;
    }
    if (!autoReconnect_ || process_.empty()) return;
    const auto now = Clock::now();
    if (connected_) {
        if (now < nextProbe_) return;
        nextProbe_ = now + kTargetProbeInterval;
        DmaInfo current{};
        if (!LookupProcess(process_, current)) {
            const std::uint32_t oldPid = info_.pid;
            CloseBackend();
            targetLost_ = true;
            status_ = "Target exited; waiting for " + process_;
            nextRetry_ = now + kReconnectInterval;
            diag::warn("DMA target pid=%u exited; waiting for %s", oldPid, process_.c_str());
        } else if (!same_target(info_, current)) {
            const DmaInfo old = info_;
            CloseBackend();
            targetLost_ = true;
            diag::info("DMA target changed pid=%u->%u; reconnecting",
                old.pid, current.pid);
            Connect(process_);
        }
    } else if (targetLost_ && now >= nextRetry_) {
        nextRetry_ = now + kReconnectInterval;
        Connect(process_);
    }
}
void DmaClient::Disconnect() {
    if (Busy()) return;
    autoReconnect_ = false;
    targetLost_ = false;
    process_.clear();
    CloseBackend();
}
std::uint64_t DmaClient::ModuleBase(const char* name) const {
    std::lock_guard lock(backendMutex_);
    if (!connected_ || !moduleBase_ || !name || !*name) return 0;
    return moduleBase_(name);
}
bool DmaClient::Read(std::uint64_t address, void* data, unsigned size) const {
    std::lock_guard lock(backendMutex_);
    if (!connected_ || !read_) return false;
    return readSharing_.Read(address, data, size, [this](auto p, auto out, auto n) { return read_(p, out, n); });
}
bool DmaClient::Write(std::uint64_t address, const void* data, unsigned size) const {
    std::lock_guard lock(backendMutex_);
    if (!connected_ || !write_) return false;
    readSharing_.Invalidate();
    const bool ok = write_(address, data, size);
    readSharing_.Invalidate();
    return ok;
}
bool DmaClient::ReadBatch(DmaRequest* requests, unsigned count, bool realtime) const {
    std::lock_guard lock(backendMutex_);
    if (!connected_ || !readBatch_ || !requests || !count || count > 8192) return false;
    DmaBatchReadPlan plan(requests, count); auto& physical = plan.Physical();
    batchRequested_ += count; batchPhysical_ += physical.size();
    const bool ok = !physical.empty() && readBatch_(physical.data(), unsigned(physical.size()), realtime);
    plan.Complete(); return ok;
}
bool DmaClient::ReadRawBatch(DmaRequest* requests, unsigned count, bool realtime) const {
    std::lock_guard lock(backendMutex_);
    if (!connected_ || !readBatch_ || !requests || !count || count > 8192) return false;
    batchRequested_ += count; batchPhysical_ += count;
    return readBatch_(requests, count, realtime);
}
bool DmaClient::Maintain() const {
    std::lock_guard lock(backendMutex_);
    return connected_ && maintenance_ && maintenance_();
}
std::vector<DmaRegion> DmaClient::VirtualRegions() const {
    std::lock_guard lock(backendMutex_);
    std::vector<DmaRegion> out;
    if (!connected_ || !virtualRegions_) return out;
    unsigned count = 0;
    if (!virtualRegions_(nullptr, 0, &count) || !count) return out;
    if (count > 65536) count = 65536;
    out.resize(count);
    unsigned got = 0;
    if (!virtualRegions_(out.data(), count, &got)) { out.clear(); return out; }
    if (got < out.size()) out.resize(got);
    return out;
}
void DmaClient::StartInput() {
    inputWorker_ = std::jthread([this](std::stop_token stop) {
        FramePacer pacing;
        while (!stop.stop_requested()) {
            const auto started = std::chrono::steady_clock::now();
            const auto key = inputKey_.load(); DmaKeyBitmap bitmap{};
            bool ok = false;
            {
                std::lock_guard lock(backendMutex_);
                ok = connected_ && key < 256 && readKeyBitmap_ && readKeyBitmap_(bitmap.data(), static_cast<unsigned>(bitmap.size()));
            }
            DmaInputSnapshot sample; sample.initialized = true; sample.valid = ok; sample.key = key;
            // A failed read must not retain any pressed state.
            if (ok) {
                sample.keys = bitmap;
                sample.down = DmaKeyPressed(bitmap, key); sample.capsLock = DmaKeyPressed(bitmap, VK_CAPITAL);
                sample.space = DmaKeyPressed(bitmap, VK_SPACE); sample.mouse4 = DmaKeyPressed(bitmap, VK_XBUTTON1);
            }
            sample.captured = started; sample.status = ok ? "DMA input ready" : "DMA key read failed";
            { std::lock_guard lock(inputMutex_); input_ = std::move(sample); }
            pacing.WaitUntil(std::chrono::steady_clock::now() + std::chrono::milliseconds(8));
        }
    });
}
