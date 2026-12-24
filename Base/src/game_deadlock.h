// C++20, Windows x64, BasePanel: Deadlock (Source 2) DMA game module (ESP).
#pragma once
#include <memory>
#include "game_api.h"

namespace base {

// Deadlock module reading client.dll through DMA only (read-only).
std::unique_ptr<GameModule> create_deadlock_game();

} // namespace base
