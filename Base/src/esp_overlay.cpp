// C++20, Windows x64, BasePanel: generic ESP renderer over a GameModule snapshot (stalzone visual style).
#include "esp_overlay.h"
#include "esp_math.h"
#include "arc/custom_items.h"
#include "arc/loot_names.h"
#include "arc/ArcNames.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>

namespace base {
namespace {

ImU32 health_color_u32(float fraction, int alpha = 255) {
    std::array<float, 3> rgb{0.30f, 1.0f, 0.45f};
    if (fraction <= 0.3f) rgb = {1.00f, 0.28f, 0.28f};
    else if (fraction <= 0.6f) rgb = {1.00f, 0.85f, 0.20f};
    return color_u32(rgb, alpha);
}

ImU32 distance_color_u32(double distance, int alpha = 255) {
    const double t = std::clamp(distance / 100.0, 0.0, 1.0);
    const int v = static_cast<int>(std::lround(255.0 * t));
    return IM_COL32(255 - v, v, 0, alpha);
}

void draw_shadow_line(ImDrawList& draw, const ImVec2& a, const ImVec2& b, ImU32 color, ImU32 shadow, float width) {
    draw.AddLine(a, b, shadow, width + 1.5f);
    draw.AddLine(a, b, color, width);
}

// Pixel-aligned filled rectangle without rounding/AA: a 1 px bar or box line
// must cover exactly one screen pixel, not a blurred 2-3 px stroke.
float snap_px(float v) { return std::floor(v + 0.5f); }

bool bone_valid(const Vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) &&
        (std::fabs(v.x) > 1e-3f || std::fabs(v.y) > 1e-3f || std::fabs(v.z) > 1e-3f);
}

void draw_selection_line(ImDrawList& draw, float width, float height, const ScreenPoint& target) {
    const float cx = width * 0.5f, cy = height * 0.5f;
    const float tx = std::clamp(target.x, 0.f, width);
    const float ty = std::clamp(target.y, 0.f, height);
    draw.AddLine({cx, cy}, {tx, ty}, IM_COL32(0, 0, 0, 190), 3.5f);
    draw.AddLine({cx, cy}, {tx, ty}, IM_COL32(255, 222, 70, 240), 1.5f);
    draw.AddCircleFilled({tx, ty}, 4.f, IM_COL32(255, 222, 70, 240));
}

bool health_ready(const Entity& e, const EspOptions& o) {
    return o.health && !e.dead && e.max_health > 0.f && std::isfinite(e.health) && e.health > 0.f;
}

bool health_bar_visible(const Entity& e, const EspOptions& o) {
    return health_ready(e, o) && (o.health_mode == 1 || o.health_mode == 2);
}

bool health_text_visible(const Entity& e, const EspOptions& o) {
    return health_ready(e, o) && (o.health_mode == 0 || o.health_mode == 2);
}

bool shield_ready(const Entity& e, const EspOptions& o) {
    return o.shields && !e.dead && e.max_shield > 0.f && std::isfinite(e.max_shield) &&
        std::isfinite(e.shield) && e.shield >= 0.f;
}

bool shield_bar_visible(const Entity& e, const EspOptions& o) {
    return shield_ready(e, o) && (o.shield_mode == 1 || o.shield_mode == 2);
}

bool shield_text_visible(const Entity& e, const EspOptions& o) {
    return shield_ready(e, o) && (o.shield_mode == 0 || o.shield_mode == 2);
}

ImU32 shield_color_u32(float max_shield, int alpha = 255) {
    // Standard green (40), medium blue (70), large purple (90) capacities.
    if (max_shield <= 55.f) return IM_COL32(77, 217, 110, alpha);
    if (max_shield <= 80.f) return IM_COL32(77, 153, 255, alpha);
    return IM_COL32(184, 89, 255, alpha);
}

constexpr float kBarGapRatio = 0.16f;       // box edge -> first bar
constexpr float kBarStackGapRatio = 0.10f;  // gap between HP and shield on the same side

float bar_side_size(float box_w, float box_h, int bar_pos) {
    return bar_pos <= 1 ? box_w : box_h;
}

float bar_base_gap(float box_w, float box_h, int bar_pos) {
    return std::max(1.f, bar_side_size(box_w, box_h, bar_pos) * kBarGapRatio);
}

float bar_stack_spacing(float box_w, float box_h, int bar_pos) {
    return std::max(2.f, bar_side_size(box_w, box_h, bar_pos) * kBarStackGapRatio);
}

void draw_stat_bar(ImDrawList& draw,
    float left, float top, float right, float bottom, float display_width, float display_height,
    float fraction, ImU32 fill, int bar_pos, float bar_width, float bar_length,
    float extra_offset) {
    fraction = std::clamp(fraction, 0.f, 1.f);
    const float thickness = std::clamp(bar_width, 1.f, 24.f);
    const float length = std::clamp(bar_length, 0.f, 400.f);
    const float box_w = std::max(0.f, right - left);
    const float box_h = std::max(0.f, bottom - top);
    const int position = std::clamp(bar_pos, 0, 3);
    const bool vertical = position <= 1;
    // Small gap proportional to the box side, so the bar/box spacing keeps the
    // same proportions at any distance (at least 1 px on tiny distant boxes).
    // extra_offset pushes a second bar (shield) outwards on the same side.
    const float offset = bar_base_gap(box_w, box_h, position) + std::max(0.f, extra_offset);
    float x0 = 0.f, x1 = 0.f, y0 = 0.f, y1 = 0.f;
    if (vertical) {
        if (length > 0.f) {
            const float center_y = (top + bottom) * 0.5f;
            y0 = center_y - length * 0.5f;
            y1 = center_y + length * 0.5f;
            if (y1 < 0.f || y0 > display_height) return;
            y0 = std::max(y0, 0.f);
            y1 = std::min(y1, display_height);
        } else {
            y0 = std::clamp(top, 0.f, display_height);
            y1 = std::clamp(bottom, 0.f, display_height);
            if (y1 - y0 < 6.f) {
                const float center_y = std::clamp((top + bottom) * 0.5f, 3.f, std::max(3.f, display_height - 3.f));
                y0 = std::max(0.f, center_y - 3.f);
                y1 = std::min(display_height, y0 + 6.f);
            }
        }
        if (y1 <= y0) return;
        x0 = position == 0 ? left - offset - thickness : right + offset;
        x1 = x0 + thickness;
        if (x1 < 0.f || x0 > display_width) return;
        x0 = std::max(x0, 0.f);
        x1 = std::min(x1, display_width);
        if (x1 - x0 < 1.f) return;
    } else {
        if (length > 0.f) {
            const float center_x = (left + right) * 0.5f;
            x0 = center_x - length * 0.5f;
            x1 = center_x + length * 0.5f;
            if (x1 < 0.f || x0 > display_width) return;
            x0 = std::max(x0, 0.f);
            x1 = std::min(x1, display_width);
        } else {
            x0 = std::clamp(left, 0.f, display_width);
            x1 = std::clamp(right, 0.f, display_width);
            if (x1 - x0 < 6.f) {
                const float center_x = std::clamp((left + right) * 0.5f, 3.f, std::max(3.f, display_width - 3.f));
                x0 = std::max(0.f, center_x - 3.f);
                x1 = std::min(display_width, x0 + 6.f);
            }
        }
        if (x1 <= x0) return;
        y0 = position == 2 ? top - offset - thickness : bottom + offset;
        y1 = y0 + thickness;
        if (y1 < 0.f || y0 > display_height) return;
        y0 = std::max(y0, 0.f);
        y1 = std::min(y1, display_height);
        if (y1 - y0 < 1.f) return;
    }
    // Snap to whole pixels and use the rounded thickness as the exact pixel
    // size; old rounded/anti-aliased AddRectFilled made a 1 px bar 2-3 px wide.
    x0 = snap_px(x0);
    y0 = snap_px(y0);
    x1 = x0 + std::max(1.f, std::round(x1 - x0));
    y1 = y0 + std::max(1.f, std::round(y1 - y0));
    const ImVec2 a(x0, y0), b(x1, y1);
    draw.AddRectFilled({a.x - 1.f, a.y - 1.f}, {b.x + 1.f, b.y + 1.f}, IM_COL32(0, 0, 0, 200));
    draw.AddRectFilled(a, b, IM_COL32(28, 32, 38, 235));
    if (fraction > 0.f) {
        if (vertical) {
            const float fill_y = std::clamp(snap_px(b.y - (b.y - a.y) * fraction), a.y, b.y);
            if (b.y - fill_y >= 1.f) draw.AddRectFilled({a.x, fill_y}, b, fill);
        } else {
            const float fill_x = std::clamp(snap_px(a.x + (b.x - a.x) * fraction), a.x, b.x);
            if (fill_x - a.x >= 1.f) draw.AddRectFilled(a, {fill_x, b.y}, fill);
        }
    }
}

float shield_extra_offset(const Entity& e, const EspOptions& o, float box_w, float box_h) {
    if (!shield_bar_visible(e, o) || !health_bar_visible(e, o)) return 0.f;
    if (o.health_bar_pos != o.shield_bar_pos) return 0.f;
    // Health stays next to the box, shield sits one bar thickness further out
    // plus a proportional gap so the two bars never touch or overlap.
    const float hp_thickness = std::clamp(o.health_bar_width, 1.f, 24.f);
    return hp_thickness + bar_stack_spacing(box_w, box_h, o.shield_bar_pos);
}

// Outward reach of the bars placed on the given side (2 = top, 3 = bottom),
// used to keep the name/state label clear of top/bottom bars.
float bar_outer_reach(const Entity& e, const EspOptions& o, float box_w, float box_h, int side) {
    float reach = 0.f;
    if (health_bar_visible(e, o) && o.health_bar_pos == side) {
        reach = std::max(reach, bar_base_gap(box_w, box_h, side) +
            std::clamp(o.health_bar_width, 1.f, 24.f));
    }
    if (shield_bar_visible(e, o) && o.shield_bar_pos == side) {
        reach = std::max(reach, bar_base_gap(box_w, box_h, side) +
            shield_extra_offset(e, o, box_w, box_h) +
            std::clamp(o.shield_bar_width, 1.f, 24.f));
    }
    return reach;
}

void draw_health_bar(ImDrawList& draw, const Entity& e, const EspOptions& o,
    float left, float top, float right, float bottom, float display_width, float display_height) {
    if (!health_bar_visible(e, o)) return;
    draw_stat_bar(draw, left, top, right, bottom, display_width, display_height,
        e.health / e.max_health, health_color_u32(std::clamp(e.health / e.max_health, 0.f, 1.f), 255),
        o.health_bar_pos, o.health_bar_width, o.health_bar_length, 0.f);
}

void draw_shield_bar(ImDrawList& draw, const Entity& e, const EspOptions& o,
    float left, float top, float right, float bottom, float display_width, float display_height) {
    if (!shield_bar_visible(e, o)) return;
    const float box_w = std::max(0.f, right - left);
    const float box_h = std::max(0.f, bottom - top);
    draw_stat_bar(draw, left, top, right, bottom, display_width, display_height,
        e.shield / e.max_shield, shield_color_u32(e.max_shield, 255),
        o.shield_bar_pos, o.shield_bar_width, o.shield_bar_length,
        shield_extra_offset(e, o, box_w, box_h));
}

} // namespace

ImU32 color_u32(const std::array<float, 3>& color, int alpha) {
    const auto channel = [](float value) {
        return static_cast<int>(std::clamp(value, 0.f, 1.f) * 255.f + 0.5f);
    };
    return IM_COL32(channel(color[0]), channel(color[1]), channel(color[2]), std::clamp(alpha, 0, 255));
}

EspStats draw_esp(ImDrawList* draw, const Snapshot& snapshot, const EspOptions& options,
    float width, float height) {
    EspStats stats;
    if (!draw || !snapshot.valid || !options.enabled || width < 2.f || height < 2.f) return stats;
    ImFont* font = ImGui::GetFont();
    if (!font) return stats;
    const ImU32 shadow = IM_COL32(0, 0, 0, 170);
    for (const auto& entity : snapshot.entities) {
        if (!entity.alive) continue;
        if (entity.local && !options.show_local) continue;
        const bool is_bot = entity.kind == EntityKind::NPC;
        if (is_bot && !options.bots) continue;
        if (entity.dead && !(is_bot ? options.dead_bots : options.dead_players)) continue;
        const float distance_limit = is_bot ? options.bot_max_distance : options.max_distance;
        if (distance_limit > 0.f && entity.distance > distance_limit) continue;
        ScreenPoint feet, head;
        if (!project_point(snapshot.view_projection, entity.feet, width, height, feet)) continue;
        if (!project_point(snapshot.view_projection, entity.head, width, height, head)) continue;
        const float mid_x = feet.x;
        const float raw_top = std::min(head.y, feet.y);
        const float raw_bottom = std::max(head.y, feet.y);
        if (!std::isfinite(raw_top) || !std::isfinite(raw_bottom) || !std::isfinite(mid_x)) continue;
        // Box encloses the projected skeleton (not just head/feet) with a small
        // padding, so crouched or sideways-facing players never poke out of the
        // rectangle. Minimum size is slightly smaller than before (about 6x9 px)
        // and all edges still scale uniformly at distance.
        constexpr float kBoxAspect = 0.70f;
        constexpr float kMinBoxHeight = 7.f;
        constexpr float kMinBoxWidth = 6.f;
        float min_x = std::min(head.x, feet.x);
        float max_x = std::max(head.x, feet.x);
        float min_y = raw_top;
        float max_y = raw_bottom;
        if (entity.bones.size() >= 2 && !entity.skeleton_edges.empty()) {
            for (const BoneEdge& edge : entity.skeleton_edges) {
                if (edge.parent >= entity.bones.size() || edge.child >= entity.bones.size()) continue;
                const Vec3* points[2]{&entity.bones[edge.parent], &entity.bones[edge.child]};
                for (const Vec3* p : points) {
                    if (!bone_valid(*p)) continue;
                    ScreenPoint sp{};
                    if (!project_point(snapshot.view_projection, *p, width, height, sp)) continue;
                    if (!std::isfinite(sp.x) || !std::isfinite(sp.y)) continue;
                    min_x = std::min(min_x, sp.x);
                    max_x = std::max(max_x, sp.x);
                    min_y = std::min(min_y, sp.y);
                    max_y = std::max(max_y, sp.y);
                }
            }
        }
        const float content_h = std::max(0.f, max_y - min_y);
        const float content_w = std::max(0.f, max_x - min_x);
        const float pad = std::clamp(content_h * 0.06f, 1.5f, 6.f);
        const float box_h = std::max(content_h + pad * 2.f, kMinBoxHeight);
        const float box_w = std::min(std::max({content_w + pad * 2.f, box_h * kBoxAspect,
            kMinBoxWidth}), std::max(4.f, width * 2.f));
        const float center_x = (min_x + max_x) * 0.5f;
        const float center_y = (min_y + max_y) * 0.5f;
        const float top = center_y - box_h * 0.5f;
        const float bottom = center_y + box_h * 0.5f;
        const float left = center_x - box_w * 0.5f;
        const float right = center_x + box_w * 0.5f;
        const bool box_on_screen = !(right < 0.f || left > width || bottom < 0.f || top > height);
        const float alpha = entity.local ? 0.65f : 0.95f;
        const bool dead_bot = is_bot && entity.dead;
        const bool dead_player = !is_bot && entity.dead;
        const bool knocked_player = !is_bot && !entity.dead && entity.knocked;
        const std::array<float, 3>* state_rgb = dead_player ? &options.dead_player_color
            : knocked_player ? &options.knocked_color : nullptr;
        const ImU32 dead_color = color_u32(options.dead_bot_color,
            static_cast<int>(alpha * 255.f + 0.5f));
        const ImU32 state_color = state_rgb ? color_u32(*state_rgb,
            static_cast<int>(alpha * 255.f + 0.5f)) : 0;
        const bool state_tag_enabled = dead_bot ? options.dead_bot_tag
            : dead_player ? options.dead_tag
            : knocked_player ? (options.names && options.knocked_tag) : false;
        const char* state_tag = !state_tag_enabled ? nullptr
            : dead_bot ? "[corpse]"
            : dead_player ? "[dead]"
            : knocked_player ? "[knocked]" : nullptr;
        const ImU32 state_tag_color = dead_bot ? dead_color : state_color;
        const bool selected = options.selected_actor != 0 && entity.actor == options.selected_actor;
        // Visibility colors apply only to alive and knocked players (never bots or dead players).
        // When the visibility check is off, every eligible player uses the invisible colors.
        const bool visibility_player = !is_bot && !entity.dead;
        const bool visibility_visible = options.visibility_check &&
            entity.visibility == EntityVisibility::Visible;

        // Skeleton first, then snapline, box, health bar and the label row (stalzone order).
        if (options.skeletons && (!entity.dead || options.dead_skeletons) &&
            entity.bones.size() >= 2 && !entity.skeleton_edges.empty()) {
            const std::array<float, 3> skel_rgb = knocked_player ? options.knocked_color
                : visibility_player
                ? (visibility_visible ? options.visible_skeleton_color : options.invisible_skeleton_color)
                : dead_bot ? options.dead_bot_color
                : dead_player ? options.dead_player_color
                : options.bot_color;
            const ImU32 skel_color = color_u32(skel_rgb, static_cast<int>(alpha * 255.f + 0.5f));
            const float thickness = std::clamp(options.skeleton_thickness, 1.f, 2.5f);
            bool drew = false;
            for (const BoneEdge& edge : entity.skeleton_edges) {
                if (edge.parent >= entity.bones.size() || edge.child >= entity.bones.size()) continue;
                const Vec3& a3 = entity.bones[edge.parent];
                const Vec3& b3 = entity.bones[edge.child];
                if (!bone_valid(a3) || !bone_valid(b3)) continue;
                ScreenPoint a{}, b{};
                if (!project_point(snapshot.view_projection, a3, width, height, a) ||
                    !project_point(snapshot.view_projection, b3, width, height, b)) continue;
                draw_shadow_line(*draw, {a.x, a.y}, {b.x, b.y}, skel_color, shadow, thickness);
                drew = true;
            }
            if (drew) ++stats.skeletons;
        }

        if (options.snaplines && box_on_screen) {
            ImU32 line_color;
            if (options.snapline_color_by_distance) line_color = distance_color_u32(entity.distance);
            else if (dead_bot) line_color = dead_color;
            else if (dead_player) line_color = state_color;
            else if (visibility_player)
                line_color = color_u32(visibility_visible ? options.visible_snapline_color
                    : options.invisible_snapline_color, 243);
            else line_color = color_u32(options.bot_color, 243);
            ImVec2 line_start{width * 0.5f, height};
            if (options.snapline_origin == 1) line_start = {width * 0.5f, height * 0.5f};
            else if (options.snapline_origin >= 2) line_start = {width * 0.5f, 0.f};
            draw_shadow_line(*draw, line_start, {mid_x, bottom}, line_color, shadow, 1.0f);
            ++stats.snaplines;
        }

        // ARC bots never draw boxes; player boxes are alive/knocked visibility-colored or dead-colored.
        if (box_on_screen && options.boxes && !is_bot &&
            (!entity.dead || options.dead_boxes)) {
            const std::array<float, 3> box_rgb = visibility_player
                ? (visibility_visible ? options.visible_box_color : options.invisible_box_color)
                : options.dead_player_color;
            const ImU32 box_color = color_u32(box_rgb, static_cast<int>(alpha * 255.f + 0.5f));
            // Snap box edges and thickness to whole pixels and draw with filled
            // rectangles instead of AA AddPolyline/AddRect: a 1 px setting now
            // produces exactly 1 px straight corners/edges with no blurred 2-3 px
            // stroke and no rounded-corner artifacts.
            const float l = snap_px(left), t = snap_px(top), r = snap_px(right), d = snap_px(bottom);
            const float box_thickness = std::clamp(options.box_thickness, 1.f, 5.f);
            const float th = std::clamp(std::round(box_thickness), 1.f, 8.f);
            auto fill_rect = [&](float x0, float y0, float x1, float y1, ImU32 color) {
                if (x1 > x0 && y1 > y0) draw->AddRectFilled({x0, y0}, {x1, y1}, color);
            };
            if (options.box_style == 1) {
                const float side = std::min(r - l, d - t);
                const float corner = std::clamp(std::round(side * 0.28f), 2.f,
                    std::max(2.f, std::floor(side * 0.5f)));
                struct Arm { float x0, y0, x1, y1; };
                const Arm arms[8]{
                    {l, t, l + corner, t + th}, {l, t, l + th, t + corner},
                    {r - corner, t, r, t + th}, {r - th, t, r, t + corner},
                    {l, d - th, l + corner, d}, {l, d - corner, l + th, d},
                    {r - corner, d - th, r, d}, {r - th, d - corner, r, d},
                };
                for (const Arm& arm : arms)
                    fill_rect(arm.x0 - 1.f, arm.y0 - 1.f, arm.x1 + 1.f, arm.y1 + 1.f, shadow);
                for (const Arm& arm : arms)
                    fill_rect(arm.x0, arm.y0, arm.x1, arm.y1, box_color);
            } else {
                auto outline = [&](float x0, float y0, float x1, float y1, float thickness, ImU32 color) {
                    fill_rect(x0, y0, x1, y0 + thickness, color);
                    fill_rect(x0, y1 - thickness, x1, y1, color);
                    fill_rect(x0, y0, x0 + thickness, y1, color);
                    fill_rect(x1 - thickness, y0, x1, y1, color);
                };
                outline(l - 1.f, t - 1.f, r + 1.f, d + 1.f, th + 2.f, shadow);
                outline(l, t, r, d, th, box_color);
            }
            ++stats.boxes;
        }

        if (box_on_screen && health_bar_visible(entity, options)) {
            draw_health_bar(*draw, entity, options, left, top, right, bottom, width, height);
            ++stats.health;
        }
        if (box_on_screen && shield_bar_visible(entity, options)) {
            draw_shield_bar(*draw, entity, options, left, top, right, bottom, width, height);
            ++stats.shields;
        }

        if (box_on_screen) {
            struct Segment { const char* text; ImU32 color; float width{}; float height{}; float gap{}; float font_size{}; };
            std::array<Segment, 5> segments{};
            int count = 0;
            char health_text[32]{};
            char shield_text[32]{};
            char distance_text[32]{};
            // Dead ARC bots belong to the ARC tab (Show dead), not to dead-player names.
            const bool show_name = selected ||
                (options.names && (!dead_player || options.dead_names));
            const std::string shown_name = (is_bot && options.russian) ? LocalizedArcBotName(entity.name, true) : entity.name;
            if (show_name && !shown_name.empty()) {
                const float size = std::clamp(options.name_size, 8.f, 36.f);
                const ImVec2 ts = font->CalcTextSizeA(size, FLT_MAX, 0.f, shown_name.c_str());
                const ImU32 name_color = selected ? IM_COL32(255, 226, 70, 255)
                    : knocked_player ? state_color
                    : visibility_player
                    ? color_u32(visibility_visible ? options.visible_name_color : options.invisible_name_color,
                        static_cast<int>(alpha * 255.f + 0.5f))
                    : dead_bot ? dead_color
                    : dead_player ? state_color
                    : color_u32(options.bot_color, static_cast<int>(alpha * 255.f + 0.5f));
                segments[count++] = {shown_name.c_str(), name_color,
                    ts.x, ts.y, 0.f, size};
            }
            if (health_text_visible(entity, options)) {
                std::snprintf(health_text, sizeof(health_text), "%.0f", entity.health);
                const float fraction = std::clamp(entity.health / entity.max_health, 0.f, 1.f);
                const ImVec2 ts = ImGui::CalcTextSize(health_text);
                segments[count++] = {health_text, health_color_u32(fraction),
                    ts.x, ts.y, count > 0 ? 6.f : 0.f, 0.f};
            }
            if (shield_text_visible(entity, options)) {
                std::snprintf(shield_text, sizeof(shield_text), "%.0f", entity.shield);
                const ImVec2 ts = ImGui::CalcTextSize(shield_text);
                segments[count++] = {shield_text, shield_color_u32(entity.max_shield),
                    ts.x, ts.y, count > 0 ? 6.f : 0.f, 0.f};
            }
            if (options.distance && (!dead_player || options.dead_distance)) {
                std::snprintf(distance_text, sizeof(distance_text), "%.0fm", entity.distance);
                ImU32 distance_color;
                if (dead_bot) distance_color = dead_color;
                else if (dead_player) distance_color = state_color;
                else if (options.distance_color_by_distance) distance_color = distance_color_u32(entity.distance);
                else if (visibility_player)
                    distance_color = color_u32(visibility_visible ? options.visible_distance_color
                        : options.invisible_distance_color);
                else distance_color = color_u32(options.bot_color);
                const ImVec2 ts = ImGui::CalcTextSize(distance_text);
                segments[count++] = {distance_text, distance_color, ts.x, ts.y, count > 0 ? 6.f : 0.f, 0.f};
            }
            if (options.show_classes && !entity.class_name.empty() &&
                (!dead_player || options.dead_names)) {
                const ImVec2 ts = ImGui::CalcTextSize(entity.class_name.c_str());
                segments[count++] = {entity.class_name.c_str(),
                    IM_COL32(110, 220, 255, static_cast<int>(alpha * 255.f + 0.5f)),
                    ts.x, ts.y, count > 0 ? 6.f : 0.f, 0.f};
            }
            if (count > 0) {
                float total_w = 0.f, row_h = 0.f;
                for (int i = 0; i < count; ++i) {
                    total_w += segments[i].gap + segments[i].width;
                    row_h = std::max(row_h, segments[i].height);
                }
                const float name_offset = std::max(0.f, options.name_offset);
                const float box_w = std::max(0.f, right - left);
                const float box_h = std::max(0.f, bottom - top);
                const float top_bars = bar_outer_reach(entity, options, box_w, box_h, 2);
                const float bottom_bars = bar_outer_reach(entity, options, box_w, box_h, 3);
                float row_y = top - top_bars - row_h - name_offset;
                if (row_y < 2.f) row_y = bottom + bottom_bars + name_offset;
                float cursor_x = mid_x - total_w * 0.5f;
                cursor_x = std::clamp(cursor_x, 2.f, std::max(2.f, width - total_w - 2.f));
                for (int i = 0; i < count; ++i) {
                    const Segment& seg = segments[i];
                    cursor_x += seg.gap;
                    const float y = row_y + (row_h - seg.height) * 0.5f;
                    if (seg.font_size > 0.f) {
                        draw->AddText(font, seg.font_size, {cursor_x + 1.f, y + 1.f}, IM_COL32(0, 0, 0, 180), seg.text);
                        draw->AddText(font, seg.font_size, {cursor_x, y}, seg.color, seg.text);
                    } else {
                        draw->AddText({cursor_x + 1.f, y + 1.f}, IM_COL32(0, 0, 0, 180), seg.text);
                        draw->AddText({cursor_x, y}, seg.color, seg.text);
                    }
                    cursor_x += seg.width;
                }
                if (state_tag) {
                    const ImVec2 cs = ImGui::CalcTextSize(state_tag);
                    const float cx = std::clamp(mid_x - cs.x * 0.5f, 2.f,
                        (std::max)(2.f, width - cs.x - 2.f));
                    float cy = top_bars > 0.f ? row_y - cs.y - 2.f : row_y + row_h + 2.f;
                    if (cy < 2.f) cy = row_y + row_h + 2.f;
                    if (cy + cs.y > height - 2.f) cy = (std::max)(2.f, row_y - cs.y - 2.f);
                    draw->AddText({cx + 1.f, cy + 1.f}, IM_COL32(0, 0, 0, 180), state_tag);
                    draw->AddText({cx, cy}, state_tag_color, state_tag);
                }
                ++stats.labels;
            }
        }
    }
    if (options.loot_enabled) {
        const auto& cfg = custom_items();
        const int mini_count = static_cast<int>(std::min(options.loot_mini_distance.size(),
            options.loot_mini_color.size()));
        for (const auto& loot : snapshot.loot_actors) {
            if (options.hide_opened_containers && loot.is_container && loot.opened) continue;
            int chosen = -1;
            for (int idx : loot.match_indices) {
                if (idx >= 0 && idx < static_cast<int>(options.loot_item_enabled.size()) &&
                    options.loot_item_enabled[static_cast<std::size_t>(idx)] != 0 &&
                    idx < static_cast<int>(cfg.items.size())) {
                    chosen = idx;
                    break;
                }
            }
            if (chosen < 0) continue;
            const CustomEspItem& item = cfg.items[static_cast<std::size_t>(chosen)];
            if (item.mini_index < 0 || item.mini_index >= mini_count) continue;
            const float max_distance = options.loot_mini_distance[static_cast<std::size_t>(item.mini_index)];
            if (max_distance > 0.f && loot.distance > max_distance) continue;
            ScreenPoint point{};
            if (!project_point(snapshot.view_projection, loot.position, width, height, point) ||
                !point.visible) continue;
            const std::string label_text = loot_localized(item.show_name.empty() ? item.object_name : item.show_name, options.russian);
            if (label_text.empty()) continue;
            char text[192]{};
            const char* opened_tag = (loot.is_container && loot.opened)
                ? (options.russian ? "  [открыт]" : "  [opened]") : "";
            std::snprintf(text, sizeof(text), "%s  %.0fm%s", label_text.c_str(), loot.distance, opened_tag);
            const ImU32 color = color_u32(options.loot_mini_color[static_cast<std::size_t>(item.mini_index)], 255);
            const ImVec2 ts = ImGui::CalcTextSize(text);
            const float tx = std::clamp(point.x - ts.x * 0.5f, 2.f,
                (std::max)(2.f, width - ts.x - 2.f));
            const float ty = std::clamp(point.y - ts.y - 6.f, 2.f,
                (std::max)(2.f, height - ts.y - 2.f));
            // Crisp pixel-aligned dot: a 3x3 filled square on a snapped integer
            // pixel (with a 1 px dark outline) looks identical at any subpixel
            // position. AddCircleFilled without AA changed shape (square/blob)
            // whenever the projected point moved by a fraction of a pixel.
            const float dot_x = snap_px(point.x);
            const float dot_y = snap_px(point.y);
            draw->AddRectFilled({dot_x - 2.f, dot_y - 2.f}, {dot_x + 3.f, dot_y + 3.f}, IM_COL32(0, 0, 0, 170));
            draw->AddRectFilled({dot_x - 1.f, dot_y - 1.f}, {dot_x + 2.f, dot_y + 2.f}, color);
            draw->AddText({tx + 1.f, ty + 1.f}, IM_COL32(0, 0, 0, 190), text);
            draw->AddText({tx, ty}, color, text);
            ++stats.loot;
        }
    }
    if (options.debug_all_classes) {
        for (const auto& actor : snapshot.debug_actors) {
            ScreenPoint point{};
            if (!project_point(snapshot.view_projection, actor.position, width, height, point) ||
                !point.visible) continue;
            const bool selected = options.selected_actor != 0 && actor.actor == options.selected_actor;
            char text[192]{};
            std::snprintf(text, sizeof(text), "%s  %.0fm", actor.class_name.c_str(), actor.distance);
            const ImVec2 size = ImGui::CalcTextSize(text);
            const float tx = std::clamp(point.x + 6.f, 0.f, (std::max)(0.f, width - size.x));
            const float ty = std::clamp(point.y + 6.f, 0.f, (std::max)(0.f, height - size.y));
            draw->AddText({tx + 1.f, ty + 1.f}, IM_COL32(0, 0, 0, 200), text);
            draw->AddText({tx, ty}, selected ? IM_COL32(255, 226, 70, 255) : IM_COL32(210, 225, 255, 240), text);
        }
    }
    if (options.selected_actor != 0) {
        bool found = false;
        for (const auto& entity : snapshot.entities) {
            if (entity.actor != options.selected_actor || !entity.alive) continue;
            ScreenPoint feet{}, head{};
            if (!project_point(snapshot.view_projection, entity.feet, width, height, feet) ||
                !project_point(snapshot.view_projection, entity.head, width, height, head)) break;
            ScreenPoint target{(feet.x + head.x) * 0.5f, (feet.y + head.y) * 0.5f, 0.f, true};
            draw_selection_line(*draw, width, height, target);
            std::string label = (entity.kind == EntityKind::NPC && options.russian)
                ? LocalizedArcBotName(entity.name, true) : entity.name;
            if (entity.dead) label += "  [corpse]";
            if (!entity.class_name.empty()) { label += "  ["; label += entity.class_name; label += "]"; }
            const ImVec2 ts = ImGui::CalcTextSize(label.c_str());
            const float tx = std::clamp(target.x + 12.f, 2.f, (std::max)(2.f, width - ts.x - 2.f));
            const float ty = std::clamp(target.y - ts.y - 6.f, 2.f, (std::max)(2.f, height - ts.y - 2.f));
            draw->AddText({tx + 1.f, ty + 1.f}, IM_COL32(0, 0, 0, 220), label.c_str());
            draw->AddText({tx, ty}, IM_COL32(255, 226, 70, 255), label.c_str());
            found = true;
            break;
        }
        if (!found) {
            for (const auto& actor : snapshot.debug_actors) {
                if (actor.actor != options.selected_actor) continue;
                ScreenPoint point{};
                if (!project_point(snapshot.view_projection, actor.position, width, height, point)) break;
                draw_selection_line(*draw, width, height, point);
                char label[224]{};
                std::snprintf(label, sizeof(label), "%s  %.0fm", actor.class_name.c_str(), actor.distance);
                const ImVec2 ts = ImGui::CalcTextSize(label);
                const float tx = std::clamp(point.x + 12.f, 2.f, (std::max)(2.f, width - ts.x - 2.f));
                const float ty = std::clamp(point.y - ts.y - 6.f, 2.f, (std::max)(2.f, height - ts.y - 2.f));
                draw->AddText({tx + 1.f, ty + 1.f}, IM_COL32(0, 0, 0, 220), label);
                draw->AddText({tx, ty}, IM_COL32(255, 226, 70, 255), label);
                break;
            }
        }
    }
    if (options.aim_fov_circle && options.aim_fov_radius > 0.f) {
        draw->AddCircle({width * 0.5f, height * 0.5f}, options.aim_fov_radius,
            IM_COL32(255, 170, 40, 170), 96, 1.5f);
    }
    return stats;
}

} // namespace base
