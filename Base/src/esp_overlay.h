// C++20, Windows x64, BasePanel: generic ESP renderer over a GameModule snapshot (stalzone visual style).
#pragma once
#include <array>
#include "imgui.h"
#include "game_api.h"

namespace base {

struct EspOptions {
    bool enabled{true};
    bool boxes{true};
    bool skeletons{true};
    bool names{true};
    bool distance{true};
    bool health{true};
    bool shields{true};
    bool snaplines{false};
    bool show_local{false};
    bool bots{true};            // show ARC Raiders enemy AI actors (EntityKind::NPC)
    bool show_classes{false};   // debug: append raw bot UClass name to label
    float bot_max_distance{1000.f}; // separate bot visibility range in meters
    bool debug_all_classes{false};  // debug: draw raw class names for all readable actors
    bool dead_bots{true};           // show dead ARC bots ([corpse])
    bool dead_bot_tag{true};        // show [corpse] label on dead ARC bots
    bool dead_players{true};        // show dead players ([dead])
    bool dead_boxes{true};          // dead entities: draw boxes
    bool dead_skeletons{true};      // dead entities: draw skeletons
    bool dead_names{true};          // dead players: draw names/class (bots use names)
    bool dead_tag{true};            // dead players: draw [dead] state tag (bots use dead_bot_tag)
    bool dead_distance{true};       // dead players: draw distance text (bots use distance)
    bool knocked_tag{true};         // show [knocked] under knocked players
    bool visibility_check{true};    // visible/invisible colors for alive and knocked players
    bool russian{false};           // Russian display names for loot labels/categories
    bool loot_enabled{false};       // custom_items.json loot ESP
    bool hide_opened_containers{false}; // skip containers marked [opened]
    std::vector<std::uint8_t> loot_item_enabled; // per custom_items item enabled flag
    std::vector<float> loot_mini_distance;       // per custom mini category max distance
    std::vector<std::array<float, 3>> loot_mini_color; // per custom mini category color
    std::uint64_t selected_actor{}; // debug table selection: line + highlighted name
    std::array<float, 3> bot_color{1.00f, 0.62f, 0.16f};
    std::array<float, 3> dead_bot_color{0.55f, 0.55f, 0.60f};
    std::array<float, 3> knocked_color{1.00f, 0.78f, 0.20f};
    std::array<float, 3> dead_player_color{0.55f, 0.55f, 0.60f};
    std::array<float, 3> visible_box_color{0.35f, 0.93f, 0.43f};
    std::array<float, 3> invisible_box_color{0.93f, 0.35f, 0.35f};
    std::array<float, 3> visible_skeleton_color{0.35f, 0.93f, 0.43f};
    std::array<float, 3> invisible_skeleton_color{0.93f, 0.35f, 0.35f};
    std::array<float, 3> visible_name_color{0.35f, 0.93f, 0.43f};
    std::array<float, 3> invisible_name_color{0.93f, 0.35f, 0.35f};
    std::array<float, 3> visible_distance_color{0.35f, 0.93f, 0.43f};
    std::array<float, 3> invisible_distance_color{0.93f, 0.35f, 0.35f};
    std::array<float, 3> visible_snapline_color{0.35f, 0.93f, 0.43f};
    std::array<float, 3> invisible_snapline_color{0.93f, 0.35f, 0.35f};
    float max_distance{300.f};
    float name_size{14.f};
    float name_offset{3.f};
    int box_style{0};          // 0 square box, 1 container (corner brackets)
    float skeleton_thickness{1.5f};
    float box_thickness{1.0f}; // box outline / corner bracket thickness in px
    bool distance_color_by_distance{true};
    bool snapline_color_by_distance{false};
    int snapline_origin{0};    // 0 bottom of screen, 1 center, 2 top
    int health_mode{2};        // 0 text, 1 bar, 2 text + bar
    int health_bar_pos{0};     // 0 left, 1 right, 2 top, 3 bottom
    float health_bar_width{4.f};
    float health_bar_length{0.f}; // 0 = entity box height/width
    int shield_mode{1};        // 0 text, 1 bar, 2 text + bar
    int shield_bar_pos{0};     // 0 left, 1 right, 2 top, 3 bottom
    float shield_bar_width{4.f};
    float shield_bar_length{0.f}; // 0 = entity box height/width
    bool aim_fov_circle{false};
    float aim_fov_radius{};
};

struct EspStats {
    int boxes{};
    int skeletons{};
    int labels{};
    int health{};
    int shields{};
    int snaplines{};
    int loot{};
};

ImU32 color_u32(const std::array<float, 3>& color, int alpha = 255);
EspStats draw_esp(ImDrawList* draw, const Snapshot& snapshot, const EspOptions& options,
    float width, float height);

} // namespace base
