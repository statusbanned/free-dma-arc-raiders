// C++20, Windows x64, BasePanel: minimal built-in game module used as a DMA smoke probe.
#include "game_probe.h"
#include "diag_log.h"

namespace base {

void ProbeGame::set_module_name(std::string name) {
    std::lock_guard lock(mutex_);
    module_name_ = std::move(name);
}

bool ProbeGame::sample(const DmaClient& dma, Snapshot& out) {
    out = {};
    if (!dma.Connected()) {
        out.status = "DMA not connected";
        return false;
    }
    const DmaInfo& info = dma.Info();
    out.pid = info.pid;
    std::string module_name;
    {
        std::lock_guard lock(mutex_);
        module_name = module_name_;
    }
    out.module_base = module_name.empty() ? info.base : dma.ModuleBase(module_name.c_str());
    if (!out.module_base) {
        out.status = "Module base not found";
        return false;
    }
    unsigned char header[2]{};
    if (!dma.Read(out.module_base, header, 2) || header[0] != 'M' || header[1] != 'Z') {
        out.status = "Module PE header not readable";
        return false;
    }
    out.valid = true;
    out.status = "PE header verified";
    return true;
}

std::unique_ptr<ProbeGame> create_probe_game() {
    return std::make_unique<ProbeGame>();
}

} // namespace base
