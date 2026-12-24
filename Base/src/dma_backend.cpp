#include "dma_api.h"
#include "dma_key_bitmap.h"
#include "Memory/Memory.h"
#include <cstdio>
#include <mutex>
#include <atomic>
#include <condition_variable>
#include <chrono>
namespace {
DWORD activePid{};std::uint64_t activeBase{};std::mutex ioMutex;std::condition_variable ioReady;std::atomic<unsigned> realtimeWaiting{},metadataWaiting{};
bool keysReady{};
int ReadPriority(bool urgent){
    const int priority=GetThreadPriority(GetCurrentThread());
    return urgent||priority>=THREAD_PRIORITY_HIGHEST?2:priority<=THREAD_PRIORITY_LOWEST?0:1;
}
struct ReadGuard {
    int priority;std::unique_lock<std::mutex> lock;
    explicit ReadGuard(bool urgent):priority(ReadPriority(urgent)),lock(ioMutex,std::defer_lock) {
        if(priority==2)++realtimeWaiting;
        if(priority==1)++metadataWaiting;
        lock.lock();
        // Sampling/input retain preference, but a continuous stream of them
        // must not block setup, target metadata or restoration indefinitely.
        // A timed-out waiter still owns ioMutex before issuing any VMM call.
        if(priority<2)ioReady.wait_for(lock,std::chrono::milliseconds(priority==1?2:20),[&]{return realtimeWaiting.load()==0&&(priority==1||metadataWaiting.load()==0);});
    }
    ~ReadGuard(){if(priority==2)--realtimeWaiting;if(priority==1)--metadataWaiting;lock.unlock();ioReady.notify_all();}
};

// Resolve "process name -> current PID + main module base/size" freshly, so a
// restarted game (new PID, new ASLR base) is picked up instead of a stale PID.
// Caller must hold ioMutex (ReadGuard) and mem.vHandle must be initialized.
bool lookup_target_locked(const char* process, DmaInfo* info, char* error, unsigned capacity) {
    if (!process || !*process || !info || !mem.vHandle) {
        if (error && capacity) snprintf(error, capacity, "%s", "DMA not initialized");
        return false;
    }
    // Force a metadata refresh so the process list / module list see restarts.
    VMMDLL_ConfigSet(mem.vHandle, VMMDLL_OPT_REFRESH_FREQ_MEDIUM, 1);
    DWORD pid = 0;
    if (!VMMDLL_PidGetFromName(mem.vHandle, process, &pid) || !pid) {
        if (error && capacity) snprintf(error, capacity, "Target process not found");
        return false;
    }
    PVMMDLL_MAP_MODULEENTRY entry = nullptr;
    bool ok = VMMDLL_Map_GetModuleFromNameU(mem.vHandle, pid, process, &entry, VMMDLL_MODULE_FLAG_NORMAL) != FALSE;
    if ((!ok || !entry) && error && capacity) snprintf(error, capacity, "Module lookup failed for pid %lu", static_cast<unsigned long>(pid));
    if (!ok || !entry) return false;
    info->pid = pid;
    info->base = entry->vaBase;
    info->size = entry->cbImageSize;
    VMMDLL_MemFree(entry);
    if (!info->pid || !info->base || !info->size) {
        if (error && capacity) snprintf(error, capacity, "Incomplete process information");
        return false;
    }
    return true;
}
}

extern "C" __declspec(dllexport) bool BackendConnect(const char* process, DmaInfo* info, char* error, unsigned capacity) {
    try {
        if (!process || !*process || !info) throw std::runtime_error("Invalid process name");
        if (!mem.Init(process, false, false)) throw std::runtime_error("DMA initialization or process lookup failed");
        // Always resolve through VMMDLL with the current PID: mem.Init() keeps
        // its first process cached when the backend is reused after a restart.
        ReadGuard lock(false);
        DmaInfo fresh{};
        char lookupError[256]{};
        if (!lookup_target_locked(process, &fresh, lookupError, sizeof(lookupError)))
            throw std::runtime_error(lookupError[0] ? lookupError : "Incomplete process information");
        *info = fresh;
        ULONG64 refreshEnabled=1;
        if(!VMMDLL_ConfigGet(mem.vHandle,VMMDLL_OPT_CONFIG_IS_REFRESH_ENABLED,&refreshEnabled)||refreshEnabled)throw std::runtime_error("Expected application-managed DMA refresh");
        activePid = info->pid;
        activeBase = info->base;
        return true;
    } catch (const std::exception& e) {
        if (error && capacity) snprintf(error, capacity, "%s", e.what());
        return false;
    }
}
extern "C" __declspec(dllexport) bool BackendRead(std::uint64_t address, void* output, unsigned size) {
    ReadGuard lock(false);
    if (!address || !output || !size || !mem.vHandle) return false;
    DWORD got=0;return VMMDLL_MemReadEx(mem.vHandle,activePid,address,static_cast<PBYTE>(output),size,&got,VMMDLL_FLAG_NOCACHE|VMMDLL_FLAG_NOPAGING|VMMDLL_FLAG_NOCACHEPUT)&&got==size;
}
extern "C" __declspec(dllexport) bool BackendWrite(std::uint64_t address, const void* data, unsigned size) {
    ReadGuard lock(false);
    if(!activePid||!mem.vHandle||!address||!data||!size||size>256)return false;
    return VMMDLL_MemWrite(mem.vHandle,activePid,address,
        const_cast<PBYTE>(static_cast<const BYTE*>(data)),size)!=FALSE;
}
extern "C" __declspec(dllexport) bool BackendReadBatch(DmaRequest* requests, unsigned count, bool realtime) {
    ReadGuard lock(realtime);
    if (!requests || !count || count > 8192 || !activePid || !mem.vHandle) return false;
    auto handle = VMMDLL_Scatter_Initialize(mem.vHandle, activePid, VMMDLL_FLAG_NOCACHE|VMMDLL_FLAG_NOPAGING|VMMDLL_FLAG_NOCACHEPUT);
    if (!handle) return false;
    for (unsigned i = 0; i < count; ++i) {
        auto& r = requests[i]; r.bytesRead = 0;
        if (r.address && r.data && r.size && r.size <= 65536)
            VMMDLL_Scatter_PrepareEx(handle, r.address, r.size, static_cast<PBYTE>(r.data), reinterpret_cast<PDWORD>(&r.bytesRead));
    }
    const bool ok = VMMDLL_Scatter_ExecuteRead(handle) != FALSE;
    VMMDLL_Scatter_CloseHandle(handle);
    return ok;
}
extern "C" __declspec(dllexport) bool BackendMaintenance() {
    ReadGuard lock(false);
    if(!activePid||!mem.vHandle)return false;
    // Invalidate a third of translations each pass, including newly allocated pages.
    // Never enumerate all remote processes in the latency-sensitive session.
    return VMMDLL_ConfigSet(mem.vHandle,VMMDLL_OPT_REFRESH_FREQ_TLB_PARTIAL,1)!=FALSE;
}
extern "C" __declspec(dllexport) std::uint64_t BackendModuleBase(const char* name){
    ReadGuard lock(false);
    if(!name||!*name||!activePid||!mem.vHandle)return 0;
    return VMMDLL_ProcessGetModuleBaseU(mem.vHandle,activePid,name);
}
// Lightweight restart probe: steady state is a single 4-byte read from the
// current target's module base (cheap, no metadata refresh). Only when the old
// process is no longer readable do we pay for a process-list refresh to find
// the replacement PID.
extern "C" __declspec(dllexport) bool BackendProbeProcess(const char* process, DmaInfo* info) {
    if (!process || !*process || !info || !mem.vHandle || !activePid) return false;
    ReadGuard lock(false);
    std::uint8_t head[4]{};
    DWORD got = 0;
    const bool alive = activeBase &&
        VMMDLL_MemReadEx(mem.vHandle, activePid, activeBase, head, sizeof(head), &got,
            VMMDLL_FLAG_NOCACHE | VMMDLL_FLAG_NOPAGING | VMMDLL_FLAG_NOCACHEPUT) &&
        got == sizeof(head);
    if (alive) {
        info->pid = activePid;
        info->base = activeBase;
        info->size = 1;
        return true;
    }
    VMMDLL_ConfigSet(mem.vHandle, VMMDLL_OPT_REFRESH_FREQ_MEDIUM, 1);
    DWORD pid = 0;
    if (!VMMDLL_PidGetFromName(mem.vHandle, process, &pid) || !pid || pid == activePid) return false;
    info->pid = pid;
    info->base = 0;
    info->size = 0;
    return true;
}
extern "C" __declspec(dllexport) bool BackendVirtualRegions(DmaRegion* out, unsigned capacity, unsigned* count) {
    if (!count) return false;
    *count = 0;
    if (!activePid || !mem.vHandle) return false;
    ReadGuard lock(false);
    PVMMDLL_MAP_VAD map = nullptr;
    if (!VMMDLL_Map_GetVadU(mem.vHandle, activePid, FALSE, &map) || !map) return false;
    unsigned total = 0;
    for (DWORD i = 0; i < map->cMap; ++i) {
        const auto& e = map->pMap[i];
        if (e.vaStart >= 0x100000000ULL || e.vaEnd <= e.vaStart) continue;
        if (!e.fPrivateMemory || !e.MemCommit) continue;
        const std::uint64_t size = e.vaEnd - e.vaStart;
        if (size < 0x2000ULL || size > 0x100000ULL) continue;
        if (out && total < capacity) out[total] = { e.vaStart, size, e.Protection, e.VadType };
        ++total;
    }
    VMMDLL_MemFree(map);
    *count = total;
    return true;
}
extern "C" __declspec(dllexport) void BackendDisconnect() {
    // The lazy singleton owns the handle and closes it when the module unloads.
}
extern "C" __declspec(dllexport) bool BackendInitKeys(char* error,unsigned capacity) {
    ReadGuard lock(false);
    keysReady=false;
    try {
        if(!activePid||!mem.vHandle||!mem.GetKeyboard()||!mem.GetKeyboard()->InitKeyboard())
            throw std::runtime_error("DMALibrary key discovery failed (target Windows build / session)");
        bool down{};
        if(!mem.GetKeyboard()->ReadKeyState(VK_RBUTTON,down))
            throw std::runtime_error("Target key-state address found, but DMA read failed");
        keysReady=true;return true;
    }catch(const std::exception& e){if(error&&capacity)snprintf(error,capacity,"%s",e.what());return false;}
}
extern "C" __declspec(dllexport) bool BackendReadKey(std::uint32_t key,bool* down) {
    if(!down)return false;*down=false;
    ReadGuard lock(true);
    return keysReady&&key<256&&mem.vHandle&&mem.GetKeyboard()->ReadKeyState(key,*down);
}
extern "C" __declspec(dllexport) bool BackendReadKeyBitmap(std::uint8_t* output, unsigned size) {
    if (!output || size != 64) return false;
    ReadGuard lock(true);
    return keysReady && mem.vHandle && mem.GetKeyboard() &&
        mem.GetKeyboard()->ReadKeyBitmap(output, size);
}
extern "C" __declspec(dllexport) bool BackendReadInputsEx(std::uint32_t key,bool* down,bool* capsLock,bool* space,bool* mouse4) {
    if(!down||!capsLock||!space||!mouse4)return false;
    *down=*capsLock=*space=*mouse4=false;
    ReadGuard lock(true);
    DmaKeyBitmap bitmap{};
    if(!keysReady||key>=256||!mem.vHandle||!mem.GetKeyboard()->ReadKeyBitmap(bitmap.data(),static_cast<unsigned>(bitmap.size())))return false;
    *down=DmaKeyPressed(bitmap,key);*capsLock=DmaKeyPressed(bitmap,VK_CAPITAL);*space=DmaKeyPressed(bitmap,VK_SPACE);
    *mouse4=DmaKeyPressed(bitmap,VK_XBUTTON1);return true;
}
extern "C" __declspec(dllexport) bool BackendReadInputs(std::uint32_t key,bool* down,bool* capsLock,bool* space) {
    bool ignored{};return BackendReadInputsEx(key,down,capsLock,space,&ignored);
}
