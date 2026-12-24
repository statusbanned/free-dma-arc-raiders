// C++20, Windows x64, BasePanel: overlay mini radar plotting, dead bots and per-category name tests.
#include "radar_overlay.h"
#include "imgui.h"
#include <Windows.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
void check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
base::Entity make_entity(base::EntityKind kind, const char* name, double x, double y, double z) {
    base::Entity e;
    e.kind = kind;
    e.name = name;
    e.alive = true;
    e.feet = {static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)};
    return e;
}
ImU32 expected_color(const std::array<float, 3>& rgb) {
    const auto channel = [](float value) {
        return static_cast<int>(std::clamp(value, 0.f, 1.f) * 255.f + 0.5f);
    };
    return IM_COL32(channel(rgb[0]), channel(rgb[1]), channel(rgb[2]), 255);
}
} // namespace

int main() {
    try {
        ImGuiContext* ctx = ImGui::CreateContext();
        ImGui::SetCurrentContext(ctx);
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = {800.f, 600.f};
        io.DeltaTime = 1.f / 60.f;
        io.BackendPlatformName = "test";
        io.BackendRendererName = "test";
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        io.Fonts->AddFontDefault();

        base::Snapshot snap;
        snap.valid = true;
        base::Entity local = make_entity(base::EntityKind::Player, "Local", 0.0, 0.0, 0.0);
        local.local = true;
        snap.entities.push_back(local);
        base::Entity visible = make_entity(base::EntityKind::Player, "Vis", 1000.0, 0.0, 0.0);
        visible.visibility = base::EntityVisibility::Visible;
        base::Entity invisible = make_entity(base::EntityKind::Player, "Inv", 2000.0, 0.0, 0.0);
        invisible.visibility = base::EntityVisibility::Invisible;
        base::Entity dead = make_entity(base::EntityKind::Player, "Dead", 3000.0, 0.0, 0.0);
        dead.dead = true;
        dead.alive = false;
        dead.visibility = base::EntityVisibility::Visible;
        base::Entity knocked = make_entity(base::EntityKind::Player, "Knocked", 3000.0, 2000.0, 0.0);
        knocked.knocked = true;
        knocked.visibility = base::EntityVisibility::Visible;
        base::Entity bot = make_entity(base::EntityKind::NPC, "Bot", 4000.0, 0.0, 0.0);
        base::Entity dead_bot = make_entity(base::EntityKind::NPC, "DeadBot", 4500.0, 1000.0, 0.0);
        dead_bot.dead = true;
        snap.entities.push_back(visible);
        snap.entities.push_back(invisible);
        snap.entities.push_back(dead);
        snap.entities.push_back(knocked);
        snap.entities.push_back(bot);
        snap.entities.push_back(dead_bot);
        snap.camera_forward = {1.f, 0.f, 0.f};
        snap.camera_right = {0.f, 1.f, 0.f};

        base::RadarOptions options;
        options.enabled = true;
        options.range = 80.f;
        options.size = 170.f;
        options.pos_x = 16.f;
        options.pos_y = 64.f;
        options.show_bots = true;
        options.show_dead_bots = true;
        options.show_player_names = false;
        options.show_dead_player_names = false;
        options.show_bot_names = false;
        options.visibility_check = true;
        options.visible_color = {0.10f, 0.90f, 0.10f};
        options.invisible_color = {0.90f, 0.10f, 0.10f};
        options.dead_player_color = {0.50f, 0.50f, 0.50f};
        options.knocked_color = {0.10f, 0.10f, 0.90f};
        options.bot_color = {0.90f, 0.50f, 0.10f};
        options.dead_bot_color = {0.20f, 0.70f, 0.80f};

        ImGui::NewFrame();
        ImDrawList* draw = ImGui::GetBackgroundDrawList();
        constexpr int kColors = 6;
        auto collect = [&](size_t from, bool present[kColors]) {
            const ImU32 want[kColors]{expected_color(options.visible_color), expected_color(options.invisible_color),
                expected_color(options.dead_player_color), expected_color(options.knocked_color),
                expected_color(options.bot_color), expected_color(options.dead_bot_color)};
            for (int i = 0; i < kColors; ++i) present[i] = false;
            for (int i = static_cast<int>(from); i < draw->VtxBuffer.Size; ++i) {
                const ImU32 color = draw->VtxBuffer[i].col;
                for (int k = 0; k < kColors; ++k) if (color == want[k]) present[k] = true;
            }
        };

        bool present[kColors]{};
        size_t mark = static_cast<size_t>(draw->VtxBuffer.Size);
        int plotted = base::draw_radar(*draw, snap, options, 800.f, 600.f);
        check(plotted == 6, "mini radar must plot visible, invisible, dead, knocked players, bot and dead bot");
        collect(mark, present);
        for (int i = 0; i < kColors; ++i) check(present[i], "radar marker color category is missing");

        // Visibility check off: both alive players use the invisible color, visible color disappears.
        options.visibility_check = false;
        mark = static_cast<size_t>(draw->VtxBuffer.Size);
        plotted = base::draw_radar(*draw, snap, options, 800.f, 600.f);
        check(plotted == 6, "mini radar count changed with visibility check off");
        collect(mark, present);
        check(!present[0] && present[1], "visibility check off must use Invisible color for players");
        check(present[2] && present[3] && present[4] && present[5],
            "dead/knocked/bot/dead-bot colors must not depend on visibility");

        // Bots hidden: both alive and dead bots disappear.
        options.visibility_check = true;
        options.show_bots = false;
        mark = static_cast<size_t>(draw->VtxBuffer.Size);
        plotted = base::draw_radar(*draw, snap, options, 800.f, 600.f);
        check(plotted == 4, "Show bots off must hide alive and dead bots only");
        collect(mark, present);
        check(!present[4] && !present[5] && present[0] && present[1] && present[2] && present[3],
            "bot colors must disappear when bots hidden");

        // Dead bots hidden independently of alive bots.
        options.show_bots = true;
        options.show_dead_bots = false;
        mark = static_cast<size_t>(draw->VtxBuffer.Size);
        plotted = base::draw_radar(*draw, snap, options, 800.f, 600.f);
        check(plotted == 5, "Show dead bots off must hide dead bots only");
        collect(mark, present);
        check(!present[5] && present[4] && present[0] && present[1] && present[2] && present[3],
            "dead bot color must disappear when dead bots hidden");

        // Per-category names: each toggle adds glyph vertices independently.
        options.show_dead_bots = true;
        auto draw_delta = [&]() {
            const size_t before = static_cast<size_t>(draw->VtxBuffer.Size);
            base::draw_radar(*draw, snap, options, 800.f, 600.f);
            return static_cast<int>(draw->VtxBuffer.Size - before);
        };
        auto reset_names = [&]() {
            options.show_player_names = false;
            options.show_dead_player_names = false;
            options.show_bot_names = false;
        };
        const int base_vertices = draw_delta();
        reset_names(); options.show_player_names = true;
        const int player_name_vertices = draw_delta();
        reset_names(); options.show_dead_player_names = true;
        const int dead_player_name_vertices = draw_delta();
        reset_names(); options.show_bot_names = true;
        const int bot_name_vertices = draw_delta();
        check(player_name_vertices > base_vertices, "player name toggle did not draw text");
        check(dead_player_name_vertices > base_vertices, "dead player name toggle did not draw text");
        check(bot_name_vertices > base_vertices, "bot name toggle did not draw text");

        // Disabled radar draws nothing.
        reset_names();
        options.enabled = false;
        mark = static_cast<size_t>(draw->VtxBuffer.Size);
        plotted = base::draw_radar(*draw, snap, options, 800.f, 600.f);
        check(plotted == 0 && draw->VtxBuffer.Size == static_cast<int>(mark), "disabled radar must plot nothing");

        ImGui::Render();
        ImGui::DestroyContext(ctx);
        std::cout << "Overlay mini radar color and name category tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAILED: " << error.what() << std::endl;
        return 1;
    }
}
