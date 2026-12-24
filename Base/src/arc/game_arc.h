// C++20, Windows x64, BasePanel: ARC Raiders (PioneerGame.exe, UE5) DMA game module.
#pragma once
#include <memory>
#include "../game_api.h"

namespace base {

// Reads PioneerGame.exe through DmaClient only (read-only). Candidate layout/RVAs
// are ported from the user's other/2Simple_ARC_DMA source; live verification is
// required whenever the game build changes.
std::unique_ptr<GameModule> create_arc_game();

} // namespace base
