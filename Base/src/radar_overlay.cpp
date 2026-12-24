// C++20, Windows x64, BasePanel: world-space circular mini radar (always rotates with the camera).
#include "radar_overlay.h"
#include "arc/ArcNames.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace base {
namespace {

ImU32 rgba_u32(const std::array<float, 3>& rgb, int alpha = 255) {
    const auto channel = [](float value) {
        return static_cast<int>(std::clamp(value, 0.f, 1.f) * 255.f + 0.5f);
    };
    return IM_COL32(channel(rgb[0]), channel(rgb[1]), channel(rgb[2]), alpha);
}

bool radar_local_position(const Snapshot& snapshot, Vec3& out) {
    for (const auto& entity : snapshot.entities) {
        if (entity.kind == EntityKind::Player && entity.local) {
            out = entity.feet;
            return std::isfinite(out.x) && std::isfinite(out.y) && std::isfinite(out.z);
        }
    }
    if (!snapshot.valid) return false;
    out = snapshot.local_position;
    return std::isfinite(out.x) && std::isfinite(out.y) && std::isfinite(out.z);
}

void draw_radar_text(ImDrawList& draw, ImFont* font, float size, const ImVec2& pos, ImU32 color,
    const char* text) {
    if (!font || !text || !*text) return;
    draw.AddText(font, size, {pos.x + 1.f, pos.y + 1.f}, IM_COL32(0, 0, 0, 190), text);
    draw.AddText(font, size, pos, color, text);
}

} // namespace

int draw_radar(ImDrawList& draw, const Snapshot& snapshot, const RadarOptions& options,
    float display_width, float display_height) {
    if (!options.enabled || !snapshot.valid || !(display_width > 1.f) || !(display_height > 1.f)) return 0;
    const float margin = 16.f;
    const float max_size = std::min(display_width, display_height) - margin * 2.f;
    if (!(max_size >= 80.f)) return 0;
    const float size = std::clamp(options.size, 80.f, max_size);
    const float x0 = std::clamp(options.pos_x, margin, std::max(margin, display_width - size - margin));
    const float y0 = std::clamp(options.pos_y, margin, std::max(margin, display_height - size - margin));
    const ImVec2 a{x0, y0}, b{x0 + size, y0 + size};
    const ImVec2 center{x0 + size * 0.5f, y0 + size * 0.5f};
    const float radius = size * 0.5f - 8.f;
    const float range_m = std::clamp(options.range, 10.f, 500.f);
    const float units_per_meter = std::max(1.f, options.units_per_meter);
    const float range_units = range_m * units_per_meter;
    const float scale = radius / range_units;

    draw.AddRectFilled(a, b, IM_COL32(8, 10, 14, 175), 10.f);
    draw.AddRect(a, b, IM_COL32(130, 140, 160, 110), 10.f, 0, 1.0f);
    draw.PushClipRect(a, b, true);
    if (options.rings) {
        draw.AddCircle(center, radius, IM_COL32(130, 140, 160, 70), 48, 1.0f);
        draw.AddCircle(center, radius * 0.5f, IM_COL32(130, 140, 160, 55), 36, 1.0f);
        draw.AddLine({center.x - radius, center.y}, {center.x + radius, center.y}, IM_COL32(130, 140, 160, 45), 1.0f);
        draw.AddLine({center.x, center.y - radius}, {center.x, center.y + radius}, IM_COL32(130, 140, 160, 45), 1.0f);
    }

    double fx = snapshot.camera_forward.x, fy = snapshot.camera_forward.y;
    double rx = snapshot.camera_right.x, ry = snapshot.camera_right.y;
    const double flen = std::hypot(fx, fy);
    const double rlen = std::hypot(rx, ry);
    if (flen > 1e-6) { fx /= flen; fy /= flen; } else { fx = 1.0; fy = 0.0; }
    if (rlen > 1e-6) { rx /= rlen; ry /= rlen; } else { rx = 0.0; ry = 1.0; }
    Vec3 origin{};
    if (!radar_local_position(snapshot, origin)) return 0;
    ImFont* font = ImGui::GetFont();
    constexpr float kRadarFontSize = 12.f;

    int plotted = 0;
    auto plot_entity = [&](const Entity& e) {
        if (e.local) return;
        const bool is_player = e.kind == EntityKind::Player;
        const bool is_bot = e.kind == EntityKind::NPC;
        if (!is_player && !(is_bot && options.show_bots)) return;
        if (is_bot && e.dead && !options.show_dead_bots) return;
        const double dx = e.feet.x - origin.x;
        const double dy = e.feet.y - origin.y;
        if (std::hypot(dx, dy) > range_units) return;
        const double right = dx * rx + dy * ry;
        const double forward = dx * fx + dy * fy;
        const float px = static_cast<float>(center.x + right * scale);
        const float py = static_cast<float>(center.y - forward * scale);
        ImU32 color{};
        if (is_bot) {
            color = rgba_u32(e.dead ? options.dead_bot_color : options.bot_color, 255);
        } else if (e.dead) {
            color = rgba_u32(options.dead_player_color, 255);
        } else if (e.knocked) {
            color = rgba_u32(options.knocked_color, 255);
        } else if (options.visibility_check && e.visibility == EntityVisibility::Visible) {
            color = rgba_u32(options.visible_color, 255);
        } else {
            color = rgba_u32(options.invisible_color, 255);
        }
        draw.AddCircleFilled({px, py}, 4.4f, IM_COL32(0, 0, 0, 190), 12);
        draw.AddCircleFilled({px, py}, 3.0f, color, 12);
        if (e.dead) {
            // Hollow ring marks dead entities without changing the color category.
            draw.AddCircle({px, py}, 5.0f, color, 14, 1.2f);
        }
        const bool show_entity_name = is_bot ? options.show_bot_names
            : e.dead ? options.show_dead_player_names : options.show_player_names;
        const std::string shown_name = (is_bot && options.russian) ? LocalizedArcBotName(e.name, true) : e.name;
        if (show_entity_name && !shown_name.empty()) {
            const ImVec2 ts = font ? font->CalcTextSizeA(kRadarFontSize, 1.0e9f, 0.f, shown_name.c_str())
                : ImGui::CalcTextSize(shown_name.c_str());
            const float tx = std::clamp(px + 5.f, a.x + 2.f, std::max(a.x + 2.f, b.x - ts.x - 2.f));
            const float ty = std::clamp(py - ts.y * 0.5f, a.y + 2.f, std::max(a.y + 2.f, b.y - ts.y - 2.f));
            draw_radar_text(draw, font, kRadarFontSize, {tx, ty}, color, shown_name.c_str());
        }
        ++plotted;
    };
    for (const auto& e : snapshot.entities)
        if (e.kind != EntityKind::Player) plot_entity(e);
    for (const auto& e : snapshot.entities)
        if (e.kind == EntityKind::Player) plot_entity(e);
    draw.AddCircleFilled(center, 4.2f, IM_COL32(0, 0, 0, 180), 12);
    draw.AddCircleFilled(center, 2.8f, IM_COL32(245, 245, 245, 235), 12);
    draw.PopClipRect();
    char caption[48]{};
    std::snprintf(caption, sizeof(caption), options.russian ? "%.0f м" : "%.0f m", range_m);
    draw_radar_text(draw, font, kRadarFontSize, {x0 + 10.f, y0 + 6.f}, IM_COL32(190, 196, 208, 200), caption);
    return plotted;
}

} // namespace base
