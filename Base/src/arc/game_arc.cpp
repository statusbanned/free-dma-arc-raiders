// C++20, Windows x64, BasePanel: ARC Raiders (PioneerGame.exe CL-1479628) live DMA module.
// Verified live against PID 13984, module base 0x140000000, image size 0x12AEC000.
// World discovery uses the live UEDumper-style GObjects array, not the removed .data GWorld.
#include "game_arc.h"
#include "arc_math.h"
#include "ArcNames.h"
#include "custom_items.h"
#include "Global.h"
#include "MemoryController.h"
#include "offsets.h"
#include "arc_dec8.h"
#include "decrypt.h"
#include "GameStructures.h"
#include "../esp_math.h"
#include "../diag_log.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <limits>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace base {
namespace {

using Clock = std::chrono::steady_clock;
using u64 = std::uint64_t;
using u32 = std::uint32_t;
using u8 = std::uint8_t;

constexpr u64 kMinUserPtr = 0x10000ull;
constexpr u64 kMaxUserPtr = 0x7FFFFFFFFFFFull;
constexpr double kUnitsToMeters = 0.01;

// Minimal 2D skeleton: neck, chest (upper torso), pelvis, shoulders, elbows,
// hands, knees and feet. BONE_HEAD is resolved only as the box/aim top anchor.
constexpr int kRequiredBones[] = {
    BONE_PELVIS, BONE_SPINE_03, BONE_NECK_01, BONE_HEAD,
    BONE_UPPERARM_L, BONE_LOWERARM_L, BONE_HAND_L,
    BONE_UPPERARM_R, BONE_LOWERARM_R, BONE_HAND_R,
    BONE_CALF_L, BONE_FOOT_L,
    BONE_CALF_R, BONE_FOOT_R,
};

constexpr std::pair<int, int> kSkeletonEdges[] = {
    {BONE_NECK_01, BONE_UPPERARM_L}, {BONE_NECK_01, BONE_UPPERARM_R},
    {BONE_NECK_01, BONE_SPINE_03}, {BONE_SPINE_03, BONE_PELVIS},
    {BONE_UPPERARM_L, BONE_LOWERARM_L}, {BONE_LOWERARM_L, BONE_HAND_L},
    {BONE_UPPERARM_R, BONE_LOWERARM_R}, {BONE_LOWERARM_R, BONE_HAND_R},
    {BONE_PELVIS, BONE_CALF_L}, {BONE_CALF_L, BONE_FOOT_L},
    {BONE_PELVIS, BONE_CALF_R}, {BONE_CALF_R, BONE_FOOT_R},
};

const std::vector<int>& required_bones() {
    static const std::vector<int> bones(std::begin(kRequiredBones), std::end(kRequiredBones));
    return bones;
}

bool valid_heap(u64 p) { return p >= kMinUserPtr && p < kMaxUserPtr; }

bool matches_are_container(const std::vector<int>& matches) {
    const auto& cfg = custom_items();
    for (int idx : matches) {
        if (cfg.item_is_container(idx)) return true;
    }
    return false;
}

bool is_coherent_world_location(const FVector& loc) {
    if (!std::isfinite(loc.X) || !std::isfinite(loc.Y) || !std::isfinite(loc.Z)) return false;
    const double ax = std::fabs(loc.X), ay = std::fabs(loc.Y), az = std::fabs(loc.Z);
    const double maxv = (std::max)({ax, ay, az});
    if (maxv > 5000.0) {
        int large = 0;
        if (ax > 1000.0) ++large;
        if (ay > 1000.0) ++large;
        if (az > 1000.0) ++large;
        if (large < 2) return false;
    }
    // Real Practice Range positions can have one axis near zero
    // (e.g. camera (197715, -383, 150794)); only reject 0/0/garbage vectors.
    if (maxv > 1.0e6) return false;
    return true;
}

bool is_plausible_world_location(const FVector& loc) {
    if (!is_coherent_world_location(loc)) return false;
    if (std::fabs(loc.X) > 1.0e8 || std::fabs(loc.Y) > 1.0e8 || std::fabs(loc.Z) > 1.0e7)
        return false;
    int axes = 0;
    if (std::fabs(loc.X) > 50.0) ++axes;
    if (std::fabs(loc.Y) > 50.0) ++axes;
    if (std::fabs(loc.Z) > 50.0) ++axes;
    return axes >= 2;
}

bool quat_usable(const FQuat& q) {
    const double n = q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w;
    return std::isfinite(n) && n > 0.80 && n < 1.25;
}

bool scale_usable(const FVector& s) {
    return std::isfinite(s.X) && s.X > 0.75 && s.X < 1.35 &&
        std::isfinite(s.Y) && s.Y > 0.75 && s.Y < 1.35 &&
        std::isfinite(s.Z) && s.Z > 0.75 && s.Z < 1.35;
}

bool transform_usable(const FTransform& t) {
    return quat_usable(t.Rotation) && scale_usable(t.Scale) &&
        is_plausible_world_location(t.Translation);
}

Vec3 to_base_vec3(const FVector& v) {
    return {static_cast<float>(v.X), static_cast<float>(v.Y), static_cast<float>(v.Z)};
}

double bot_half_height(int type_index) {
    switch (type_index) {
    case 0: return 30.0;   // Wasp
    case 1: return 45.0;   // Hornet
    case 2: return 20.0;   // Tick
    case 3: return 90.0;   // Turret
    case 4: return 120.0;  // Bastion
    case 5: return 80.0;   // Rocketeer
    case 6: return 45.0;   // Fireball
    case 7: return 35.0;   // Pop
    case 8: return 45.0;   // Leaper
    case 9: return 60.0;   // Spotter
    case 10: return 140.0; // Bombardier
    case 11: return 35.0;  // Surveyor
    case 12: return 30.0;  // Snitch
    case 13: return 45.0;  // Shredder
    case 14: return 200.0; // The Queen
    case 15: return 90.0;  // Sentinel
    case 16: return 180.0; // Matriarch
    case 17: return 45.0;  // Firefly (EliteDrone_Flamethrower)
    case 18: return 80.0;  // Laser Rocketeer (HeavyDrone_Laser)
    case 19: return 25.0;  // Rollbot Boom
    case 20: return 80.0;  // Turbine (C_Monolith_C)
    default: return 60.0;
    }
}

std::string fallback_bot_name(const std::string& cls) {
    std::string name = cls;
    if (name.rfind("C_", 0) == 0) name.erase(0, 2);
    if (name.size() > 2 && name.compare(name.size() - 2, 2, "_C") == 0)
        name.erase(name.size() - 2);
    return name.empty() ? cls : name;
}

bool is_player_character_class(const std::string& cls) {
    if (cls.empty()) return false;
    if (cls.find("BP_PioneerCharacter") != std::string::npos) return true;
    if (cls.find("PioneerCharacter_C") != std::string::npos) return true;
    if (cls.find("PioneerPlayerCharacter") != std::string::npos) return true;
    if (cls == "PioneerCharacterBase") return true;
    return false;
}

// ---------------------------------------------------------------------------
// Matrix helpers for bone-space local transforms -> world positions.
// Row-vector convention: p' = p * M, translation in row 3 (same as esp_math).

struct FMatrix4 {
    double m[4][4]{};
};

FMatrix4 transform_to_matrix(const FTransform& t) {
    FMatrix4 M{};
    const double sx = t.Scale.X, sy = t.Scale.Y, sz = t.Scale.Z;
    const double x = t.Rotation.x, y = t.Rotation.y, z = t.Rotation.z, w = t.Rotation.w;
    const double x2 = x + x, y2 = y + y, z2 = z + z;
    const double xx = x * x2, yy = y * y2, zz = z * z2;
    const double xy = x * y2, xz = x * z2, yz = y * z2;
    const double wx = w * x2, wy = w * y2, wz = w * z2;
    M.m[0][0] = (1.0 - (yy + zz)) * sx;
    M.m[0][1] = (xy + wz) * sx;
    M.m[0][2] = (xz - wy) * sx;
    M.m[1][0] = (xy - wz) * sy;
    M.m[1][1] = (1.0 - (xx + zz)) * sy;
    M.m[1][2] = (yz + wx) * sy;
    M.m[2][0] = (xz + wy) * sz;
    M.m[2][1] = (yz - wx) * sz;
    M.m[2][2] = (1.0 - (xx + yy)) * sz;
    M.m[3][0] = t.Translation.X;
    M.m[3][1] = t.Translation.Y;
    M.m[3][2] = t.Translation.Z;
    M.m[3][3] = 1.0;
    return M;
}

FMatrix4 multiply_matrix(const FMatrix4& A, const FMatrix4& B) {
    FMatrix4 R{};
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            R.m[i][j] = A.m[i][0] * B.m[0][j] + A.m[i][1] * B.m[1][j] +
                A.m[i][2] * B.m[2][j] + A.m[i][3] * B.m[3][j];
    return R;
}

FVector matrix_translation(const FMatrix4& M) {
    return {M.m[3][0], M.m[3][1], M.m[3][2]};
}

struct BoneHierarchyCache {
    std::vector<std::int32_t> parents;
    std::vector<int> order; // required bones and their ancestors, parent-first
    int read_count{};
    u64 transform_data{};
    std::uint32_t transform_count{};
    Clock::time_point at{};
};
std::unordered_map<u64, BoneHierarchyCache> g_bone_hierarchy_cache;
std::mutex g_bone_mutex;

int hierarchy_ttl_seconds(u64 mesh) {
    return 30 + static_cast<int>((mesh >> 4) % 30);
}

BoneHierarchyCache build_bone_hierarchy(u64 mesh) {
    BoneHierarchyCache cache;
    if (!valid_heap(mesh)) return cache;
    u64 skel_mesh = 0;
    if (!arc_live::read_u64(mesh + Offsets::USkeletalMeshComponent::SkeletalMesh, skel_mesh))
        return {};
    if (!valid_heap(skel_mesh)) return {};
    u64 skeleton = 0;
    if (!arc_live::read_u64(skel_mesh + Offsets::USkeletalMesh::Skeleton, skeleton) ||
        !valid_heap(skeleton)) return {};
    u64 ref_data = 0;
    std::uint32_t ref_count = 0;
    if (!arc_live::read_u64(skeleton + Offsets::USkeleton::RefBoneInfo, ref_data) ||
        !arc_live::read_u32(skeleton + Offsets::USkeleton::RefBoneInfo + 8, ref_count))
        return {};
    if (!valid_heap(ref_data) || ref_count < 8 || ref_count > 400) return {};
    std::vector<std::uint8_t> raw(static_cast<std::size_t>(ref_count) * Offsets::FMeshBoneInfo::Stride);
    if (!mem.Read(ref_data, raw.data(), raw.size())) return {};
    cache.parents.resize(ref_count, -1);
    int sane = 0;
    for (std::uint32_t i = 0; i < ref_count; ++i) {
        std::int32_t p = -1;
        std::memcpy(&p, raw.data() + static_cast<std::size_t>(i) * Offsets::FMeshBoneInfo::Stride +
            Offsets::FMeshBoneInfo::ParentIndex, sizeof(p));
        // FMeshBoneInfo::ParentIndex is positive index or -1 (live data uses 0xFFFFFFFF).
        if (p == -1 || (p >= 0 && p < static_cast<std::int32_t>(ref_count) &&
            p != static_cast<std::int32_t>(i))) {
            cache.parents[i] = p;
            ++sane;
        }
    }
    if (sane < static_cast<int>(ref_count) * 3 / 4) return {};
    // Resolve only the bones needed by the drawn skeleton; off-screen meshes
    // keep their cached pose and this work stays proportional to the skeleton.
    std::vector<u8> state(ref_count, 0);
    std::function<void(int)> visit = [&](int index) {
        if (index < 0 || index >= static_cast<int>(ref_count) || state[index]) return;
        state[index] = 1;
        const std::int32_t parent = cache.parents[static_cast<std::size_t>(index)];
        if (parent >= 0 && parent < static_cast<int>(ref_count) && parent != index)
            visit(parent);
        cache.order.push_back(index);
    };
    for (int bi : required_bones()) visit(bi);
    if (cache.order.empty()) return {};
    cache.read_count = 1 + *std::max_element(cache.order.begin(), cache.order.end());
    // The TArray header (Data, Num, Max) is stable for a component's lifetime;
    // caching it lets each pose refresh do a single DMA read of the transforms.
    std::uint8_t array_header[16]{};
    if (mem.Read(mesh + Offsets::USkeletalMeshComponent::CachedBoneSpaceTransforms,
        array_header, sizeof(array_header))) {
        u64 data = 0;
        std::uint32_t count = 0;
        std::memcpy(&data, array_header, sizeof(data));
        std::memcpy(&count, array_header + 8, sizeof(count));
        if (valid_heap(data) && count >= static_cast<std::uint32_t>(cache.read_count) && count <= 256) {
            cache.transform_data = data;
            cache.transform_count = count;
        }
    }
    if (!cache.transform_data) return {};
    cache.at = Clock::now();
    return cache;
}

const BoneHierarchyCache* get_bone_hierarchy(u64 mesh) {
    if (!valid_heap(mesh)) return nullptr;
    const auto now = Clock::now();
    const auto ttl = std::chrono::seconds(hierarchy_ttl_seconds(mesh));
    {
        std::lock_guard<std::mutex> lock(g_bone_mutex);
        auto cache_it = g_bone_hierarchy_cache.find(mesh);
        if (cache_it != g_bone_hierarchy_cache.end() &&
            now - cache_it->second.at < ttl &&
            !cache_it->second.parents.empty() && cache_it->second.transform_data) {
            return &cache_it->second;
        }
    }
    BoneHierarchyCache cache = build_bone_hierarchy(mesh);
    if (cache.parents.empty() || !cache.transform_data) return nullptr;
    std::lock_guard<std::mutex> lock(g_bone_mutex);
    auto [it, inserted] = g_bone_hierarchy_cache.insert_or_assign(mesh, std::move(cache));
    (void)inserted;
    return &it->second;
}

// Cached hierarchy lookup only (never touches DMA); used on the sampler path.
const BoneHierarchyCache* peek_bone_hierarchy(u64 mesh) {
    if (!valid_heap(mesh)) return nullptr;
    const auto now = Clock::now();
    const auto ttl = std::chrono::seconds(hierarchy_ttl_seconds(mesh));
    std::lock_guard<std::mutex> lock(g_bone_mutex);
    auto cache_it = g_bone_hierarchy_cache.find(mesh);
    if (cache_it != g_bone_hierarchy_cache.end() &&
        now - cache_it->second.at < ttl &&
        !cache_it->second.parents.empty() && cache_it->second.transform_data) {
        return &cache_it->second;
    }
    return nullptr;
}

void erase_bone_hierarchy(u64 mesh) {
    std::lock_guard<std::mutex> lock(g_bone_mutex);
    g_bone_hierarchy_cache.erase(mesh);
}

bool compute_bone_world_positions(const FTransform& mesh_ctw,
    const BoneHierarchyCache& hierarchy, const std::vector<FTransform>& locals,
    std::unordered_map<int, FVector>& out) {
    out.clear();
    if (locals.empty() || hierarchy.parents.size() < locals.size() || hierarchy.order.empty())
        return false;
    const int n = static_cast<int>(locals.size());
    const FMatrix4 mesh_m = transform_to_matrix(mesh_ctw);
    const FVector anchor = mesh_ctw.Translation;
    std::vector<FMatrix4> comp(static_cast<std::size_t>(n));
    std::vector<u8> resolved(static_cast<std::size_t>(n), 0);
    for (int bi : hierarchy.order) {
        if (bi < 0 || bi >= n) continue;
        const FMatrix4 local_m = transform_to_matrix(locals[static_cast<std::size_t>(bi)]);
        const std::int32_t p = hierarchy.parents[static_cast<std::size_t>(bi)];
        if (p >= 0 && p < n && p != bi && resolved[static_cast<std::size_t>(p)])
            comp[bi] = multiply_matrix(local_m, comp[static_cast<std::size_t>(p)]);
        else
            comp[bi] = local_m;
        resolved[bi] = 1;
    }
    for (int bi : required_bones()) {
        if (bi < 0 || bi >= n || !resolved[bi]) continue;
        const FMatrix4 world_m = multiply_matrix(comp[static_cast<std::size_t>(bi)], mesh_m);
        const FVector w = matrix_translation(world_m);
        if (!is_plausible_world_location(w)) continue;
        const double dx = w.X - anchor.X, dy = w.Y - anchor.Y, dz = w.Z - anchor.Z;
        if (std::sqrt(dx * dx + dy * dy + dz * dz) > 400.0) continue;
        out[bi] = w;
    }
    return out.size() >= 2;
}

// True when the point can fall inside the drawn view for any overlay aspect up
// to 21:9 (the horizontal FOV is fixed, NDC X scales with aspect). Used only to
// decide whether a player's pose needs a fresh bone read this sample.
bool point_in_view_cone(const Snapshot& view, const FVector& position) {
    if (!view.camera_from_pov) return true;
    const double dx = position.X - view.camera_location.x;
    const double dy = position.Y - view.camera_location.y;
    const double dz = position.Z - view.camera_location.z;
    const double depth = dx * view.camera_forward.x + dy * view.camera_forward.y +
        dz * view.camera_forward.z;
    if (!(depth > 1.0)) return false;
    const double tan_half = std::tan(static_cast<double>(view.camera_fov) * 3.14159265358979323846 / 360.0);
    if (!(tan_half > 1e-5)) return true;
    const double x = dx * view.camera_right.x + dy * view.camera_right.y + dz * view.camera_right.z;
    const double y = dx * view.camera_up.x + dy * view.camera_up.y + dz * view.camera_up.z;
    constexpr double kMargin = 1.3;
    constexpr double kMaxAspect = 21.0 / 9.0;
    return std::fabs(x) <= depth * tan_half * kMaxAspect * kMargin &&
        std::fabs(y) <= depth * tan_half * kMargin;
}

bool slide_actor_bones(u64 mesh, const FTransform& mesh_ctw,
    std::unordered_map<int, FVector>& bones, u64& bones_mesh, FVector& bones_origin) {
    const FVector& actor_pos = mesh_ctw.Translation;
    if (bones_mesh != mesh) {
        bones.clear();
        bones_mesh = mesh;
        bones_origin = actor_pos;
    }
    if (bones.size() < 2) return false;
    // Off-screen players and failed pose reads reuse the last valid pose and
    // slide it by the mesh translation delta since the pose was computed. The
    // origin must be the mesh translation used for compute_bone_world_positions
    // (not BONE_PELVIS): using a bone position as anchor shifted the whole
    // skeleton by the pelvis offset on every slide and made it jump vertically
    // when fresh poses and slid poses alternated.
    const double dx = actor_pos.X - bones_origin.X;
    const double dy = actor_pos.Y - bones_origin.Y;
    const double dz = actor_pos.Z - bones_origin.Z;
    if (std::fabs(dx) > 0.25 || std::fabs(dy) > 0.25 || std::fabs(dz) > 0.25) {
        for (auto& kv : bones) {
            kv.second.X += dx;
            kv.second.Y += dy;
            kv.second.Z += dz;
        }
    }
    bones_origin = actor_pos;
    return true;
}

void fill_skeleton_entity(Entity& entity, const std::unordered_map<int, FVector>& bones) {
    entity.bones.clear();
    entity.skeleton_edges.clear();
    std::unordered_map<int, int> compact;
    for (int bi : required_bones()) {
        const auto it = bones.find(bi);
        if (it == bones.end()) continue;
        const FVector& p = it->second;
        if (!std::isfinite(p.X) || !std::isfinite(p.Y) || !std::isfinite(p.Z)) continue;
        compact[bi] = static_cast<int>(entity.bones.size());
        entity.bones.push_back(to_base_vec3(p));
    }
    for (const auto& edge : kSkeletonEdges) {
        const auto a = compact.find(edge.first);
        const auto b = compact.find(edge.second);
        if (a == compact.end() || b == compact.end()) continue;
        entity.skeleton_edges.push_back({
            static_cast<std::uint16_t>(a->second),
            static_cast<std::uint16_t>(b->second)});
    }
}

// ---------------------------------------------------------------------------
// World / actor enumeration (live CL-1479628).

bool world_has_level_actors(u64 world) {
    if (!arc_live::is_user_pointer(world)) return false;
    u64 vt = 0;
    if (!arc_live::read_u64(world, vt) || vt != ArcLive::WorldVtable) return false;
    u64 lc_data = 0;
    std::uint32_t lc_count = 0;
    if (!arc_live::read_u64(world + Offsets::UWorld::LevelCollections, lc_data) ||
        !arc_live::read_u32(world + Offsets::UWorld::LevelCollections + 8, lc_count))
        return false;
    if (!valid_heap(lc_data) || lc_count == 0 || lc_count > 32) return false;
    u64 level = 0;
    if (!arc_live::read_u64(lc_data + Offsets::LevelCollection::PersistentLevel, level) ||
        !valid_heap(level))
        return false;
    u64 actor_data = 0;
    std::uint32_t actor_count = 0;
    if (!arc_live::read_u64(level + Offsets::ULevel::Actors, actor_data) ||
        !arc_live::read_u32(level + Offsets::ULevel::ActorCount, actor_count))
        return false;
    return valid_heap(actor_data) && actor_count > 0 && actor_count <= 20000;
}

inline u64 bswap64_local(u64 x) {
    return ((x & 0x00000000000000FFULL) << 56) | ((x & 0x000000000000FF00ULL) << 40) |
        ((x & 0x0000000000FF0000ULL) << 24) | ((x & 0x00000000FF000000ULL) << 8) |
        ((x & 0x000000FF00000000ULL) >> 8) | ((x & 0x0000FF0000000000ULL) >> 24) |
        ((x & 0x00FF000000000000ULL) >> 40) | ((x & 0xFF00000000000000ULL) >> 56);
}
inline u32 bswap32_local(u32 x) {
    return ((x & 0x000000FFu) << 24) | ((x & 0x0000FF00u) << 8) |
        ((x & 0x00FF0000u) >> 8) | ((x & 0xFF000000u) >> 24);
}

// Full structural validation of a GObjects header candidate.
bool validate_gobjects_candidate(u64 addr, u32 count, u64 objects) {
    if (!valid_heap(addr) || (addr & 7)) return false;
    if (!valid_heap(objects) || (objects & 7)) return false;
    if (count < 1000u || count > ArcLive::kGObjectsMaxElements) return false;
    const u32 chunks_count = (count + ArcLive::kGObjectsItemsPerChunk - 1) /
        ArcLive::kGObjectsItemsPerChunk;
    if (chunks_count == 0 || chunks_count > ArcLive::kGObjectsMaxChunks) return false;
    u64 chunks[ArcLive::kGObjectsMaxChunks]{};
    if (!mem.Read(objects, chunks, static_cast<std::size_t>(chunks_count) * sizeof(u64))) return false;
    for (u32 i = 0; i < chunks_count; ++i) {
        if (!valid_heap(chunks[i]) || (chunks[i] & 7)) return false;
        u64 head = 0;
        if (!mem.Read(chunks[i], &head, sizeof(head))) return false;
    }
    return true;
}

// Fallback resolver: the game re-randomizes the GObjects decrypt inputs and
// selects a different handler variant on every launch, so the static formula in
// decrypt.cpp is only valid for some sessions. The GObjects header sits at a
// fixed +0x1D30 offset inside a 64 KiB low-address allocation (observed:
// 0x4C7C1D30, 0x4BD41D30, 0x4BBB1D30). That allocation is not always listed in
// the VAD map, so probe every 64 KiB page in the low 32-bit address space with
// scatter reads instead of relying on VAD enumeration.
bool find_gobjects_by_scan(const DmaClient& dma, u64& out_addr) {
    out_addr = 0;
    struct Probe { u64 addr{}; alignas(8) std::uint8_t data[0x38]{}; };
    auto probe_range = [&](u64 begin, u64 end) -> bool {
        constexpr unsigned kBatch = 4096;
        std::vector<Probe> probes(kBatch);
        std::vector<DmaRequest> reqs(kBatch);
        for (u64 start = begin; start < end;) {
            unsigned n = 0;
            while (n < kBatch && start < end) {
                const u64 addr = start + ArcLive::kGObjectsRegionOffset;
                probes[n].addr = addr;
                std::memset(probes[n].data, 0, sizeof(probes[n].data));
                reqs[n].address = addr;
                reqs[n].data = probes[n].data;
                reqs[n].size = sizeof(probes[n].data);
                reqs[n].bytesRead = 0;
                ++n;
                start += 0x10000ULL;
            }
            dma.ReadRawBatch(reqs.data(), n, false);
            for (unsigned i = 0; i < n; ++i) {
                if (reqs[i].bytesRead != sizeof(probes[i].data)) continue;
                u64 raw_objects = 0;
                u32 raw_count = 0;
                std::memcpy(&raw_count, probes[i].data + 0x14, sizeof(raw_count));
                std::memcpy(&raw_objects, probes[i].data + 0x20, sizeof(raw_objects));
                const u64 objects = bswap64_local(raw_objects ^ ArcLive::kGObjectsObjectsXor);
                const u32 count = bswap32_local(raw_count ^ ArcLive::kGObjectsCountXor);
                if (!valid_heap(objects) || (objects & 7)) continue;
                if (count < 1000u || count > ArcLive::kGObjectsMaxElements) continue;
                if (!validate_gobjects_candidate(probes[i].addr, count, objects)) continue;
                out_addr = probes[i].addr;
                diag::info("ARC: GObjects resolved via page scan addr=0x%llX count=%u objects=0x%llX",
                    static_cast<unsigned long long>(out_addr), count,
                    static_cast<unsigned long long>(objects));
                return true;
            }
        }
        return false;
    };
    // The observed allocation arena is ~0x4B000000-0x4C800000; scan it first.
    if (probe_range(0x40000000ULL, 0x60000000ULL)) return true;
    if (probe_range(0x00010000ULL, 0x40000000ULL)) return true;
    if (probe_range(0x60000000ULL, 0x100000000ULL)) return true;
    return false;
}

bool discover_world(const DmaClient& dma, u64& out_world, std::string& reason,
    Clock::time_point& last_gobjects_scan) {
    out_world = 0;
    u64 objects_chunks = 0;
    std::uint32_t num_elements = 0;
    if (!arc_live::read_gobjects_info(objects_chunks, num_elements)) {
        const auto now = Clock::now();
        if (last_gobjects_scan == Clock::time_point{} ||
            now - last_gobjects_scan >= std::chrono::seconds(2)) {
            last_gobjects_scan = now;
            arc_live::forget_gobjects_address();
            u64 scanned = 0;
            if (find_gobjects_by_scan(dma, scanned) && scanned) {
                arc_live::adopt_gobjects_address(scanned);
                if (!arc_live::read_gobjects_info(objects_chunks, num_elements)) {
                    arc_live::forget_gobjects_address();
                    objects_chunks = 0;
                    num_elements = 0;
                }
            }
        }
        if (!objects_chunks) {
            reason = "GObjects unavailable";
            return false;
        }
    }
    const std::uint32_t chunks_count =
        (num_elements + ArcLive::kGObjectsItemsPerChunk - 1) / ArcLive::kGObjectsItemsPerChunk;
    if (chunks_count == 0 || chunks_count > ArcLive::kGObjectsMaxChunks) {
        reason = "GObjects chunk count invalid";
        return false;
    }
    std::vector<u64> chunks(chunks_count, 0);
    for (std::uint32_t i = 0; i < chunks_count; ++i) {
        if (!arc_live::read_u64(objects_chunks + static_cast<u64>(i) * 8, chunks[i]))
            chunks[i] = 0;
    }
    // Dynamic UWorlds are allocated late; scan the highest object indices first.
    for (int ci = static_cast<int>(chunks_count) - 1; ci >= 0; --ci) {
        const u64 chunk = chunks[static_cast<std::size_t>(ci)];
        if (!valid_heap(chunk)) continue;
        const std::uint32_t first_index = static_cast<std::uint32_t>(ci) *
            ArcLive::kGObjectsItemsPerChunk;
        std::uint32_t item_count = num_elements > first_index
            ? (std::min)(ArcLive::kGObjectsItemsPerChunk, num_elements - first_index) : 0;
        if (!item_count) continue;
        const std::size_t raw_size = static_cast<std::size_t>(item_count) *
            ArcLive::kGObjectsItemStride;
        std::vector<std::uint8_t> raw(raw_size);
        bool raw_ok = true;
        for (std::size_t pos = 0; pos < raw_size; pos += 0x10000) {
            const std::size_t n = (std::min)(static_cast<std::size_t>(0x10000), raw_size - pos);
            if (!mem.Read(chunk + pos, raw.data() + pos, n)) { raw_ok = false; break; }
        }
        if (!raw_ok) continue;
        for (int hi = static_cast<int>(item_count); hi > 0;) {
            const int lo = (std::max)(0, hi - 4096);
            std::vector<u64> candidates;
            candidates.reserve(static_cast<std::size_t>(hi - lo));
            for (int i = hi - 1; i >= lo; --i) {
                u64 obj = 0;
                std::memcpy(&obj, raw.data() + static_cast<std::size_t>(i) *
                    ArcLive::kGObjectsItemStride + ArcLive::kGObjectsObjectPointerOffset, sizeof(obj));
                if (valid_heap(obj)) candidates.push_back(obj);
            }
            if (!candidates.empty()) {
                std::vector<u64> vtables(candidates.size(), 0);
                std::vector<DmaRequest> requests(candidates.size());
                for (std::size_t i = 0; i < candidates.size(); ++i) {
                    requests[i].address = candidates[i];
                    requests[i].data = &vtables[i];
                    requests[i].size = sizeof(u64);
                    requests[i].bytesRead = 0;
                }
                dma.ReadBatch(requests.data(), static_cast<unsigned>(requests.size()), false);
                for (std::size_t i = 0; i < candidates.size(); ++i) {
                    if (requests[i].bytesRead != sizeof(u64)) continue;
                    if (vtables[i] != ArcLive::WorldVtable) continue;
                    if (world_has_level_actors(candidates[i])) {
                        out_world = candidates[i];
                        return true;
                    }
                }
            }
            hi = lo;
        }
    }
    reason = "world object not found in GObjects";
    return false;
}

// Enumerates the world's ULevel list and selects tracked levels: all persistent
// levels plus compact streaming/gameplay levels (Practice Range gameplay level has
// 129 actors; match geometry/foliage levels have thousands and are skipped).
// ActorCount of every candidate level is read in one scatter batch instead of
// hundreds of serial DMA reads.
bool enumerate_tracked_levels(const DmaClient& dma, u64 world, std::vector<u64>& tracked) {
    tracked.clear();
    u64 lc_data = 0;
    std::uint32_t lc_count = 0;
    if (!arc_live::read_u64(world + Offsets::UWorld::LevelCollections, lc_data) ||
        !arc_live::read_u32(world + Offsets::UWorld::LevelCollections + 8, lc_count))
        return false;
    if (!valid_heap(lc_data) || lc_count == 0 || lc_count > 32) return false;
    std::vector<u64> persistent;
    std::vector<u64> candidates;
    auto add_unique = [](std::vector<u64>& list, u64 value) {
        if (!valid_heap(value)) return;
        if (std::find(list.begin(), list.end(), value) == list.end()) list.push_back(value);
    };
    for (std::uint32_t ci = 0; ci < lc_count; ++ci) {
        const u64 coll = lc_data + static_cast<u64>(ci) * Offsets::LevelCollection::StructStride;
        u64 pl = 0;
        if (arc_live::read_u64(coll + Offsets::LevelCollection::PersistentLevel, pl)) {
            add_unique(persistent, pl);
            add_unique(candidates, pl);
        }
        u64 lv_data = 0;
        std::uint32_t lv_count = 0;
        if (!arc_live::read_u64(coll + Offsets::LevelCollection::Levels, lv_data) ||
            !arc_live::read_u32(coll + Offsets::LevelCollection::LevelsCount, lv_count) ||
            !valid_heap(lv_data) || lv_count == 0 || lv_count > 256)
            continue;
        std::vector<std::uint8_t> raw(static_cast<std::size_t>(lv_count) * Offsets::LevelCollection::LevelStride, 0);
        if (!mem.Read(lv_data, raw.data(), raw.size())) continue;
        for (std::uint32_t li = 0; li < lv_count; ++li) {
            u64 lvl = 0;
            std::memcpy(&lvl, raw.data() + static_cast<std::size_t>(li) * Offsets::LevelCollection::LevelStride, sizeof(lvl));
            add_unique(candidates, lvl);
        }
    }
    if (candidates.empty()) return false;
    std::vector<std::uint32_t> counts(candidates.size(), 0);
    std::vector<DmaRequest> reqs(candidates.size());
    for (std::size_t i = 0; i < candidates.size(); ++i) {
        reqs[i].address = candidates[i] + Offsets::ULevel::ActorCount;
        reqs[i].data = &counts[i];
        reqs[i].size = sizeof(std::uint32_t);
        reqs[i].bytesRead = 0;
    }
    dma.ReadBatch(reqs.data(), static_cast<unsigned>(reqs.size()), false);
    for (std::size_t i = 0; i < candidates.size(); ++i) {
        if (reqs[i].bytesRead != sizeof(std::uint32_t)) continue;
        const u64 lvl = candidates[i];
        const std::uint32_t count = counts[i];
        const bool is_persistent = std::find(persistent.begin(), persistent.end(), lvl) != persistent.end();
        if (is_persistent ||
            (count >= ArcLive::kMinStreamingLevelActors && count <= ArcLive::kMaxStreamingLevelActors))
            tracked.push_back(lvl);
    }
    return !tracked.empty();
}

// Reads actors of all tracked levels in two scatter batches: level actor headers
// (Data, Count) and then every actor array (the batch plan merges ranges).
bool read_actor_list(const DmaClient& dma, u64 world, std::vector<u64>& actors,
    std::vector<u64>& tracked, u64& tracked_world, Clock::time_point& tracked_at,
    Clock::time_point now) {
    actors.clear();
    if (tracked.empty() || tracked_world != world ||
        now - tracked_at >= std::chrono::seconds(4)) {
        if (enumerate_tracked_levels(dma, world, tracked)) {
            tracked_world = world;
            tracked_at = now;
        }
    }
    if (tracked.empty()) return false;
    struct LevelHeader { u64 data{}; std::uint32_t count{}; std::uint32_t pad{}; };
    std::vector<LevelHeader> headers(tracked.size());
    std::vector<DmaRequest> hreqs(tracked.size());
    for (std::size_t i = 0; i < tracked.size(); ++i) {
        hreqs[i].address = tracked[i] + Offsets::ULevel::Actors;
        hreqs[i].data = &headers[i];
        hreqs[i].size = sizeof(LevelHeader);
        hreqs[i].bytesRead = 0;
    }
    dma.ReadBatch(hreqs.data(), static_cast<unsigned>(hreqs.size()), false);
    struct Part { u64 data{}; std::uint32_t count{}; std::size_t offset{}; };
    std::vector<Part> parts;
    std::size_t total = 0;
    for (std::size_t i = 0; i < tracked.size(); ++i) {
        if (hreqs[i].bytesRead != sizeof(LevelHeader)) continue;
        if (!valid_heap(headers[i].data) || headers[i].count == 0 || headers[i].count > 20000) continue;
        Part part;
        part.data = headers[i].data;
        part.count = headers[i].count;
        part.offset = total;
        parts.push_back(part);
        total += headers[i].count;
    }
    if (parts.empty() || total > 200000) return false;
    std::vector<u64> raw(total, 0);
    std::vector<DmaRequest> reqs;
    reqs.reserve(parts.size() + 4);
    for (const Part& part : parts) {
        const std::size_t bytes = static_cast<std::size_t>(part.count) * sizeof(u64);
        auto* base = reinterpret_cast<std::uint8_t*>(raw.data() + part.offset);
        for (std::size_t pos = 0; pos < bytes; pos += 0x10000) {
            const std::size_t n = (std::min)(static_cast<std::size_t>(0x10000), bytes - pos);
            DmaRequest r{};
            r.address = part.data + pos;
            r.data = base + pos;
            r.size = static_cast<std::uint32_t>(n);
            r.bytesRead = 0;
            reqs.push_back(r);
        }
    }
    dma.ReadBatch(reqs.data(), static_cast<unsigned>(reqs.size()), false);
    std::unordered_set<u64> seen;
    actors.reserve(total);
    for (const Part& part : parts) {
        for (std::uint32_t i = 0; i < part.count; ++i) {
            const u64 a = raw[part.offset + i];
            if (valid_heap(a) && seen.insert(a).second) actors.push_back(a);
        }
    }
    return !actors.empty();
}

// Debug-only overlay/list noise filter: map geometry and engine helper actors would
// otherwise flood the 256-entry debug list (2399 StaticMeshActor alone in Practice Range).
bool is_debug_noise_class(const std::string& cls) {
    static const char* const kExact[] = {
        "StaticMeshActor", "DecalActor", "SplineDistributionActor", "BlockingVolume",
        "LevelBoundsWall", "BoxReflectionCapture", "DDGIVolume", "PostProcessVolume",
        "AudioVolume", "TextRenderActor", "SpotLight", "PointLight", "SkyLight",
        "DirectionalLight", "RectLight", "ExponentialHeightFog", "Landscape",
        "InstancedFoliageActor", "RuntimeVirtualTextureVolume", "PlayableSpaceVolume",
        "NiagaraActor", "LevelInstance", "DefaultPhysicsVolume", "MergedScatterActor",
        "PioneerPointOfInterestVolume", "PlayableAreaLimiter",
        "EmbarkPostProcessLensFlareConfigLoaderActor"
    };
    for (const char* name : kExact)
        if (cls == name) return true;
    static const char* const kPrefixes[] = {
        "BP_Decal_", "BP_Cmr_", "BP_South_", "BP_Gvt_", "BP_Base_Rock_", "BP_LightGeo_",
        "BP_OccluderPlane_", "BP_EdgeTrimDecal_", "BP_Building_", "BP_BC_Building_", "Base_Cactus_"
    };
    for (const char* prefix : kPrefixes)
        if (cls.rfind(prefix, 0) == 0) return true;
    return false;
}

bool read_camera_pov(u64 camera_manager, FVector& loc, FRotator& rot, float& fov) {
    if (!valid_heap(camera_manager)) return false;
    // POV Location (+0x500), Rotation (+0x528), FOV (+0x550): one 88-byte DMA read.
    std::uint8_t raw[0x58]{};
    if (!mem.Read(camera_manager + Offsets::APlayerCameraManager::POVLocation, raw, sizeof(raw)))
        return false;
    FVector l{};
    FRotator r{};
    float f = 0.f;
    std::memcpy(&l, raw, sizeof(l));
    std::memcpy(&r, raw + (Offsets::APlayerCameraManager::POVRotation -
        Offsets::APlayerCameraManager::POVLocation), sizeof(r));
    std::memcpy(&f, raw + (Offsets::APlayerCameraManager::POVFOV -
        Offsets::APlayerCameraManager::POVLocation), sizeof(f));
    if (!is_plausible_world_location(l)) return false;
    if (!std::isfinite(r.Pitch) || !std::isfinite(r.Yaw) || !std::isfinite(r.Roll)) return false;
    if (std::fabs(r.Pitch) > 360.0 || std::fabs(r.Yaw) > 360.0 || std::fabs(r.Roll) > 360.0)
        return false;
    if (!(f >= 15.f && f <= 125.f)) f = 80.f;
    loc = l;
    rot = r;
    fov = f;
    return true;
}

bool read_mesh_position(u64 mesh, FVector& out) {
    FTransform t{};
    if (!mem.Read(mesh + Offsets::USkeletalMeshComponent::ComponentToWorld, &t, sizeof(t)))
        return false;
    if (!transform_usable(t)) return false;
    out = t.Translation;
    return true;
}

} // namespace

class ArcGame final : public GameModule {
public:
    ArcGame() {
        prefetch_worker_ = std::jthread([this](std::stop_token stop) { run_prefetch(stop); });
    }
    ~ArcGame() override {
        if (prefetch_worker_.joinable()) {
            prefetch_worker_.request_stop();
            prefetch_cv_.notify_all();
            prefetch_worker_.join();
        }
    }
    const char* name() const override { return "ARC Raiders (PioneerGame.exe / UE5)"; }
    const char* process_name() const override { return ArcLive::kProcessName; }
    void set_debug_classes(bool enabled, float distance) override {
        debug_classes_enabled_.store(enabled, std::memory_order_relaxed);
        debug_classes_distance_.store(distance, std::memory_order_relaxed);
    }
    void set_loot_enabled(bool enabled) override {
        loot_enabled_.store(enabled, std::memory_order_relaxed);
    }

    bool sample(const DmaClient& dma, Snapshot& out) override {
        out = {};
        if (!dma.Connected()) {
            out.status = "DMA not connected";
            return false;
        }
        const DmaInfo info = dma.Info();
        out.pid = info.pid;
        if (!process_ready_ || info.pid != pid_ || info.base != base_ || info.size != size_) {
            pid_ = info.pid;
            base_ = info.base;
            size_ = info.size;
            process_ready_ = true;
            reset_session();
        }
        arc_dma::bind(&dma, base_, size_);
        out.module_base = base_;
        if (!base_) {
            out.status = "ARC: PioneerGame.exe base not found";
            return false;
        }
        if (size_ != ArcLive::kImageSize) {
            char status[160]{};
            std::snprintf(status, sizeof(status),
                "ARC: offsets need update (PioneerGame image 0x%llX)",
                static_cast<unsigned long long>(size_));
            out.status = status;
            return false;
        }
        const auto now = Clock::now();
        bool need_world = !world_;
        if (!need_world && now - world_validated_at_ >= std::chrono::seconds(15)) {
            if (world_has_level_actors(world_))
                world_validated_at_ = now;
            else
                need_world = true;
        }
        if (need_world) {
            u64 found = 0;
            std::string reason;
            if (!discover_world(dma, found, reason, last_gobjects_scan_)) {
                char status[200]{};
                std::snprintf(status, sizeof(status), "ARC: waiting for world (%s)",
                    reason.empty() ? "GObjects scan" : reason.c_str());
                out.status = status;
                return false;
            }
            world_validated_at_ = now;
            if (found != world_) {
                world_ = found;
                reset_world_session(now);
            }
        }
        refresh_actor_list(dma, now);
        resolve_actor_classes(now);

        u64 pc = local_pc_;
        u64 camera_manager = camera_manager_;
        if (!valid_heap(pc) || !valid_heap(camera_manager)) {
            for (u64 a : actor_list_) {
                const auto it = states_.find(a);
                if (it == states_.end() || it->second.cls.empty()) continue;
                const std::string& cls = it->second.cls;
                if (!valid_heap(pc) &&
                    (cls.find("PioneerPlayerController") != std::string::npos ||
                     cls.find("PlayerController_C") != std::string::npos)) {
                    pc = a;
                }
                if (!valid_heap(camera_manager) &&
                    cls.find("PlayerCameraManager") != std::string::npos) {
                    camera_manager = a;
                }
            }
            local_pc_ = pc;
            camera_manager_ = camera_manager;
        }
        if (pc != logged_pc_ || camera_manager != logged_cam_) {
            logged_pc_ = pc;
            logged_cam_ = camera_manager;
            if (valid_heap(pc) || valid_heap(camera_manager))
                diag::info("ARC local pc=0x%llX camera_manager=0x%llX",
                    static_cast<unsigned long long>(pc),
                    static_cast<unsigned long long>(camera_manager));
        }
        if (valid_heap(pc) && !valid_heap(local_pawn_)) {
            u64 pawn = 0;
            if (arc_live::read_u64(pc + Offsets::AController::Pawn, pawn) && valid_heap(pawn))
                local_pawn_ = pawn;
        }
        if (!valid_heap(camera_manager) && valid_heap(pc)) {
            u64 arr = 0;
            if (arc_live::read_u64(pc + 0x240, arr) && valid_heap(arr)) {
                for (u64 i = 0; i < 8; ++i) {
                    u64 cand = 0;
                    if (!arc_live::read_u64(arr + i * 8, cand) || !valid_heap(cand)) continue;
                    const std::string cls = arc_live::class_name(cand);
                    if (cls.find("PlayerCameraManager") != std::string::npos) {
                        camera_manager = cand;
                        camera_manager_ = cand;
                        break;
                    }
                }
            }
        }
        FVector cam_loc{};
        FRotator cam_rot{};
        float cam_fov = 80.f;
        if (!read_camera_pov(camera_manager, cam_loc, cam_rot, cam_fov)) {
            // Fallback: PlayerController ControlRotation + local pawn mesh origin.
            if (valid_heap(pc)) {
                FRotator r{};
                if (mem.Read(pc + Offsets::AController::ControlRotation, &r, sizeof(r)) &&
                    std::isfinite(r.Pitch) && std::isfinite(r.Yaw)) {
                    FVector base_pos{};
                    u64 mesh = 0;
                    if (valid_heap(local_pawn_) &&
                        arc_live::read_u64(local_pawn_ + Offsets::ACharacter::Mesh, mesh) &&
                        read_mesh_position(mesh, base_pos)) {
                        base_pos.Z += 160.0;
                        cam_loc = base_pos;
                        cam_rot = r;
                        cam_fov = 80.f;
                    }
                }
            }
        }
        if (!is_plausible_world_location(cam_loc) ||
            !std::isfinite(cam_rot.Pitch) || !std::isfinite(cam_rot.Yaw)) {
            out.status = "ARC: camera not ready";
            return false;
        }
        const arc::CameraPov pov{cam_loc.X, cam_loc.Y, cam_loc.Z,
            cam_rot.Pitch, cam_rot.Yaw, cam_rot.Roll, cam_fov};
        base::Vec3 right{}, up{}, forward{};
        arc::camera_axes(pov, right, up, forward);
        out.camera_from_pov = true;
        out.camera_location = {static_cast<float>(cam_loc.X), static_cast<float>(cam_loc.Y),
            static_cast<float>(cam_loc.Z)};
        out.camera_right = right;
        out.camera_up = up;
        out.camera_forward = forward;
        out.camera_fov = cam_fov;
        out.local_position = out.camera_location;
        out.view_projection = arc::camera_view_projection(pov, 16.f / 9.f);

        const int players = build_entities(dma, cam_loc, out, now);
        if (!out.valid || players < 0) return false;
        if (debug_classes_enabled_.load(std::memory_order_relaxed)) {
            const auto debugNow = Clock::now();
            if (last_debug_log_ == Clock::time_point{} ||
                debugNow - last_debug_log_ >= std::chrono::seconds(10)) {
                last_debug_log_ = debugNow;
                std::size_t resolved = 0, other = 0;
                for (const auto& kv : states_) {
                    if (kv.second.kind != ActorState::Kind::Other) continue;
                    ++other;
                    if (!kv.second.cls.empty()) ++resolved;
                }
                diag::info("ARC debug classes: shown=%zu other=%zu resolved=%zu states=%zu world_classes=%zu",
                    out.debug_actors.size(), other, resolved, states_.size(), out.actor_classes.size());
            }
        }
        return true;
    }

private:
    // Background pointer-chase worker: BoneHierarchyCache needs ~6 dependent
    // DMA reads per mesh. Doing that on the sampler thread stalled ESP whenever
    // a player turned visible; the worker resolves it ahead of time and the
    // sampler only reads the cached entry.
    void run_prefetch(std::stop_token stop) {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        for (;;) {
            u64 mesh = 0;
            {
                std::unique_lock<std::mutex> lock(prefetch_mutex_);
                prefetch_cv_.wait(lock, [&] {
                    return stop.stop_requested() || !prefetch_meshes_.empty();
                });
                if (stop.stop_requested()) break;
                mesh = prefetch_meshes_.front();
                prefetch_meshes_.pop_front();
                prefetch_queued_.erase(mesh);
            }
            if (valid_heap(mesh)) get_bone_hierarchy(mesh);
        }
    }
    void queue_bone_prefetch(u64 mesh) {
        if (!valid_heap(mesh)) return;
        std::lock_guard<std::mutex> lock(prefetch_mutex_);
        if (prefetch_meshes_.size() >= 128) return;
        if (prefetch_queued_.insert(mesh).second) prefetch_meshes_.push_back(mesh);
        prefetch_cv_.notify_one();
    }

    struct ActorState {
        std::string cls;
        enum class Kind { Unknown, Player, Bot, Other } kind{Kind::Unknown};
        int bot_index = -1;
        std::string bot_name;
        Clock::time_point cls_at{};
        unsigned long long last_seen_scan{};
        std::string display_name;
        Clock::time_point name_at{};
        std::string item_name;          // readable name for BP_PickupBase item actors
        std::string item_asset_name;    // raw DA_Item_* object name for custom_items matching
        bool loot_resolved{};
        std::uint64_t loot_revision{};
        std::vector<int> loot_matches;  // indices into custom_items().items
        bool is_container_class{};
        bool container_opened_known{}; // +0xC34 == 1: container bool block layout present
        bool container_opened{};
        std::unordered_map<int, FVector> bones;
        u64 bones_mesh{};
        FVector bones_origin{};
        Clock::time_point pose_at{};
        bool player_dead{};
        FVector world_pos{};
        Clock::time_point world_pos_at{};
        bool world_pos_valid{};
        // Static per-object pointers resolved once when the class is known.
        u64 ps{};
        u64 mesh{};
        u64 health{};
        u64 root{};
        bool refs_resolved{};
        bool cls_attempted{};
    };

    void reset_session() {
        arc_live::reset_caches();
        {
            std::lock_guard<std::mutex> lock(g_bone_mutex);
            g_bone_hierarchy_cache.clear();
        }
        {
            std::lock_guard<std::mutex> lock(prefetch_mutex_);
            prefetch_meshes_.clear();
            prefetch_queued_.clear();
        }
        logged_classes_.clear();
        logged_items_.clear();
        class_cache_.clear();
        actor_list_.clear();
        states_.clear();
        world_ = 0;
        world_validated_at_ = Clock::time_point{};
        actor_scan_at_ = Clock::time_point{};
        actor_scan_world_ = 0;
        scan_seq_ = 0;
        local_pc_ = 0;
        camera_manager_ = 0;
        local_pawn_ = 0;
        local_team_ = 0xFF;
        player_count_ = 0;
        bot_count_ = 0;
        last_gobjects_scan_ = Clock::time_point{};
        logged_pc_ = 0;
        logged_cam_ = 0;
        last_debug_log_ = Clock::time_point{};
        loot_revision_ = 0;
        tracked_levels_.clear();
        tracked_world_ = 0;
        tracked_levels_at_ = Clock::time_point{};
    }

    void reset_world_session(Clock::time_point) {
        actor_list_.clear();
        states_.clear();
        debug_scan_cursor_ = 0;
        actor_scan_at_ = Clock::time_point{};
        actor_scan_world_ = 0;
        scan_seq_ = 0;
        local_pc_ = 0;
        camera_manager_ = 0;
        local_pawn_ = 0;
        local_team_ = 0xFF;
        player_count_ = 0;
        bot_count_ = 0;
        tracked_levels_.clear();
        tracked_world_ = 0;
        tracked_levels_at_ = Clock::time_point{};
    }

    void refresh_actor_list(const DmaClient& dma, Clock::time_point now) {
        if (actor_scan_world_ == world_ && !actor_list_.empty() &&
            now - actor_scan_at_ < std::chrono::milliseconds(800))
            return;
        std::vector<u64> fresh;
        if (!read_actor_list(dma, world_, fresh, tracked_levels_, tracked_world_,
                tracked_levels_at_, now)) {
            actor_scan_world_ = world_;
            actor_scan_at_ = now;
            return;
        }
        std::unordered_set<u64> seen;
        actor_list_.clear();
        actor_list_.reserve(fresh.size());
        for (u64 a : fresh) {
            if (valid_heap(a) && seen.insert(a).second) actor_list_.push_back(a);
        }
        if (scan_seq_ == 0)
            diag::info("ARC world=0x%llX actors=%zu", static_cast<unsigned long long>(world_),
                actor_list_.size());
        actor_scan_world_ = world_;
        actor_scan_at_ = now;
        ++scan_seq_;
        for (auto it = states_.begin(); it != states_.end();) {
            if (it->second.last_seen_scan + 2 < scan_seq_) it = states_.erase(it);
            else ++it;
        }
    }

    void resolve_actor_classes(Clock::time_point now) {
        // Batched class/item resolution: up to kClassBatch new actors share one
        // scatter for class pointers and RootComponent, another for class names
        // (batched FName resolution) and, for pickups, one for ItemDataAsset.
        // A fresh world resolves in well under a second without serial-read stalls.
        constexpr std::size_t kClassBatch = 128;
        std::vector<u64> batch_actors;
        batch_actors.reserve(kClassBatch);
        for (u64 actor : actor_list_) {
            ActorState& st = states_[actor];
            st.last_seen_scan = scan_seq_;
            if (st.cls_attempted || batch_actors.size() >= kClassBatch) continue;
            batch_actors.push_back(actor);
        }
        if (batch_actors.empty()) return;

        std::vector<u64> cls_ptrs;
        arc_live::object_classes_batch(batch_actors, cls_ptrs);
        std::vector<u64> root_raw(batch_actors.size(), 0);
        std::vector<DmaRequest> root_reqs;
        root_reqs.reserve(batch_actors.size());
        for (u64 actor : batch_actors) {
            DmaRequest r{};
            r.address = actor + Offsets::AActor::RootComponent;
            r.data = nullptr;
            r.size = sizeof(u64);
            r.bytesRead = 0;
            // data pointer is filled below once the output buffer exists
            root_reqs.push_back(r);
        }
        for (std::size_t i = 0; i < root_reqs.size(); ++i)
            root_reqs[i].data = &root_raw[i];
        mem.ReadBatch(root_reqs.data(), static_cast<unsigned>(root_reqs.size()));

        std::vector<u64> unknown_cls;
        std::unordered_map<u64, std::size_t> unknown_pos;
        for (u64 cp : cls_ptrs) {
            if (!cp) continue;
            if (class_cache_.find(cp) != class_cache_.end()) continue;
            if (unknown_pos.emplace(cp, unknown_cls.size()).second) unknown_cls.push_back(cp);
        }
        if (!unknown_cls.empty()) {
            std::vector<std::string> names;
            arc_live::object_names_batch(unknown_cls, names);
            for (std::size_t i = 0; i < unknown_cls.size(); ++i) {
                if (!names[i].empty()) class_cache_.emplace(unknown_cls[i], names[i]);
            }
        }

        const auto lootRevision = custom_items().revision;
        std::vector<std::size_t> pickup_idx;
        for (std::size_t bi = 0; bi < batch_actors.size(); ++bi) {
            const u64 actor = batch_actors[bi];
            ActorState& st = states_[actor];
            st.cls_attempted = true;
            st.cls_at = now;
            u64 root = 0;
            if (root_reqs[bi].bytesRead == sizeof(u64) && valid_heap(root_raw[bi]))
                root = root_raw[bi];
            std::string cls;
            const u64 cp = cls_ptrs[bi];
            if (cp) {
                auto cache_it = class_cache_.find(cp);
                if (cache_it != class_cache_.end()) cls = cache_it->second;
            }
            if (cls.empty()) {
                st.kind = ActorState::Kind::Other;
                if (!valid_heap(st.root) && root) st.root = root;
                continue;
            }
            st.cls = cls;
            if (cls.rfind("BP_PickupBase", 0) == 0) pickup_idx.push_back(bi);
            if (is_player_character_class(cls)) {
                st.kind = ActorState::Kind::Player;
                continue;
            }
            const ArcTypeInfo ai = ClassifyArcActor(cls);
            const bool c_class = cls.rfind("C_", 0) == 0;
            if (!c_class &&
                (cls.find("PlayerController") != std::string::npos ||
                 cls.find("CameraManager") != std::string::npos) &&
                logged_classes_.insert(cls).second) {
                diag::info("ARC class seen: %s (actor 0x%llX)", cls.c_str(),
                    static_cast<unsigned long long>(actor));
            }
            if ((c_class || ai.index >= 0) && logged_classes_.insert(cls).second) {
                std::uint8_t destroyed_flag = 0;
                const bool destroyed_ok = arc_live::read_u8(
                    actor + Offsets::APioneerConstructablePawn::bIsDestroyed, destroyed_flag);
                diag::info("ARC class seen: %s classified=%s destroyed_byte=%d%s", cls.c_str(),
                    ai.index >= 0 ? ai.name.c_str() : "fallback",
                    destroyed_ok ? static_cast<int>(destroyed_flag) : -1,
                    destroyed_ok ? "" : " (read failed)");
            }
            if (ai.index >= 0) {
                st.kind = ActorState::Kind::Bot;
                st.bot_name = ai.name;
                st.bot_index = ai.index;
            } else if (c_class) {
                st.kind = ActorState::Kind::Bot;
                st.bot_name = fallback_bot_name(cls);
                st.bot_index = -1;
            } else {
                st.kind = ActorState::Kind::Other;
            }
            if (st.kind != ActorState::Kind::Player && !valid_heap(st.root) && root) {
                st.root = root;
                if (st.kind == ActorState::Kind::Bot) st.refs_resolved = true;
            }
            if (st.kind == ActorState::Kind::Other && !st.cls.empty()) {
                st.loot_matches = custom_items().match_actor(st.cls, st.item_name, st.item_asset_name);
                st.is_container_class = matches_are_container(st.loot_matches);
                st.loot_resolved = true;
                st.loot_revision = lootRevision;
            }
        }

        // Pickup item assets: one scatter for the asset pointers, then batched
        // object names (DA_Item_* -> readable display name).
        if (!pickup_idx.empty()) {
            std::vector<u64> assets(pickup_idx.size(), 0);
            std::vector<DmaRequest> areqs(pickup_idx.size());
            for (std::size_t i = 0; i < pickup_idx.size(); ++i) {
                areqs[i].address = batch_actors[pickup_idx[i]] + Offsets::BP_PickupBase::ItemDataAsset;
                areqs[i].data = &assets[i];
                areqs[i].size = sizeof(u64);
                areqs[i].bytesRead = 0;
            }
            mem.ReadBatch(areqs.data(), static_cast<unsigned>(areqs.size()));
            std::vector<u64> valid_assets;
            std::vector<std::size_t> asset_slot;
            for (std::size_t i = 0; i < pickup_idx.size(); ++i) {
                if (areqs[i].bytesRead == sizeof(u64) && valid_heap(assets[i])) {
                    asset_slot.push_back(valid_assets.size());
                    valid_assets.push_back(assets[i]);
                } else {
                    asset_slot.push_back(static_cast<std::size_t>(-1));
                }
            }
            std::vector<std::string> asset_names;
            if (!valid_assets.empty()) arc_live::object_names_batch(valid_assets, asset_names);
            for (std::size_t i = 0; i < pickup_idx.size(); ++i) {
                const std::size_t slot = asset_slot[i];
                if (slot == static_cast<std::size_t>(-1) || slot >= asset_names.size()) continue;
                ActorState& st = states_[batch_actors[pickup_idx[i]]];
                const std::string& asset_name = asset_names[slot];
                if (asset_name.empty()) continue;
                st.item_asset_name = asset_name;
                st.item_name = ItemAssetDisplayName(asset_name);
                if (logged_items_.insert(asset_name).second)
                    diag::info("ARC pickup item: %s -> %s", asset_name.c_str(),
                        st.item_name.empty() ? asset_name.c_str() : st.item_name.c_str());
                // Item names can satisfy class-only loot entries as well.
                if (st.kind == ActorState::Kind::Other) {
                    st.loot_matches = custom_items().match_actor(st.cls, st.item_name, st.item_asset_name);
                    st.is_container_class = matches_are_container(st.loot_matches);
                    st.loot_resolved = true;
                    st.loot_revision = lootRevision;
                }
            }
        }
    }

    int build_entities(const DmaClient& dma, const FVector& camera, Snapshot& out,
        Clock::time_point now) {
        constexpr std::size_t kNoReq = static_cast<std::size_t>(-1);
        const bool debug_enabled = debug_classes_enabled_.load(std::memory_order_relaxed);
        const bool loot_enabled = loot_enabled_.load(std::memory_order_relaxed);
        const std::uint64_t lootRevision = custom_items().revision;
        if (loot_revision_ != lootRevision) {
            loot_revision_ = lootRevision;
            for (auto& kv : states_) {
                ActorState& st = kv.second;
                st.loot_resolved = false;
                st.loot_matches.clear();
                if (st.kind == ActorState::Kind::Other && !st.cls.empty()) {
                    st.loot_matches = custom_items().match_actor(st.cls, st.item_name, st.item_asset_name);
                    st.is_container_class = matches_are_container(st.loot_matches);
                    st.loot_resolved = true;
                }
                st.loot_revision = lootRevision;
            }
        }
        const float debug_distance = std::clamp(
            debug_classes_distance_.load(std::memory_order_relaxed), 1.f, 2000.f);
        struct PlayerFrame {
            u64 actor{};
            ActorState* st{};
            FTransform ctw{};
            double hp{};
            double max_hp{};
            double armor_pair[2]{};
            float render_times[2]{}; // LastRenderTime, LastRenderTimeOnScreen
            u8 status{};
            u8 team{0xFF};
            std::size_t ireq_pos{kNoReq};
            std::size_t ireq_hp{kNoReq};
            std::size_t ireq_max{kNoReq};
            std::size_t ireq_armor{kNoReq};
            std::size_t ireq_vis{kNoReq};
            std::size_t ireq_status{kNoReq};
            std::size_t ireq_team{kNoReq};
            bool visible{};
            std::size_t ireq_pose{kNoReq};
            std::size_t pose_bytes{};
            std::vector<FTransform> pose_locals;
        };
        struct BotFrame {
            u64 actor{};
            ActorState* st{};
            FVector pos{};
            u8 destroyed{};
            float render_times[2]{}; // root component LastRenderTime / OnScreen
            std::size_t ireq_pos{kNoReq};
            std::size_t ireq_destroyed{kNoReq};
            std::size_t ireq_vis{kNoReq};
        };

        // Resolve immutable object pointers once per actor.
        for (u64 actor : actor_list_) {
            auto it = states_.find(actor);
            if (it == states_.end()) continue;
            ActorState& st = it->second;
            if (st.kind != ActorState::Kind::Player && st.kind != ActorState::Kind::Bot) continue;
            if (st.refs_resolved) continue;
            if (st.kind == ActorState::Kind::Player) {
                u64 ps = 0, mesh = 0, hc = 0;
                arc_live::read_u64(actor + Offsets::APawn::PlayerState, ps);
                arc_live::read_u64(actor + Offsets::ACharacter::Mesh, mesh);
                arc_live::read_u64(actor + Offsets::APioneerPlayerCharacter::HealthComponent, hc);
                st.ps = valid_heap(ps) ? ps : 0;
                st.mesh = valid_heap(mesh) ? mesh : 0;
                st.health = valid_heap(hc) ? hc : 0;
                if (st.mesh) {
                    st.refs_resolved = true;
                    queue_bone_prefetch(st.mesh);
                }
            } else {
                u64 root = 0;
                arc_live::read_u64(actor + Offsets::AActor::RootComponent, root);
                st.root = valid_heap(root) ? root : 0;
                if (st.root) st.refs_resolved = true;
            }
        }

        std::vector<PlayerFrame> pfs;
        std::vector<BotFrame> bfs;
        pfs.reserve(actor_list_.size());
        bfs.reserve(actor_list_.size());
        for (u64 actor : actor_list_) {
            auto it = states_.find(actor);
            if (it == states_.end()) continue;
            ActorState& st = it->second;
            if (st.kind == ActorState::Kind::Player && valid_heap(st.mesh)) {
                PlayerFrame f{};
                f.actor = actor;
                f.st = &st;
                pfs.push_back(std::move(f));
            } else if (st.kind == ActorState::Kind::Bot && valid_heap(st.root)) {
                BotFrame f{};
                f.actor = actor;
                f.st = &st;
                bfs.push_back(f);
            }
        }

        std::vector<DmaRequest> reqs;
        reqs.reserve(32 + pfs.size() * 5 + bfs.size() * 2);
        u64 pc_pawn_raw = local_pawn_;
        auto add_request = [&](u64 address, void* data, std::uint32_t size) -> std::size_t {
            if (!address || !data || !size) return kNoReq;
            DmaRequest r{};
            r.address = address;
            r.data = data;
            r.size = size;
            r.bytesRead = 0;
            reqs.push_back(r);
            return reqs.size() - 1;
        };
        const std::size_t ireq_pc_pawn = valid_heap(local_pc_)
            ? add_request(local_pc_ + Offsets::AController::Pawn, &pc_pawn_raw, sizeof(pc_pawn_raw))
            : kNoReq;
        for (PlayerFrame& f : pfs) {
            ActorState& st = *f.st;
            // Full ComponentToWorld in the batch: position for the ESP and the
            // transform needed to compose the skeleton without a second DMA read.
            f.ireq_pos = add_request(st.mesh + Offsets::USkeletalMeshComponent::ComponentToWorld,
                &f.ctw, sizeof(f.ctw));
            if (valid_heap(st.health)) {
                f.ireq_hp = add_request(st.health + Offsets::UHealthComponent::CachedHealth,
                    &f.hp, sizeof(f.hp));
                f.ireq_max = add_request(st.health + Offsets::UHealthComponent::MaxHealth,
                    &f.max_hp, sizeof(f.max_hp));
                f.ireq_armor = add_request(st.health + Offsets::UHealthComponent::Armor,
                    &f.armor_pair, sizeof(f.armor_pair));
            }
            f.ireq_vis = add_request(st.mesh + Offsets::USkeletalMeshComponent::LastRenderTime,
                f.render_times, sizeof(f.render_times));
            if (valid_heap(st.ps)) {
                f.ireq_status = add_request(st.ps + Offsets::APioneerPlayerState::PlayerStatus,
                    &f.status, sizeof(f.status));
            }
            f.ireq_team = add_request(f.actor + Offsets::AEmbarkCharacterBase::TeamId,
                &f.team, sizeof(f.team));
        }
        for (BotFrame& f : bfs) {
            ActorState& st = *f.st;
            f.ireq_pos = add_request(st.root + Offsets::USceneComponent::ComponentToWorld + 0x20,
                &f.pos, sizeof(f.pos));
            f.ireq_destroyed = add_request(f.actor + Offsets::APioneerConstructablePawn::bIsDestroyed,
                &f.destroyed, sizeof(f.destroyed));
            // Bot RootComponent is a primitive (SkeletalMeshStyleComponent); use the
            // same UPrimitiveComponent LastRenderTime pair as player character meshes.
            f.ireq_vis = add_request(st.root + Offsets::USkeletalMeshComponent::LastRenderTime,
                f.render_times, sizeof(f.render_times));
        }
        // Skeleton poses are fetched in the same scatter as player transforms:
        // players seen last sample inside the view cone with an older pose than
        // kPoseInterval get a transform-array request added to reqs. The next
        // sample picks up anyone who just turned visible (one-sample delay) so no
        // second DMA round trip is needed per sample.
        constexpr std::size_t kMaxPoseUpdates = 8;
        const auto kPoseInterval = std::chrono::milliseconds(16);
        {
            std::vector<PlayerFrame*> pose_candidates;
            pose_candidates.reserve(pfs.size());
            for (PlayerFrame& f : pfs) {
                ActorState& st = *f.st;
                if (!st.world_pos_valid || now - st.world_pos_at > std::chrono::milliseconds(60))
                    continue;
                // Dead and knocked players keep getting pose updates too so
                // dead-player skeletons can be drawn (dead_skeletons option).
                if (!st.bones.empty() && now - st.pose_at < kPoseInterval) continue;
                const FVector& prev = st.world_pos;
                const double pdx = prev.X - camera.X;
                const double pdy = prev.Y - camera.Y;
                const double pdz = prev.Z - camera.Z;
                const double pdist = std::sqrt(pdx * pdx + pdy * pdy + pdz * pdz) * kUnitsToMeters;
                if (!std::isfinite(pdist) || pdist > 1000.0 || !point_in_view_cone(out, prev))
                    continue;
                f.visible = true;
                if (!peek_bone_hierarchy(st.mesh)) {
                    queue_bone_prefetch(st.mesh);
                    continue;
                }
                pose_candidates.push_back(&f);
            }
            std::sort(pose_candidates.begin(), pose_candidates.end(),
                [](const PlayerFrame* x, const PlayerFrame* y) {
                    return x->st->pose_at < y->st->pose_at;
                });
            std::size_t scheduled = 0;
            for (PlayerFrame* fp : pose_candidates) {
                if (scheduled >= kMaxPoseUpdates) break;
                PlayerFrame& f = *fp;
                ActorState& st = *f.st;
                const BoneHierarchyCache* hierarchy = peek_bone_hierarchy(st.mesh);
                if (!hierarchy || hierarchy->read_count <= 0 ||
                    hierarchy->transform_count < static_cast<std::uint32_t>(hierarchy->read_count) ||
                    !valid_heap(hierarchy->transform_data)) {
                    queue_bone_prefetch(st.mesh);
                    continue;
                }
                const std::size_t bytes =
                    static_cast<std::size_t>(hierarchy->read_count) * sizeof(FTransform);
                f.pose_locals.resize(static_cast<std::size_t>(hierarchy->read_count));
                const std::size_t req = add_request(hierarchy->transform_data,
                    f.pose_locals.data(), static_cast<std::uint32_t>(bytes));
                if (req == kNoReq) {
                    f.pose_locals.clear();
                    continue;
                }
                f.ireq_pose = req;
                f.pose_bytes = bytes;
                st.pose_at = now;
                ++scheduled;
            }
        }

        // Debug-all-classes / Loot: refresh positions of Other actors in small
        // round-robin slices so diagnostics and loot ESP stay cheap.
        std::array<FVector, 16> debug_positions{};
        std::array<ActorState*, 16> debug_targets{};
        std::array<std::size_t, 16> debug_req_idx{};
        std::array<std::array<std::uint8_t, 16>, 16> debug_opened{};
        std::array<std::size_t, 16> debug_opened_req{};
        debug_opened_req.fill(kNoReq);
        std::size_t debug_count = 0;
        if ((debug_enabled || loot_enabled) && !actor_list_.empty()) {
            const std::size_t n = actor_list_.size();
            std::size_t cursor = debug_scan_cursor_ % n;
            std::size_t examined = 0;
            while (examined < n && debug_count < debug_positions.size()) {
                const u64 actor = actor_list_[cursor];
                cursor = (cursor + 1) % n;
                ++examined;
                auto it = states_.find(actor);
                if (it == states_.end()) continue;
                ActorState& st = it->second;
                if (st.kind != ActorState::Kind::Other || !valid_heap(st.root)) continue;
                const bool want_debug = debug_enabled && !st.cls.empty() &&
                    !is_debug_noise_class(st.cls);
                const bool want_loot = loot_enabled && !st.loot_matches.empty();
                if (!want_debug && !want_loot) continue;
                const std::size_t request = add_request(
                    st.root + Offsets::USceneComponent::ComponentToWorld + 0x20,
                    &debug_positions[debug_count], sizeof(FVector));
                if (request == kNoReq) continue;
                debug_targets[debug_count] = &st;
                debug_req_idx[debug_count] = request;
                if (st.is_container_class) {
                    debug_opened_req[debug_count] = add_request(
                        actor + Offsets::ContainerActor::OpenTime,
                        debug_opened[debug_count].data(), 16);
                }
                ++debug_count;
            }
            debug_scan_cursor_ = cursor;
        }
        if (!reqs.empty()) {
            dma.ReadBatch(reqs.data(), static_cast<unsigned>(reqs.size()), false);
        }
        if (ireq_pc_pawn != kNoReq && reqs[ireq_pc_pawn].bytesRead == sizeof(pc_pawn_raw) &&
            valid_heap(pc_pawn_raw))
            local_pawn_ = pc_pawn_raw;

        auto read_ok = [&](std::size_t idx, std::uint32_t size) {
            return idx != kNoReq && idx < reqs.size() && reqs[idx].bytesRead == size;
        };
        for (std::size_t i = 0; i < debug_count; ++i) {
            ActorState& st = *debug_targets[i];
            if (debug_opened_req[i] != kNoReq && debug_opened_req[i] < reqs.size() &&
                reqs[debug_opened_req[i]].bytesRead == 16) {
                // +0xC00: double LastOpenedTime (-1.0 while closed, server/match time
                // when opened). +0xC08: u64 marker == 1 for this container family
                // (SocketContainer/SalvageContainer/BuriedDetectableItem); other
                // storage classes (RaiderCache/Husk/Probe/CargoShip) differ and are
                // skipped instead of being mis-tagged.
                double opened_at = -1.0;
                u64 marker = 0;
                std::memcpy(&opened_at, debug_opened[i].data(), sizeof(opened_at));
                std::memcpy(&marker, debug_opened[i].data() + 8, sizeof(marker));
                st.container_opened_known = marker == 1 && std::isfinite(opened_at) &&
                    (opened_at == -1.0 || (opened_at >= 0.0 && opened_at < 1.0e7));
                st.container_opened = st.container_opened_known && opened_at >= 0.0;
            }
            if (debug_req_idx[i] >= reqs.size() ||
                reqs[debug_req_idx[i]].bytesRead != sizeof(FVector))
                continue;
            if (!is_plausible_world_location(debug_positions[i])) continue;
            st.world_pos = debug_positions[i];
            st.world_pos_at = now;
            st.world_pos_valid = true;
        }

        // Visibility reference: the local player's character mesh is rendered
        // every frame in third person; its on-screen render timestamp is the
        // current frame time used to classify the other players.
        float render_reference = 0.f;
        for (const PlayerFrame& f : pfs) {
            if (f.actor != local_pawn_ || !read_ok(f.ireq_vis, sizeof(f.render_times)))
                continue;
            const float rt = f.render_times[0];
            const float on_screen = f.render_times[1];
            if (!std::isfinite(rt) || !std::isfinite(on_screen) || rt <= 0.f || on_screen <= 0.f)
                continue;
            if (std::fabs(rt - on_screen) > 0.10f) continue;
            render_reference = std::max(rt, on_screen);
            break;
        }

        int player_count = 0;
        int bot_count = 0;
        int dead_count = 0;
        int visible_count = 0;
        int invisible_count = 0;
        // Update local team from the local pawn's team byte in this batch.
        if (valid_heap(local_pawn_)) {
            for (const PlayerFrame& f : pfs) {
                if (f.actor == local_pawn_ && read_ok(f.ireq_team, 1))
                    local_team_ = f.team;
            }
        }
        for (PlayerFrame& f : pfs) {
            ActorState& st = *f.st;
            if (!read_ok(f.ireq_pos, sizeof(f.ctw))) continue;
            const FVector& position = f.ctw.Translation;
            if (!is_plausible_world_location(position)) continue;
            const double dx = position.X - camera.X;
            const double dy = position.Y - camera.Y;
            const double dz = position.Z - camera.Z;
            const double dist_m = std::sqrt(dx * dx + dy * dy + dz * dz) * kUnitsToMeters;
            if (!std::isfinite(dist_m) || dist_m > 5000.0) continue;
            if (valid_heap(st.ps) &&
                (st.display_name.empty() || now - st.name_at >= std::chrono::seconds(15))) {
                st.name_at = now;
                const std::string decoded = arc_live::decode_player_name(
                    st.ps, Offsets::APlayerState::PlayerNamePrivate);
                if (!decoded.empty() && decoded.size() <= 128) st.display_name = decoded;
            }
            double hp = 100.0, max_hp = 100.0;
            if (read_ok(f.ireq_hp, sizeof(f.hp)) && read_ok(f.ireq_max, sizeof(f.max_hp)) &&
                std::isfinite(f.hp) && std::isfinite(f.max_hp) &&
                f.hp >= -1.0 && f.hp <= 1.0e7 && f.max_hp > 1.0 && f.max_hp <= 1.0e7) {
                hp = f.hp;
                max_hp = f.max_hp;
            }
            double shield = 0.0, max_shield = 0.0;
            if (read_ok(f.ireq_armor, sizeof(f.armor_pair)) &&
                std::isfinite(f.armor_pair[0]) && std::isfinite(f.armor_pair[1]) &&
                f.armor_pair[0] >= 0.0 && f.armor_pair[1] >= 0.0 &&
                f.armor_pair[0] <= 1.0e6 && f.armor_pair[1] <= 1.0e6) {
                shield = f.armor_pair[0];
                max_shield = f.armor_pair[1];
            }
            const bool status_ok = read_ok(f.ireq_status, 1);
            bool dead = status_ok &&
                (f.status == static_cast<std::uint8_t>(EPlayerStateStatus::Dead) ||
                 f.status == static_cast<std::uint8_t>(EPlayerStateStatus::Defeated));
            bool knocked = status_ok &&
                (f.status == static_cast<std::uint8_t>(EPlayerStateStatus::DBNO) ||
                 f.status == static_cast<std::uint8_t>(EPlayerStateStatus::Crabbed));
            const bool hp_read = read_ok(f.ireq_hp, sizeof(f.hp)) && read_ok(f.ireq_max, sizeof(f.max_hp));
            if (!dead && !knocked && hp_read && std::isfinite(hp) && hp <= 0.0) dead = true;
            st.world_pos = position;
            st.world_pos_at = now;
            st.world_pos_valid = true;
            st.player_dead = dead || knocked;
            const bool local = valid_heap(local_pawn_) && f.actor == local_pawn_;
            const bool teammate = !local && local_team_ != 0xFF &&
                read_ok(f.ireq_team, 1) && f.team == local_team_;
            Entity e;
            e.kind = EntityKind::Player;
            e.actor = f.actor;
            e.name = st.display_name.empty() ? "Player" : st.display_name;
            e.health = static_cast<float>(hp);
            e.max_health = static_cast<float>(max_hp);
            e.shield = static_cast<float>(shield);
            e.max_shield = static_cast<float>(max_shield);
            e.distance = static_cast<float>(dist_m);
            e.alive = true;
            e.dead = dead;
            e.knocked = knocked;
            if (read_ok(f.ireq_vis, sizeof(f.render_times))) {
                e.visibility = classify_visibility(f.render_times[0], f.render_times[1],
                    render_reference);
            }
            if (e.visibility == EntityVisibility::Visible) ++visible_count;
            else if (e.visibility == EntityVisibility::Invisible) ++invisible_count;
            e.local = local;
            e.color = local ? std::array<float, 3>{0.20f, 0.95f, 1.00f}
                : teammate ? std::array<float, 3>{0.20f, 0.40f, 1.00f}
                           : std::array<float, 3>{1.00f, 0.28f, 0.28f};
            FVector head_point{position.X, position.Y, position.Z + 90.0};
            FVector feet_point{position.X, position.Y, position.Z - 85.0};
            bool have_bones = false;
            if (f.visible && f.ireq_pose != kNoReq && f.ireq_pose < reqs.size() &&
                reqs[f.ireq_pose].bytesRead == f.pose_bytes) {
                const BoneHierarchyCache* hierarchy = peek_bone_hierarchy(st.mesh);
                if (hierarchy &&
                    hierarchy->read_count == static_cast<int>(f.pose_locals.size())) {
                    std::unordered_map<int, FVector> world;
                    if (compute_bone_world_positions(f.ctw, *hierarchy, f.pose_locals, world)) {
                        st.bones = std::move(world);
                        st.bones_mesh = st.mesh;
                        st.bones_origin = f.ctw.Translation;
                        have_bones = true;
                    } else {
                        erase_bone_hierarchy(st.mesh);
                        queue_bone_prefetch(st.mesh);
                    }
                }
            } else if (f.visible && !peek_bone_hierarchy(st.mesh)) {
                queue_bone_prefetch(st.mesh);
            }
            if (!have_bones)
                have_bones = slide_actor_bones(st.mesh, f.ctw, st.bones, st.bones_mesh,
                    st.bones_origin);
            if (have_bones) {
                fill_skeleton_entity(e, st.bones);
                const auto hit = st.bones.find(BONE_HEAD);
                if (hit != st.bones.end()) head_point = hit->second;
                const auto fl = st.bones.find(BONE_FOOT_L);
                const auto fr = st.bones.find(BONE_FOOT_R);
                if (fl != st.bones.end() && fr != st.bones.end()) {
                    feet_point = {(fl->second.X + fr->second.X) * 0.5,
                        (fl->second.Y + fr->second.Y) * 0.5,
                        (fl->second.Z + fr->second.Z) * 0.5};
                } else if (fl != st.bones.end()) {
                    feet_point = fl->second;
                } else if (fr != st.bones.end()) {
                    feet_point = fr->second;
                }
            }
            e.head = to_base_vec3(head_point);
            e.feet = to_base_vec3(feet_point);
            out.entities.push_back(std::move(e));
            ++player_count;
            if (dead) ++dead_count;
        }
        for (BotFrame& f : bfs) {
            ActorState& st = *f.st;
            // APioneerConstructablePawn::bIsDestroyed (+0x1240) is 1 for dead
            // ARC bots and 0 for alive ones (verified live on Wasp/Hornet/RollBot).
            const bool dead = read_ok(f.ireq_destroyed, 1) && f.destroyed != 0;
            if (!read_ok(f.ireq_pos, sizeof(f.pos))) continue;
            const FVector& position = f.pos;
            if (!is_plausible_world_location(position)) continue;
            const double dx = position.X - camera.X;
            const double dy = position.Y - camera.Y;
            const double dz = position.Z - camera.Z;
            const double dist_m = std::sqrt(dx * dx + dy * dy + dz * dz) * kUnitsToMeters;
            if (!std::isfinite(dist_m) || dist_m > 5000.0) continue;
            const double half_h = bot_half_height(st.bot_index);
            Entity e;
            e.kind = EntityKind::NPC;
            e.actor = f.actor;
            e.name = st.bot_name.empty() ? "ARC" : st.bot_name;
            e.class_name = st.cls;
            e.feet = to_base_vec3({position.X, position.Y, position.Z - half_h});
            e.head = to_base_vec3({position.X, position.Y, position.Z + half_h});
            e.health = 0.f;
            e.max_health = 0.f;
            e.distance = static_cast<float>(dist_m);
            e.alive = true;
            e.dead = dead;
            if (read_ok(f.ireq_vis, sizeof(f.render_times))) {
                e.visibility = classify_visibility(f.render_times[0], f.render_times[1],
                    render_reference);
            }
            e.local = false;
            e.color = {1.0f, 0.62f, 0.16f};
            out.entities.push_back(std::move(e));
            ++bot_count;
            if (dead) ++dead_count;
        }
        if (debug_enabled) {
            std::vector<DebugActor> debug_actors;
            debug_actors.reserve(states_.size());
            for (const auto& entry : states_) {
                const ActorState& st = entry.second;
                if (st.kind != ActorState::Kind::Other || !st.world_pos_valid || st.cls.empty())
                    continue;
                if (now - st.world_pos_at > std::chrono::seconds(2)) continue;
                const double dx = st.world_pos.X - camera.X;
                const double dy = st.world_pos.Y - camera.Y;
                const double dz = st.world_pos.Z - camera.Z;
                const double dist_m = std::sqrt(dx * dx + dy * dy + dz * dz) * kUnitsToMeters;
                if (!std::isfinite(dist_m) || dist_m > debug_distance) continue;
                DebugActor actor;
                actor.actor = entry.first;
                actor.class_name = st.item_name.empty() ? st.cls : st.item_name;
                actor.position = to_base_vec3(st.world_pos);
                actor.distance = static_cast<float>(dist_m);
                debug_actors.push_back(std::move(actor));
            }
            if (debug_actors.size() > 256) {
                std::nth_element(debug_actors.begin(), debug_actors.begin() + 256,
                    debug_actors.end(), [](const DebugActor& a, const DebugActor& b) {
                        return a.distance < b.distance;
                    });
                debug_actors.resize(256);
            }
            out.debug_actors = std::move(debug_actors);
            std::unordered_map<std::string, ActorClassInfo> agg;
            for (const auto& entry : states_) {
                const ActorState& st = entry.second;
                if (st.cls.empty()) continue;
                auto& info = agg[st.cls];
                info.name = st.cls;
                ++info.count;
                if (st.kind == ActorState::Kind::Other && st.world_pos_valid &&
                    now - st.world_pos_at <= std::chrono::seconds(2))
                    ++info.spatial;
            }
            std::vector<ActorClassInfo> classes;
            classes.reserve(agg.size());
            for (auto& kv : agg) classes.push_back(std::move(kv.second));
            std::sort(classes.begin(), classes.end(), [](const ActorClassInfo& a, const ActorClassInfo& b) {
                if (a.count != b.count) return a.count > b.count;
                return a.name < b.name;
            });
            out.actor_classes = std::move(classes);
        }
        if (loot_enabled) {
            std::vector<LootActor> loot_actors;
            loot_actors.reserve(states_.size());
            for (const auto& entry : states_) {
                const ActorState& st = entry.second;
                if (st.loot_matches.empty() || !st.world_pos_valid) continue;
                if (now - st.world_pos_at > std::chrono::seconds(1)) continue;
                const FVector& position = st.world_pos;
                const double dx = position.X - camera.X;
                const double dy = position.Y - camera.Y;
                const double dz = position.Z - camera.Z;
                const double dist_m = std::sqrt(dx * dx + dy * dy + dz * dz) * kUnitsToMeters;
                if (!std::isfinite(dist_m) || dist_m > 2500.0) continue;
                LootActor actor;
                actor.actor = entry.first;
                actor.position = to_base_vec3(position);
                actor.distance = static_cast<float>(dist_m);
                actor.match_indices = st.loot_matches;
                actor.is_container = st.is_container_class;
                actor.opened = st.container_opened;
                loot_actors.push_back(std::move(actor));
            }
            std::sort(loot_actors.begin(), loot_actors.end(), [](const LootActor& a, const LootActor& b) {
                return a.distance < b.distance;
            });
            if (loot_actors.size() > 512) loot_actors.resize(512);
            out.loot_actors = std::move(loot_actors);
        }
        player_count_ = player_count;
        bot_count_ = bot_count;
        char status[192]{};
        std::snprintf(status, sizeof(status),
            "ARC: players=%d bots=%d dead=%d visible=%d invisible=%d actors=%zu",
            player_count, bot_count, dead_count, visible_count, invisible_count,
            actor_list_.size());
        out.status = status;
        out.valid = true;
        return player_count;
    }

    std::uint32_t pid_{};
    u64 base_{};
    u64 size_{};
    bool process_ready_{};
    u64 world_{};
    Clock::time_point world_validated_at_{};
    Clock::time_point actor_scan_at_{};
    u64 actor_scan_world_{};
    unsigned long long scan_seq_{};
    std::vector<u64> actor_list_;
    std::vector<u64> tracked_levels_;
    u64 tracked_world_{};
    Clock::time_point tracked_levels_at_{};
    std::jthread prefetch_worker_;
    std::mutex prefetch_mutex_;
    std::condition_variable prefetch_cv_;
    std::deque<u64> prefetch_meshes_;
    std::unordered_set<u64> prefetch_queued_;
    std::unordered_map<u64, ActorState> states_;
    std::unordered_set<std::string> logged_classes_;
    std::unordered_set<std::string> logged_items_;
    std::unordered_map<u64, std::string> class_cache_;
    std::size_t debug_scan_cursor_{};
    Clock::time_point last_gobjects_scan_{};
    Clock::time_point last_debug_log_{};
    std::uint64_t loot_revision_{};
    u64 logged_pc_{};
    u64 logged_cam_{};
    std::atomic<bool> debug_classes_enabled_{false};
    std::atomic<float> debug_classes_distance_{100.f};
    std::atomic<bool> loot_enabled_{false};
    u64 local_pc_{};
    u64 camera_manager_{};
    u64 local_pawn_{};
    std::uint8_t local_team_{0xFF};
    int player_count_{};
    int bot_count_{};
};

std::unique_ptr<GameModule> create_arc_game() {
    return std::make_unique<ArcGame>();
}

} // namespace base
