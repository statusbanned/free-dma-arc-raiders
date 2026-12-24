// C++20, Windows x64, BasePanel: screen-space target selection and movement smoothing.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <string>
#include "esp_math.h"
#include "game_api.h"

namespace base {

struct AimTarget {
    bool found{};
    std::size_t entity_index{std::numeric_limits<std::size_t>::max()};
    float screen_x{};
    float screen_y{};
    float delta_x{};
    float delta_y{};
    float distance{};
    std::string name;
};

// Selects the living Player/ARC entity closest to the crosshair inside fov_radius.
// allow_players/allow_bots filter the two activation keys; require_visibility
// skips targets known to be Invisible (Unknown is allowed when timestamps are unavailable).
inline AimTarget find_aim_target(const Snapshot& snapshot, float display_width, float display_height,
    float fov_radius, float max_distance, bool allow_players = true, bool allow_bots = true,
    bool require_visibility = false) {
    AimTarget best;
    if (!snapshot.valid || display_width <= 1.f || display_height <= 1.f || fov_radius <= 0.f)
        return best;
    const float center_x = display_width * 0.5f;
    const float center_y = display_height * 0.5f;
    const float best_limit = fov_radius * fov_radius;
    float best_score = best_limit;
    for (std::size_t i = 0; i < snapshot.entities.size(); ++i) {
        const Entity& entity = snapshot.entities[i];
        if (!entity.alive || entity.local) continue;
        if (entity.kind == EntityKind::Player) {
            if (!allow_players) continue;
        } else if (entity.kind == EntityKind::NPC) {
            if (!allow_bots) continue;
        } else {
            continue;
        }
        if (require_visibility && entity.visibility == EntityVisibility::Invisible) continue;
        if (max_distance > 0.f && entity.distance > max_distance) continue;
        ScreenPoint point;
        if (!project_point(snapshot.view_projection, entity.head, display_width, display_height, point) ||
            !point.visible) continue;
        const float dx = point.x - center_x;
        const float dy = point.y - center_y;
        const float d2 = dx * dx + dy * dy;
        if (d2 > best_limit) continue;
        const bool better = !best.found || d2 < best_score - 1e-3f ||
            (std::fabs(d2 - best_score) <= 1e-3f && entity.distance < best.distance);
        if (!better) continue;
        best.found = true;
        best.entity_index = i;
        best.screen_x = point.x;
        best.screen_y = point.y;
        best.delta_x = dx;
        best.delta_y = dy;
        best.distance = entity.distance;
        best.name = entity.name;
        best_score = d2;
    }
    return best;
}

struct AimSmoothingState {
    float residual_x{};
    float residual_y{};
    float smoothed_x{};
    float smoothed_y{};
    std::size_t target_index{std::numeric_limits<std::size_t>::max()};
};

inline void reset_aim_smoothing(AimSmoothingState& state) {
    state = {};
}

// Converts a screen-space delta into relative mouse counts. speed scales the
// error before rounding; smoothness 0..0.95 slows convergence on new targets.
inline void compute_aim_move(AimSmoothingState& state, std::size_t target_index,
    float delta_x, float delta_y, float speed, float smoothness, int& move_x, int& move_y) {
    move_x = 0;
    move_y = 0;
    if (!std::isfinite(delta_x) || !std::isfinite(delta_y)) return;
    if (target_index != state.target_index) {
        state.target_index = target_index;
        state.smoothed_x = delta_x;
        state.smoothed_y = delta_y;
        state.residual_x = 0.f;
        state.residual_y = 0.f;
    }
    const float alpha = 1.f - std::clamp(smoothness, 0.f, 0.95f);
    state.smoothed_x += (delta_x - state.smoothed_x) * alpha;
    state.smoothed_y += (delta_y - state.smoothed_y) * alpha;
    constexpr float kDeadzonePixels = 1.5f;
    const bool inside_x = std::fabs(delta_x) <= kDeadzonePixels;
    const bool inside_y = std::fabs(delta_y) <= kDeadzonePixels;
    const float error_x = inside_x ? 0.f : state.smoothed_x;
    const float error_y = inside_y ? 0.f : state.smoothed_y;
    if (inside_x) state.residual_x = 0.f;
    if (inside_y) state.residual_y = 0.f;
    state.residual_x += std::clamp(error_x * std::max(0.f, speed), -500.f, 500.f);
    state.residual_y += std::clamp(error_y * std::max(0.f, speed), -500.f, 500.f);
    move_x = std::clamp(static_cast<int>(std::lround(state.residual_x)), -32767, 32767);
    move_y = std::clamp(static_cast<int>(std::lround(state.residual_y)), -32767, 32767);
    state.residual_x -= static_cast<float>(move_x);
    state.residual_y -= static_cast<float>(move_y);
}

} // namespace base
