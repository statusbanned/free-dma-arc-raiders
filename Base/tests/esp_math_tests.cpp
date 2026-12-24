// C++20, Windows x64, BasePanel: projection, aim math and MAKCU protocol tests.
#include "esp_math.h"
#include "aim_math.h"
#include "makcu_protocol.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
void check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
bool approx(float a, float b, float tolerance = 0.01f) {
    return std::fabs(a - b) <= tolerance;
}
base::Mat4 identity_matrix() {
    base::Mat4 m{};
    m.m[0] = m.m[5] = m.m[10] = m.m[15] = 1.f;
    return m;
}
}

int main() {
    try {
    const base::Mat4 identity = identity_matrix();
    base::ScreenPoint point;

    check(base::project_point(identity, {0.f, 0.f, 0.f}, 1920.f, 1080.f, point), "center projection failed");
    check(point.visible && approx(point.x, 960.f) && approx(point.y, 540.f), "center screen point wrong");

    check(base::project_point(identity, {0.5f, 0.5f, 0.f}, 1920.f, 1080.f, point), "quadrant projection failed");
    check(point.visible && approx(point.x, 1440.f) && approx(point.y, 270.f), "quadrant screen point wrong");

    base::Mat4 translated = identity;
    translated.m[12] = 10.f;
    check(base::project_point(translated, {0.f, 0.f, 0.f}, 100.f, 100.f, point), "translation projection failed");
    check(!point.visible && approx(point.x, 550.f), "translation should move point off-screen");

    base::Mat4 behind{};
    behind.m[11] = -1.f;
    behind.m[15] = -2.f;
    check(!base::project_point(behind, {0.f, 0.f, 0.f}, 100.f, 100.f, point), "behind-camera point accepted");

    const auto zero_color = base::distance_gradient(0.f, 200.f);
    check(approx(zero_color[0], 0.f) && approx(zero_color[1], 1.f), "distance gradient start wrong");
    const auto half_color = base::distance_gradient(100.f, 200.f);
    check(approx(half_color[0], 0.5f) && approx(half_color[1], 0.5f), "distance gradient midpoint wrong");
    const auto far_color = base::distance_gradient(900.f, 200.f);
    check(approx(far_color[0], 1.f) && approx(far_color[1], 0.f), "distance gradient end wrong");

    base::Snapshot snapshot;
    snapshot.valid = true;
    snapshot.view_projection = identity;
    base::Entity center;
    center.name = "center";
    center.distance = 50.f;
    center.head = {0.f, 0.f, 0.f};
    base::Entity side;
    side.kind = base::EntityKind::NPC;
    side.name = "side";
    side.distance = 10.f;
    side.head = {0.5f, 0.f, 0.f};
    base::Entity dead = center;
    dead.name = "dead";
    dead.alive = false;
    base::Entity local = center;
    local.local = true;
    snapshot.entities = {side, dead, local, center};

    base::AimTarget target = base::find_aim_target(snapshot, 1920.f, 1080.f, 300.f, 1000.f);
    check(target.found && target.entity_index == 3, "closest valid entity not selected");
    check(approx(target.delta_x, 0.f) && approx(target.delta_y, 0.f), "center delta wrong");

    snapshot.entities[3].alive = false;
    target = base::find_aim_target(snapshot, 1920.f, 1080.f, 600.f, 1000.f);
    check(target.found && target.entity_index == 0, "side entity should win when center is dead");

    snapshot.valid = false;
    check(!base::find_aim_target(snapshot, 1920.f, 1080.f, 300.f, 1000.f).found, "invalid snapshot produced target");

    // Separate player/bot activation filters and optional visibility skip.
    {
        base::Snapshot aim;
        aim.valid = true;
        aim.view_projection = identity;
        auto make = [](base::EntityKind kind, const char* name, float x, float dist, base::EntityVisibility vis) {
            base::Entity e;
            e.kind = kind;
            e.name = name;
            e.head = {x, 0.f, 0.f};
            e.distance = dist;
            e.visibility = vis;
            return e;
        };
        aim.entities.push_back(make(base::EntityKind::Player, "player_vis", 0.04f, 30.f, base::EntityVisibility::Visible));
        aim.entities.push_back(make(base::EntityKind::NPC, "bot_vis", 0.05f, 20.f, base::EntityVisibility::Visible));
        aim.entities.push_back(make(base::EntityKind::NPC, "bot_hidden", 0.02f, 10.f, base::EntityVisibility::Invisible));
        aim.entities.push_back(make(base::EntityKind::Player, "player_hidden", 0.01f, 5.f, base::EntityVisibility::Invisible));

        auto pick = base::find_aim_target(aim, 1920.f, 1080.f, 300.f, 1000.f);
        check(pick.found && pick.entity_index == 3, "closest target should be picked when filters are off");
        pick = base::find_aim_target(aim, 1920.f, 1080.f, 300.f, 1000.f, true, true, true);
        check(pick.found && pick.entity_index == 0, "visibility check must skip invisible targets");
        pick = base::find_aim_target(aim, 1920.f, 1080.f, 300.f, 1000.f, false, true, false);
        check(pick.found && pick.entity_index == 2, "bots-only filter wrong");
        pick = base::find_aim_target(aim, 1920.f, 1080.f, 300.f, 1000.f, false, true, true);
        check(pick.found && pick.entity_index == 1, "bots-only visibility filter wrong");
        pick = base::find_aim_target(aim, 1920.f, 1080.f, 300.f, 1000.f, true, false, true);
        check(pick.found && pick.entity_index == 0, "players-only filter wrong");
        pick = base::find_aim_target(aim, 1920.f, 1080.f, 300.f, 1000.f, false, false, false);
        check(!pick.found, "both filters off should find no target");
        aim.entities[3].visibility = base::EntityVisibility::Unknown;
        pick = base::find_aim_target(aim, 1920.f, 1080.f, 300.f, 1000.f, true, true, true);
        check(pick.found && pick.entity_index == 3, "unknown visibility should stay allowed when check is on");
    }

    base::AimSmoothingState state;
    int move_x = 0, move_y = 0;
    base::compute_aim_move(state, 7, 100.f, -50.f, 1.f, 0.f, move_x, move_y);
    check(move_x == 100 && move_y == -50, "direct aim move wrong");
    check(approx(state.residual_x, 0.f) && approx(state.residual_y, 0.f), "residual not consumed");
    base::compute_aim_move(state, 7, 0.5f, 0.f, 1.f, 0.f, move_x, move_y);
    check(move_x == 0 && move_y == 0, "deadzone should suppress tiny delta");
    state = {};
    base::compute_aim_move(state, 8, 100.f, 0.f, 1.f, 0.5f, move_x, move_y);
    check(move_x == 100, "first aim move on a new target should be immediate");
    base::compute_aim_move(state, 8, 50.f, 0.f, 1.f, 0.5f, move_x, move_y);
    check(move_x == 75, "smoothed move wrong");

    check(base::format_makcu_move(base::MakcuCommand::Move, 10, -20) == "km.move(10,-20)\r\n", "km.move format wrong");
    check(base::format_makcu_move(base::MakcuCommand::MoveNow, 99999, -99999) == "km.move_now(32767,-32767)\r\n",
        "km.move_now clamp wrong");
    check(std::string(base::makcu_command_name(base::MakcuCommand::MoveNow)) == "km.move_now", "command name wrong");

    std::cout << "Projection, distance gradient, aim selection/smoothing and MAKCU protocol tests passed\n";
    return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAILED: " << error.what() << std::endl;
        return 1;
    }
}
