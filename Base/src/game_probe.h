// C++20, Windows x64, BasePanel: minimal built-in game module used as a DMA smoke probe.
#pragma once
#include <memory>
#include <mutex>
#include <string>
#include "game_api.h"

namespace base {

// Reads the PE header at the target module base. Replace this module with a
// real GameModule implementation for the target game.
class ProbeGame final : public GameModule {
public:
    const char* name() const override { return "Process probe"; }
    void set_module_name(std::string name);
    bool sample(const DmaClient& dma, Snapshot& out) override;
private:
    mutable std::mutex mutex_;
    std::string module_name_;
};

std::unique_ptr<ProbeGame> create_probe_game();

} // namespace base
