// C++20, Windows x64, BasePanel: world-space mini radar drawn on the overlay.
#pragma once
#include <array>
#include "imgui.h"
#include "game_api.h"

namespace base {

struct RadarOptions {
    bool enabled{false};
    bool rings{true};
    bool show_bots{false};
    bool show_dead_bots{true};
    bool show_player_names{true};
    bool show_dead_player_names{true};
    bool show_bot_names{true};
    bool visibility_check{true};
    bool russian{false};
    float range{80.f}; // meters
    float size{170.f}; // screen pixels
    float pos_x{16.f};
    float pos_y{64.f};
    float units_per_meter{100.f}; // ARC world units are Unreal cm
    std::array<float, 3> visible_color{0.35f, 0.93f, 0.43f};
    std::array<float, 3> invisible_color{0.93f, 0.35f, 0.35f};
    std::array<float, 3> knocked_color{1.00f, 0.78f, 0.20f};
    std::array<float, 3> dead_player_color{0.55f, 0.55f, 0.60f};
    std::array<float, 3> bot_color{1.00f, 0.62f, 0.16f};
    std::array<float, 3> dead_bot_color{0.55f, 0.55f, 0.60f};
};

// Draws the circular radar that always rotates with the camera (center = local player).
// Returns the number of plotted entities.
int draw_radar(ImDrawList& draw, const Snapshot& snapshot, const RadarOptions& options,
    float display_width, float display_height);

} // namespace base
