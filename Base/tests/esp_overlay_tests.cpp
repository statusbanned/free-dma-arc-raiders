// C++20, Windows x64, BasePanel: ESP renderer color tests (knocked player highlight).
#include "esp_overlay.h"
#include "imgui.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
void check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }

base::Mat4 identity_matrix() {
    base::Mat4 m{};
    m.m[0] = m.m[5] = m.m[10] = m.m[15] = 1.f;
    return m;
}

base::Entity make_player(bool knocked, base::EntityVisibility visibility) {
    base::Entity e;
    e.kind = base::EntityKind::Player;
    e.name = knocked ? "KnockedPlayer" : "AlivePlayer";
    e.knocked = knocked;
    e.dead = false;
    e.alive = true;
    e.local = false;
    e.visibility = visibility;
    e.distance = 10.f;
    e.health = knocked ? 40.f : 100.f;
    e.max_health = 100.f;
    e.feet = {0.f, -0.20f, 0.f};
    e.head = {0.f, 0.20f, 0.f};
    e.bones = {{-0.06f, 0.10f, 0.f}, {0.06f, 0.10f, 0.f}, {0.f, -0.10f, 0.f}};
    e.skeleton_edges = {{0, 1}, {1, 2}, {2, 0}};
    return e;
}

struct CaseResult {
    bool hasKnockedColor{};
    bool hasVisibleColor{};
    bool hasInvisibleColor{};
    int skeletons{};
    int labels{};
};

CaseResult run_case(const base::Entity& entity, const base::EspOptions& options) {
    base::Snapshot snap;
    snap.valid = true;
    snap.view_projection = identity_matrix();
    snap.entities = {entity};
    const int alpha = static_cast<int>(0.95f * 255.f + 0.5f); // non-local player alpha
    const ImU32 knockedCol = base::color_u32(options.knocked_color, alpha);
    const ImU32 visibleCol = base::color_u32(options.visible_name_color, alpha);
    const ImU32 invisibleCol = base::color_u32(options.invisible_name_color, alpha);
    ImGui::NewFrame();
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    const int before = draw->VtxBuffer.Size;
    const base::EspStats stats = base::draw_esp(draw, snap, options, 800.f, 600.f);
    CaseResult result;
    for (int i = before; i < draw->VtxBuffer.Size; ++i) {
        const ImU32 color = draw->VtxBuffer[i].col;
        if (color == knockedCol) result.hasKnockedColor = true;
        if (color == visibleCol) result.hasVisibleColor = true;
        if (color == invisibleCol) result.hasInvisibleColor = true;
    }
    result.skeletons = stats.skeletons;
    result.labels = stats.labels;
    ImGui::Render();
    return result;
}
}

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

        base::EspOptions options;
        options.enabled = true;
        options.boxes = false;
        options.skeletons = true;
        options.names = true;
        options.health = false;
        options.shields = false;
        options.distance = false;
        options.snaplines = false;
        options.show_local = true;
        options.bots = false;
        options.dead_players = false;
        options.dead_boxes = false;
        options.dead_skeletons = false;
        options.dead_names = false;
        options.dead_tag = false;
        options.dead_distance = false;
        options.knocked_tag = false; // highlight must work even without the [knocked] label
        options.visibility_check = true;
        options.max_distance = 1000.f;
        options.name_size = 18.f;
        options.knocked_color = {0.10f, 0.20f, 0.95f};
        options.visible_skeleton_color = {0.10f, 0.90f, 0.10f};
        options.invisible_skeleton_color = {0.90f, 0.10f, 0.10f};
        options.visible_name_color = {0.10f, 0.90f, 0.10f};
        options.invisible_name_color = {0.90f, 0.10f, 0.10f};

        const CaseResult knockedVisible = run_case(make_player(true, base::EntityVisibility::Visible), options);
        check(knockedVisible.skeletons == 1, "knocked skeleton was not drawn");
        check(knockedVisible.labels > 0, "knocked name was not drawn");
        check(knockedVisible.hasKnockedColor, "knocked player skeleton/name is not drawn in Knocked color");
        check(!knockedVisible.hasVisibleColor, "knocked player still uses visible skeleton/name color");

        const CaseResult knockedInvisible = run_case(make_player(true, base::EntityVisibility::Invisible), options);
        check(knockedInvisible.hasKnockedColor, "invisible knocked player lost Knocked color");
        check(!knockedInvisible.hasInvisibleColor, "invisible knocked player still uses invisible skeleton/name color");

        const CaseResult aliveVisible = run_case(make_player(false, base::EntityVisibility::Visible), options);
        check(aliveVisible.hasVisibleColor && !aliveVisible.hasKnockedColor,
            "alive player must keep visible skeleton/name colors");

        // Dead ARC bots are controlled by the ARC tab, not by dead-player names/tags/distances.
        {
            base::Entity deadBot;
            deadBot.kind = base::EntityKind::NPC;
            deadBot.name = "Hornet";
            deadBot.alive = true;
            deadBot.dead = true;
            deadBot.distance = 10.f;
            deadBot.feet = {0.f, -0.20f, 0.f};
            deadBot.head = {0.f, 0.20f, 0.f};
            options.bots = true;
            options.dead_bots = true;
            options.dead_bot_tag = true;
            options.names = true;
            options.distance = false;
            options.dead_names = false;
            options.dead_tag = false;
            options.dead_distance = false;
            const CaseResult deadVisible = run_case(deadBot, options);
            check(deadVisible.labels > 0, "dead ARC bot name/label hidden by dead-player settings");
            options.dead_bots = false;
            const CaseResult deadHidden = run_case(deadBot, options);
            check(deadHidden.labels == 0, "dead ARC bot shown while Show dead is disabled");
        }

        ImGui::DestroyContext(ctx);
        std::cout << "ESP knocked player skeleton/name color tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAILED: " << error.what() << std::endl;
        return 1;
    }
}
