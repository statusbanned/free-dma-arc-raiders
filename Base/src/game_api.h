// C++20, Windows x64, BasePanel: game module interface and shared snapshot structures.
#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
#include "dma_client.h"

namespace base {

struct Vec3 {
    float x{};
    float y{};
    float z{};
};

// Row-vector matrix: clip = [x y z 1] * view_projection (see esp_math.h).
struct Mat4 {
    float m[16]{};
};

enum class EntityKind {
    Player,
    NPC,
    Item,
    Other,
};

struct BoneEdge {
    std::uint16_t parent{};
    std::uint16_t child{};
};

enum class EntityVisibility {
    Unknown,
    Visible,
    Invisible,
};

// Renderer timestamps come from UPrimitiveComponent::LastRenderTime (+0x470)
// and LastRenderTimeOnScreen (+0x474). A mesh visible in the current frame has
// both equal to the local player's current on-screen render timestamp; a mesh
// behind cover or off screen keeps stale timestamps.
inline EntityVisibility classify_visibility(float last_render_time,
    float last_render_time_on_screen, float reference_render_time, float tolerance = 0.10f) {
    if (!std::isfinite(last_render_time) || !std::isfinite(last_render_time_on_screen) ||
        !std::isfinite(reference_render_time) || last_render_time <= 0.f ||
        last_render_time_on_screen <= 0.f || reference_render_time <= 0.f)
        return EntityVisibility::Unknown;
    const bool on_screen_now = std::fabs(last_render_time - reference_render_time) <= tolerance &&
        std::fabs(last_render_time_on_screen - reference_render_time) <= tolerance;
    return on_screen_now ? EntityVisibility::Visible : EntityVisibility::Invisible;
}

struct Entity {
    EntityKind kind{EntityKind::Player};
    std::uint64_t actor{}; // UObject address, used by the debug class table/selection
    std::string name;
    std::string class_name; // raw UClass name for debug display (bots)
    Vec3 feet{};
    Vec3 head{};
    float health{100.f};
    float max_health{100.f};
    float shield{};       // UHealthComponent::Armor (+0x1B0) current
    float max_shield{};   // UHealthComponent::Armor + 8 (+0x1B8) capacity
    float distance{};
    bool alive{true};
    bool dead{false};    // dead bot [corpse] or dead player [dead]
    bool knocked{false}; // knocked (DBNO/crabbed) player [knocked]
    EntityVisibility visibility{EntityVisibility::Unknown}; // players: on-screen render check
    bool local{false};
    std::array<float, 3> color{0.30f, 1.0f, 0.45f};
    // World-space skeleton (empty when unavailable). Edges index into bones.
    std::vector<Vec3> bones;
    std::vector<BoneEdge> skeleton_edges;
};

// Debug-only marker for every readable non-bot/non-player actor in range.
struct DebugActor {
    std::uint64_t actor{};
    std::string class_name;
    Vec3 position{};
    float distance{};
};

// Every resolved actor class in the current world, including non-spatial actors.
struct ActorClassInfo {
    std::string name;
    std::uint32_t count{};
    std::uint32_t spatial{};
};

// World actor matched against custom_items.json mappings.
struct LootActor {
    std::uint64_t actor{};
    Vec3 position{};
    float distance{};
    bool is_container{};            // container/salvage class with opened state
    bool opened{};                  // container has already been opened
    std::vector<int> match_indices; // indices into base::custom_items().items
};

struct Snapshot {
    bool valid{};
    std::uint32_t pid{};
    std::uint64_t module_base{};
    std::string status;
    Mat4 view_projection{};
    Vec3 local_position{};
    // Optional POV camera (ARC Raiders). Main recomputes view_projection for the
    // actual overlay aspect ratio before drawing; sample() keeps a 16:9 fallback.
    bool camera_from_pov{};
    Vec3 camera_location{};
    Vec3 camera_right{};
    Vec3 camera_up{};
    Vec3 camera_forward{};
    float camera_fov{};
    std::vector<Entity> entities;
    std::vector<DebugActor> debug_actors;
    std::vector<ActorClassInfo> actor_classes;
    std::vector<LootActor> loot_actors;
    double work_ms{};
};

// Implement one GameModule per target game. sample() must only read through
// DmaClient; the sampler thread calls it at the configured update rate.
class GameModule {
public:
    virtual ~GameModule() = default;
    virtual const char* name() const = 0;
    // Process name this module is built for; nullptr means any process name.
    virtual const char* process_name() const { return nullptr; }
    // Optional debug overlay: list readable non-bot actor classes within range.
    virtual void set_debug_classes(bool, float) {}
    // Optional loot ESP: refresh positions of actors matched against custom_items.json.
    virtual void set_loot_enabled(bool) {}
    virtual bool sample(const DmaClient& dma, Snapshot& out) = 0;
};

} // namespace base
