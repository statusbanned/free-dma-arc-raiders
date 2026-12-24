// C++20, Windows x64, BasePanel: Deadlock (Source 2) DMA game module (ESP).
#include "game_deadlock.h"
#include "esp_math.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace base {
namespace {

// ── Build-specific layout ───────────────────────────────────────────────────
// Verified live through ntExplorer on Deadlock PID 5700, 2026-12-21:
//   deadlock.exe base 0x7FF615CF0000, client.dll base 0x7FF818720000
//   client.dll SHA-256 017D1A8C72B79C24E70BE2BFBD82A33F4105568A1EC9636F01E8BA46220F6DEE
// Values are RVAs inside client.dll (ASLR-safe: runtime base + RVA).
constexpr std::uint32_t kEntitySystemGlobalRva = 0x368E9E0;     // CGameEntitySystem*
constexpr std::uint32_t kViewMatrixRva = 0x3F1B6E0;             // 16 floats, column-major clip matrix
constexpr std::uint32_t kEntitySystemVtableRva = 0x2C57530;     // CGameEntitySystem vtable
constexpr std::uint32_t kPlayerControllerVtableRva = 0x285CF30; // CCitadelPlayerController
constexpr std::uint32_t kPlayerPawnVtableRva = 0x27E72C0;       // C_CitadelPlayerPawn

// CGameEntitySystem entity lookup (confirmed from CGameEntitySystem::GetBaseEntity):
// chunks at entity_system + 0x10 (64 pointers), identity stride 0x70, 512 identities
// per chunk; identity + 0x00 = C_BaseEntity*, identity + 0x10 = handle (low 15 bits = index).
constexpr std::uint32_t kEntitySystemChunks = 0x10;
constexpr std::uint32_t kChunkCount = 64;
constexpr std::uint32_t kIdentityStride = 0x70;
constexpr std::uint32_t kIdentityHandle = 0x10;
constexpr std::uint32_t kEntityIndexMask = 0x7FFF;

// Schema offsets (client.dll scope, live schema dump 2026-12-21).
constexpr std::uint32_t kOffEntityTeam = 0x3EF;          // C_BaseEntity::m_iTeamNum (u8)
constexpr std::uint32_t kOffPawnMaxHealth = 0x350;       // C_BaseEntity::m_iMaxHealth (i32)
constexpr std::uint32_t kOffPawnHealth = 0x354;          // C_BaseEntity::m_iHealth (i32)
constexpr std::uint32_t kOffPawnLifeState = 0x35C;       // C_BaseEntity::m_lifeState (u8, 0 = alive)
constexpr std::uint32_t kOffPawnViewOffset = 0xA88;      // C_BaseModelEntity::m_vecViewOffset (Vec3)
constexpr std::uint32_t kOffPawnOrigin = 0x1038;         // C_BasePlayerPawn::m_vOldOrigin (Vec3)

constexpr std::uint32_t kOffCtrlPawn = 0x6BC;            // CBasePlayerController::m_hPawn (u32 handle)
constexpr std::uint32_t kOffCtrlName = 0x6FC;            // CBasePlayerController::m_iszPlayerName (inline char[])
constexpr std::uint32_t kOffCtrlIsLocal = 0x790;         // CBasePlayerController::m_bIsLocalPlayerController (bool)
constexpr std::uint32_t kOffCtrlHeroPawn = 0x8C0;        // CCitadelPlayerController::m_hHeroPawn (u32 handle)
constexpr std::uint32_t kOffCtrlPlayerData = 0x908;      // CCitadelPlayerController::m_PlayerDataGlobal (inline)
constexpr std::uint32_t kOffPdgMaxHealth = 0x10;         // PlayerDataGlobal_t::m_iHealthMax (i32)
constexpr std::uint32_t kOffPdgHeroId = 0x1C;            // PlayerDataGlobal_t::m_nHeroID (u32)
constexpr std::uint32_t kOffPdgHealth = 0x54;            // PlayerDataGlobal_t::m_iHealth (i32)
constexpr std::uint32_t kOffPdgAlive = 0x74;             // PlayerDataGlobal_t::m_bAlive (bool)

constexpr std::uint32_t kControllerScanCount = 256;      // player controllers live in low entity indices
constexpr std::uint32_t kCtrlBlockStart = 0x3EC;         // covers team..m_PlayerDataGlobal tail
constexpr std::uint32_t kCtrlBlockSize = 0x59C;          // 0x3EC..0x988
constexpr std::uint32_t kPawnBlockStart = 0x330;
constexpr std::uint32_t kPawnBlockSize = 0xD0;           // 0x330..0x400
constexpr float kUnitsToMeters = 0.0254f;                // 1 Hammer unit = 1 inch

// Skeleton (live-verified 2026-12-21 on PID 5700).
// CSkeletonInstance::m_modelState at CGameSceneNode+0x140; CModelState::m_pBoneArray
// at m_modelState+0x80; CModelState::m_hModel at m_modelState+0xA0 (handle whose first
// qword is CModel*); CModel bone-name hash table at CModel+0x130
// (elements ptr +0x08, count +0x10, bucket count +0x14, 12-byte slots:
// u32 hash_lo_flags, u32 hash, u16 bone_index, u16 pad). Bone names are hashed with
// MurmurHash2 (seed 0x31415926); each bone is 32 bytes (Vec3 position at +0).
constexpr std::uint32_t kOffEntityGameSceneNode = 0x330;  // C_BaseEntity::m_pGameSceneNode
constexpr std::uint32_t kOffGsnModelState = 0x140;        // CSkeletonInstance::m_modelState
constexpr std::uint32_t kOffModelStateBones = 0x80;       // CModelState::m_pBoneArray
constexpr std::uint32_t kOffModelStateModelHandle = 0xA0; // CModelState::m_hModel
constexpr std::uint32_t kOffCModelBoneTable = 0x130;      // CModel bone-name hash table
constexpr std::uint32_t kBoneStride = 32;
constexpr std::uint32_t kMaxBones = 256;

enum BoneId : int {
    kBonePelvis, kBoneSpine0, kBoneSpine1, kBoneSpine2, kBoneSpine3, kBoneNeck, kBoneHead,
    kBoneClavicleL, kBoneArmUpperL, kBoneArmLowerL, kBoneHandL,
    kBoneClavicleR, kBoneArmUpperR, kBoneArmLowerR, kBoneHandR,
    kBoneLegUpperL, kBoneLegLowerL, kBoneAnkleL, kBoneBallL,
    kBoneLegUpperR, kBoneLegLowerR, kBoneAnkleR, kBoneBallR,
    kBoneCount
};
constexpr const char* kBoneNames[kBoneCount] = {
    "pelvis", "spine_0", "spine_1", "spine_2", "spine_3", "neck_0", "head",
    "clavicle_l", "arm_upper_l", "arm_lower_l", "hand_l",
    "clavicle_r", "arm_upper_r", "arm_lower_r", "hand_r",
    "leg_upper_l", "leg_lower_l", "ankle_l", "ball_l",
    "leg_upper_r", "leg_lower_r", "ankle_r", "ball_r",
};
constexpr std::pair<int, int> kBoneEdges[] = {
    {kBonePelvis, kBoneSpine0}, {kBoneSpine0, kBoneSpine1}, {kBoneSpine1, kBoneSpine2},
    {kBoneSpine2, kBoneSpine3}, {kBoneSpine3, kBoneNeck}, {kBoneNeck, kBoneHead},
    {kBoneSpine3, kBoneClavicleL}, {kBoneClavicleL, kBoneArmUpperL}, {kBoneArmUpperL, kBoneArmLowerL},
    {kBoneArmLowerL, kBoneHandL},
    {kBoneSpine3, kBoneClavicleR}, {kBoneClavicleR, kBoneArmUpperR}, {kBoneArmUpperR, kBoneArmLowerR},
    {kBoneArmLowerR, kBoneHandR},
    {kBonePelvis, kBoneLegUpperL}, {kBoneLegUpperL, kBoneLegLowerL}, {kBoneLegLowerL, kBoneAnkleL},
    {kBoneAnkleL, kBoneBallL},
    {kBonePelvis, kBoneLegUpperR}, {kBoneLegUpperR, kBoneLegLowerR}, {kBoneLegLowerR, kBoneAnkleR},
    {kBoneAnkleR, kBoneBallR},
};

std::uint32_t murmur2_32(const char* text, std::uint32_t seed = 0x31415926u) {
    const auto* data = reinterpret_cast<const std::uint8_t*>(text);
    const std::size_t length = std::strlen(text);
    constexpr std::uint32_t m = 0x5bd1e995u;
    std::uint32_t h = seed ^ static_cast<std::uint32_t>(length);
    std::size_t i = 0;
    while (length - i >= 4) {
        std::uint32_t k = static_cast<std::uint32_t>(data[i]) |
            (static_cast<std::uint32_t>(data[i + 1]) << 8) |
            (static_cast<std::uint32_t>(data[i + 2]) << 16) |
            (static_cast<std::uint32_t>(data[i + 3]) << 24);
        k *= m; k ^= k >> 24; k *= m;
        h *= m; h ^= k;
        i += 4;
    }
    const std::size_t rem = length - i;
    if (rem == 3) h ^= static_cast<std::uint32_t>(data[i + 2]) << 16;
    if (rem >= 2) h ^= static_cast<std::uint32_t>(data[i + 1]) << 8;
    if (rem >= 1) { h ^= data[i]; h *= m; }
    h ^= h >> 13; h *= m; h ^= h >> 15;
    return h;
}

struct BoneMap {
    std::array<std::int16_t, kBoneCount> index{};
    std::vector<BoneEdge> edges;
    std::uint32_t max_index{};
    bool valid{};
};

constexpr std::uint32_t kTextRva = 0x1000;
constexpr std::uint32_t kTextSize = 0x267B140;

constexpr std::uint8_t kPatEntitySystem[] = {0x48,0x8B,0x0D,0,0,0,0,0x48,0x89,0x7C,0x24,0,0x8B,0xFA,0xC1,0xEB};
constexpr std::uint8_t kMaskEntitySystem[] = {0xFF,0xFF,0xFF,0,0,0,0,0xFF,0xFF,0xFF,0xFF,0,0xFF,0xFF,0xFF,0xFF};
constexpr std::uint8_t kPatViewMatrix[] = {0x48,0x8D,0x0D,0,0,0,0,0x48,0xC1,0xE0,0x06,0x48,0x03,0xC1,0xC3};
constexpr std::uint8_t kMaskViewMatrix[] = {0xFF,0xFF,0xFF,0,0,0,0,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};

struct BytePattern {
    const std::uint8_t* bytes;
    const std::uint8_t* mask; // 0xFF = must match, 0x00 = wildcard
    std::size_t size;
    std::size_t disp_offset;
    std::size_t instr_len;
};

template <typename T>
T load_at(const unsigned char* base, std::uint32_t offset) {
    T value{};
    std::memcpy(&value, base + offset, sizeof(T));
    return value;
}

bool read_matrix(const std::array<float, 16>& raw, Mat4& out) {
    float max_abs = 0.f;
    for (const float f : raw) {
        if (!std::isfinite(f)) return false;
        max_abs = std::max(max_abs, std::fabs(f));
    }
    if (max_abs < 1e-3f) return false;
    // Raw matrix is column-major (glm): clip = M * v. project_point() expects
    // row-vector layout, so store the transpose.
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
            out.m[r * 4 + c] = raw[static_cast<std::size_t>(c * 4 + r)];
    return true;
}

class DeadlockGame final : public GameModule {
public:
    const char* name() const override { return "Deadlock (Source 2)"; }

    bool sample(const DmaClient& dma, Snapshot& out) override {
        out = {};
        if (!dma.Connected()) {
            out.status = "DMA not connected";
            return false;
        }
        const DmaInfo& info = dma.Info();
        out.pid = info.pid;
        if (info.pid != pid_ || info.base != main_base_) {
            pid_ = info.pid;
            main_base_ = info.base;
            client_base_ = 0;
            resolved_ = false;
            entity_system_global_ = 0;
            view_matrix_ = 0;
            bone_maps_.clear();
        }
        if (!client_base_) client_base_ = dma.ModuleBase("client.dll");
        if (!client_base_) {
            out.status = "client.dll module base not found";
            return false;
        }
        out.module_base = client_base_;
        if (!resolved_ && !resolve_layout(dma)) {
            out.status = "Deadlock build mismatch (client.dll layout not recognized)";
            return false;
        }
        if (!sample_players(dma, out)) return false;
        out.valid = true;
        return true;
    }

private:
    bool resolve_layout(const DmaClient& dma) {
        const std::uint64_t base = client_base_;
        auto verify_rva = [&]() -> bool {
            const std::uint64_t global = base + kEntitySystemGlobalRva;
            std::uint64_t entity_system{};
            std::array<float, 16> matrix{};
            if (!dma.Read(global, &entity_system, sizeof(entity_system)) || entity_system < 0x10000) return false;
            std::uint64_t vtable{};
            if (!dma.Read(entity_system, &vtable, sizeof(vtable))) return false;
            if (vtable - base != kEntitySystemVtableRva) return false;
            if (!dma.Read(base + kViewMatrixRva, matrix.data(), sizeof(matrix))) return false;
            Mat4 check{};
            if (!read_matrix(matrix, check)) return false;
            entity_system_global_ = global;
            view_matrix_ = base + kViewMatrixRva;
            return true;
        };
        if (verify_rva()) {
            resolved_ = true;
            return true;
        }
        // Fallback for shifted RVAs: unique signature scan inside client.dll .text.
        std::uint64_t entity_global{};
        std::uint64_t matrix_global{};
        const BytePattern entity_pattern{kPatEntitySystem, kMaskEntitySystem, sizeof(kPatEntitySystem), 3, 7};
        const BytePattern matrix_pattern{kPatViewMatrix, kMaskViewMatrix, sizeof(kPatViewMatrix), 3, 7};
        if (!scan_unique(dma, base, kTextRva, kTextSize, entity_pattern, entity_global)) return false;
        if (!scan_unique(dma, base, kTextRva, kTextSize, matrix_pattern, matrix_global)) return false;
        std::uint64_t entity_system{};
        std::uint64_t vtable{};
        std::array<float, 16> matrix{};
        Mat4 check{};
        if (!dma.Read(entity_global, &entity_system, sizeof(entity_system)) || entity_system < 0x10000) return false;
        if (!dma.Read(entity_system, &vtable, sizeof(vtable))) return false;
        if (vtable - base != kEntitySystemVtableRva) return false;
        if (!dma.Read(matrix_global, matrix.data(), sizeof(matrix)) || !read_matrix(matrix, check)) return false;
        entity_system_global_ = entity_global;
        view_matrix_ = matrix_global;
        resolved_ = true;
        return true;
    }

    bool scan_unique(const DmaClient& dma, std::uint64_t base, std::uint32_t rva,
        std::uint32_t size, const BytePattern& pattern, std::uint64_t& target) const {
        constexpr std::uint32_t kChunk = 1u << 20;
        std::vector<unsigned char> buffer(static_cast<std::size_t>(kChunk) + pattern.size);
        std::uint64_t found = 0;
        int hits = 0;
        for (std::uint32_t offset = 0; offset < size; offset += kChunk) {
            const std::uint32_t block = std::min<std::uint32_t>(kChunk, size - offset);
            const std::uint32_t read_size = std::min<std::uint32_t>(
                static_cast<std::uint32_t>(buffer.size()), size - offset);
            if (!dma.Read(base + rva + offset, buffer.data(), read_size)) return false;
            const std::uint32_t limit = block >= pattern.size
                ? block - static_cast<std::uint32_t>(pattern.size) + 1 : 0;
            for (std::uint32_t i = 0; i < limit; ++i) {
                bool match = true;
                for (std::size_t j = 0; j < pattern.size; ++j) {
                    if (pattern.mask[j] && buffer[i + j] != pattern.bytes[j]) { match = false; break; }
                }
                if (!match) continue;
                ++hits;
                if (hits > 1) return false;
                const std::uint64_t va = base + rva + offset + i;
                std::int32_t disp{};
                std::memcpy(&disp, buffer.data() + i + pattern.disp_offset, sizeof(disp));
                found = va + pattern.instr_len + static_cast<std::int64_t>(disp);
            }
        }
        if (hits != 1 || !found) return false;
        target = found;
        return true;
    }

    bool resolve_bone_map(const DmaClient& dma, std::uint64_t cmodel, BoneMap& out) {
        if (cmodel < 0x10000) return false;
        const auto cached = bone_maps_.find(cmodel);
        if (cached != bone_maps_.end()) { out = cached->second; return out.valid; }
        BoneMap map{};
        map.index.fill(-1);
        std::array<unsigned char, 0x18> header{};
        if (dma.Read(cmodel + kOffCModelBoneTable, header.data(), static_cast<std::uint32_t>(header.size()))) {
            const std::uint64_t table = load_at<std::uint64_t>(header.data(), 0x08);
            const std::uint32_t buckets = load_at<std::uint32_t>(header.data(), 0x14);
            if (table >= 0x10000 && buckets >= 16 && buckets <= 1024) {
                std::vector<unsigned char> slots(static_cast<std::size_t>(buckets) * 12);
                if (dma.Read(table, slots.data(), static_cast<std::uint32_t>(slots.size()))) {
                    bool all_found = true;
                    std::uint32_t max_index = 0;
                    for (int n = 0; n < kBoneCount; ++n) {
                        const std::uint32_t hash = murmur2_32(kBoneNames[n]);
                        std::int16_t found = -1;
                        for (std::uint32_t i = 0; i < buckets; ++i) {
                            const unsigned char* slot = slots.data() + static_cast<std::size_t>(i) * 12;
                            const std::uint32_t hash_lo = load_at<std::uint32_t>(slot, 0x00);
                            const std::uint32_t hash_full = load_at<std::uint32_t>(slot, 0x04);
                            if (((hash_lo ^ hash) & 0x3FFFFFFFu) == 0 && hash_full == hash) {
                                const std::uint16_t index = load_at<std::uint16_t>(slot, 0x08);
                                if (index < kMaxBones) found = static_cast<std::int16_t>(index);
                                break;
                            }
                        }
                        if (found < 0) { all_found = false; break; }
                        map.index[static_cast<std::size_t>(n)] = found;
                        max_index = std::max(max_index, static_cast<std::uint32_t>(found));
                    }
                    if (all_found) {
                        map.max_index = max_index;
                        for (const auto& [parent_id, child_id] : kBoneEdges) {
                            const std::int16_t parent = map.index[static_cast<std::size_t>(parent_id)];
                            const std::int16_t child = map.index[static_cast<std::size_t>(child_id)];
                            if (parent >= 0 && child >= 0)
                                map.edges.push_back({static_cast<std::uint16_t>(parent), static_cast<std::uint16_t>(child)});
                        }
                        map.valid = !map.edges.empty();
                    }
                }
            }
        }
        bone_maps_[cmodel] = map;
        out = map;
        return out.valid;
    }

    bool sample_players(const DmaClient& dma, Snapshot& out) {
        // Stage 1: view matrix, entity system pointer and chunk table.
        std::uint64_t entity_system{};
        std::array<std::uint64_t, kChunkCount> chunks{};
        std::array<float, 16> matrix_raw{};
        DmaRequest base_reads[2]{
            {view_matrix_, matrix_raw.data(), static_cast<std::uint32_t>(sizeof(matrix_raw)), 0},
            {0, chunks.data(), static_cast<std::uint32_t>(sizeof(chunks)), 0},
        };
        std::uint64_t system_ptr{};
        if (!dma.Read(entity_system_global_, &system_ptr, sizeof(system_ptr)) || system_ptr < 0x10000) {
            out.status = "CGameEntitySystem pointer unavailable";
            return false;
        }
        entity_system = system_ptr;
        base_reads[1].address = entity_system + kEntitySystemChunks;
        if (!dma.ReadBatch(base_reads, 2)) {
            if (!dma.Read(view_matrix_, matrix_raw.data(), static_cast<std::uint32_t>(sizeof(matrix_raw)))) {
                out.status = "view matrix read failed";
                return false;
            }
            if (!dma.Read(entity_system + kEntitySystemChunks, chunks.data(), static_cast<std::uint32_t>(sizeof(chunks)))) {
                out.status = "entity chunk table read failed";
                return false;
            }
        }
        if (!read_matrix(matrix_raw, out.view_projection)) {
            out.status = "view matrix invalid";
            return false;
        }
        if (!chunks[0]) {
            out.status = "Deadlock: no entities (menu/loading)";
            return true;
        }
        // Stage 2: low 256 identities of chunk 0 (player controllers live in low indices).
        const std::uint32_t identity_bytes = kControllerScanCount * kIdentityStride;
        std::vector<unsigned char> identity_raw(identity_bytes);
        if (!dma.Read(chunks[0], identity_raw.data(), identity_bytes)) {
            out.status = "entity chunk read failed";
            return false;
        }
        struct Candidate { std::uint32_t index; std::uint64_t entity; std::uint64_t vtable; };
        std::vector<Candidate> candidates;
        candidates.reserve(128);
        for (std::uint32_t i = 0; i < kControllerScanCount; ++i) {
            const unsigned char* identity = identity_raw.data() + static_cast<std::size_t>(i) * kIdentityStride;
            const std::uint64_t entity = load_at<std::uint64_t>(identity, 0);
            const std::uint32_t handle = load_at<std::uint32_t>(identity, kIdentityHandle);
            if (entity >= 0x10000 && (handle & kEntityIndexMask) == i)
                candidates.push_back({i, entity, 0});
        }
        if (candidates.empty()) {
            out.status = "Deadlock: no entities (menu/loading)";
            return true;
        }
        {
            std::vector<DmaRequest> reads(candidates.size());
            for (std::size_t i = 0; i < candidates.size(); ++i)
                reads[i] = {candidates[i].entity, &candidates[i].vtable, 8, 0};
            dma.ReadBatch(reads.data(), static_cast<unsigned>(reads.size()));
        }
        // Stage 3: keep controllers and read their state.
        struct Controller {
            std::uint64_t entity{};
            std::uint32_t index{};
            std::uint8_t team{};
            bool local{};
            bool pdg_alive{};
            std::uint32_t hero_id{};
            std::int32_t pdg_health{};
            std::int32_t pdg_max_health{};
            std::uint32_t pawn_handle{};
            std::uint64_t pawn_entity{};
            Vec3 origin{};
            Vec3 view_offset{};
            std::int32_t health{};
            std::int32_t max_health{};
            std::uint8_t life_state{};
            bool pawn_valid{};
            std::uint64_t gsn{};
            std::vector<Vec3> bones;
            std::vector<BoneEdge> edges;
            std::string name;
        };
        std::vector<Controller> controllers;
        for (const auto& c : candidates) {
            if (c.vtable == client_base_ + kPlayerControllerVtableRva) {
                Controller ctrl;
                ctrl.entity = c.entity;
                ctrl.index = c.index;
                controllers.push_back(std::move(ctrl));
            }
        }
        if (controllers.empty()) {
            out.status = "Deadlock: waiting for player controllers";
            return true;
        }
        std::vector<std::array<unsigned char, kCtrlBlockSize>> blocks(controllers.size());
        {
            std::vector<DmaRequest> reads(controllers.size());
            for (std::size_t i = 0; i < controllers.size(); ++i)
                reads[i] = {controllers[i].entity + kCtrlBlockStart, blocks[i].data(), kCtrlBlockSize, 0};
            dma.ReadBatch(reads.data(), static_cast<unsigned>(reads.size()));
        }
        for (std::size_t i = 0; i < controllers.size(); ++i) {
            auto& c = controllers[i];
            const unsigned char* b = blocks[i].data();
            c.team = b[kOffEntityTeam - kCtrlBlockStart];
            c.local = b[kOffCtrlIsLocal - kCtrlBlockStart] != 0;
            const std::uint32_t pawn = load_at<std::uint32_t>(b, kOffCtrlPawn - kCtrlBlockStart);
            const std::uint32_t hero_pawn = load_at<std::uint32_t>(b, kOffCtrlHeroPawn - kCtrlBlockStart);
            c.pawn_handle = (hero_pawn & kEntityIndexMask) ? hero_pawn : pawn;
            c.pdg_max_health = load_at<std::int32_t>(b, kOffCtrlPlayerData + kOffPdgMaxHealth - kCtrlBlockStart);
            c.pdg_health = load_at<std::int32_t>(b, kOffCtrlPlayerData + kOffPdgHealth - kCtrlBlockStart);
            c.pdg_alive = b[kOffCtrlPlayerData + kOffPdgAlive - kCtrlBlockStart] != 0;
            c.hero_id = load_at<std::uint32_t>(b, kOffCtrlPlayerData + kOffPdgHeroId - kCtrlBlockStart);
            const std::uint32_t name_offset = kOffCtrlName - kCtrlBlockStart;
            const char* name = reinterpret_cast<const char*>(b + name_offset);
            const std::size_t max_len = std::min<std::size_t>(63, kCtrlBlockSize - name_offset);
            if (!std::memchr(name, 0, max_len)) name = "";
            for (const char* p = name; *p && c.name.size() < 48; ++p) {
                if (static_cast<unsigned char>(*p) >= 0x20) c.name.push_back(*p);
            }
        }
        // Stage 4: resolve pawn handles through the identity table.
        struct PawnLookup { std::uint64_t entity{0}; };
        std::vector<PawnLookup> lookups(controllers.size());
        {
            std::vector<std::array<unsigned char, 0x18>> identity(controllers.size());
            std::vector<DmaRequest> reads(controllers.size());
            for (std::size_t i = 0; i < controllers.size(); ++i) {
                const std::uint32_t index = controllers[i].pawn_handle & kEntityIndexMask;
                const std::uint64_t chunk = (index > 0) ? chunks[index >> 9] : 0;
                reads[i] = {chunk ? chunk + static_cast<std::uint64_t>(index & 0x1FF) * kIdentityStride : 0,
                    identity[i].data(), 0x18, 0};
            }
            dma.ReadBatch(reads.data(), static_cast<unsigned>(reads.size()));
            for (std::size_t i = 0; i < controllers.size(); ++i) {
                if (reads[i].bytesRead != 0x18) continue;
                const std::uint32_t index = controllers[i].pawn_handle & kEntityIndexMask;
                const std::uint32_t handle = load_at<std::uint32_t>(identity[i].data(), kIdentityHandle);
                if (index == 0 || (handle & kEntityIndexMask) != index) continue;
                const std::uint64_t entity = load_at<std::uint64_t>(identity[i].data(), 0);
                if (entity >= 0x10000) lookups[i].entity = entity;
            }
        }
        // Stage 5: read pawn state.
        struct PawnRaw {
            std::array<unsigned char, kPawnBlockSize> block{};
            std::array<float, 3> view_offset{};
            std::array<float, 3> origin{};
            std::uint64_t vtable{};
            std::uint64_t gsn{};
            std::uint64_t model_handle{};
            std::uint64_t cmodel{};
            std::uint64_t bones_ptr{};
            std::vector<unsigned char> bones_raw{};
            std::uint32_t bone_count{};
        };
        std::vector<PawnRaw> pawn_raw(controllers.size());
        {
            std::vector<DmaRequest> reads;
            reads.reserve(controllers.size() * 5);
            for (std::size_t i = 0; i < controllers.size(); ++i) {
                if (!lookups[i].entity) continue;
                const std::uint64_t pawn = lookups[i].entity;
                reads.push_back({pawn, &pawn_raw[i].vtable, 8, 0});
                reads.push_back({pawn + kPawnBlockStart, pawn_raw[i].block.data(), kPawnBlockSize, 0});
                reads.push_back({pawn + kOffPawnViewOffset, pawn_raw[i].view_offset.data(), 12, 0});
                reads.push_back({pawn + kOffPawnOrigin, pawn_raw[i].origin.data(), 12, 0});
                reads.push_back({pawn + kOffEntityGameSceneNode, &pawn_raw[i].gsn, 8, 0});
            }
            if (!reads.empty()) dma.ReadBatch(reads.data(), static_cast<unsigned>(reads.size()));
            for (std::size_t i = 0; i < controllers.size(); ++i) {
                if (!lookups[i].entity) continue;
                auto& c = controllers[i];
                const auto& raw = pawn_raw[i];
                if (raw.vtable != client_base_ + kPlayerPawnVtableRva) continue;
                c.health = load_at<std::int32_t>(raw.block.data(), kOffPawnHealth - kPawnBlockStart);
                c.max_health = load_at<std::int32_t>(raw.block.data(), kOffPawnMaxHealth - kPawnBlockStart);
                c.life_state = raw.block[kOffPawnLifeState - kPawnBlockStart];
                c.origin = {raw.origin[0], raw.origin[1], raw.origin[2]};
                c.view_offset = {raw.view_offset[0], raw.view_offset[1], raw.view_offset[2]};
                c.gsn = raw.gsn;
                c.pawn_valid = std::isfinite(c.origin.x) && std::isfinite(c.origin.y) && std::isfinite(c.origin.z);
                c.pawn_entity = lookups[i].entity;
            }
        }
        // Stage 5b: skeleton model handle, CModel pointer, bone-name map and bone array.
        {
            std::vector<DmaRequest> reads;
            reads.reserve(controllers.size() * 2);
            for (std::size_t i = 0; i < controllers.size(); ++i) {
                if (!controllers[i].pawn_valid || controllers[i].gsn < 0x10000) continue;
                const std::uint64_t gsn = controllers[i].gsn;
                reads.push_back({gsn + kOffGsnModelState + kOffModelStateModelHandle, &pawn_raw[i].model_handle, 8, 0});
                reads.push_back({gsn + kOffGsnModelState + kOffModelStateBones, &pawn_raw[i].bones_ptr, 8, 0});
            }
            if (!reads.empty()) dma.ReadBatch(reads.data(), static_cast<unsigned>(reads.size()));
            std::vector<DmaRequest> cmodel_reads;
            cmodel_reads.reserve(controllers.size());
            for (std::size_t i = 0; i < controllers.size(); ++i) {
                if (!controllers[i].pawn_valid || pawn_raw[i].model_handle < 0x10000) continue;
                cmodel_reads.push_back({pawn_raw[i].model_handle, &pawn_raw[i].cmodel, 8, 0});
            }
            if (!cmodel_reads.empty()) dma.ReadBatch(cmodel_reads.data(), static_cast<unsigned>(cmodel_reads.size()));
            std::vector<DmaRequest> bone_reads;
            bone_reads.reserve(controllers.size());
            for (std::size_t i = 0; i < controllers.size(); ++i) {
                auto& c = controllers[i];
                if (!c.pawn_valid || pawn_raw[i].bones_ptr < 0x10000) continue;
                BoneMap map{};
                if (!resolve_bone_map(dma, pawn_raw[i].cmodel, map)) continue;
                const std::uint32_t count = std::min<std::uint32_t>(map.max_index + 1, kMaxBones);
                const std::uint32_t size = count * kBoneStride;
                pawn_raw[i].bone_count = count;
                pawn_raw[i].bones_raw.resize(size);
                bone_reads.push_back({pawn_raw[i].bones_ptr, pawn_raw[i].bones_raw.data(), size, 0});
                c.edges = map.edges;
            }
            if (!bone_reads.empty()) dma.ReadBatch(bone_reads.data(), static_cast<unsigned>(bone_reads.size()));
            for (std::size_t i = 0; i < controllers.size(); ++i) {
                auto& c = controllers[i];
                if (!c.pawn_valid || pawn_raw[i].bones_raw.empty()) continue;
                const std::uint32_t count = pawn_raw[i].bone_count;
                c.bones.assign(count, {});
                bool any = false;
                for (std::uint32_t b = 0; b < count; ++b) {
                    const unsigned char* p = pawn_raw[i].bones_raw.data() + static_cast<std::size_t>(b) * kBoneStride;
                    Vec3 v{};
                    std::memcpy(&v.x, p, 4); std::memcpy(&v.y, p + 4, 4); std::memcpy(&v.z, p + 8, 4);
                    const bool finite = std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
                    c.bones[b] = finite ? v : Vec3{};
                    if (finite && (std::fabs(v.x) > 1e-3f || std::fabs(v.y) > 1e-3f || std::fabs(v.z) > 1e-3f)) any = true;
                }
                if (!any) { c.bones.clear(); c.edges.clear(); continue; }
                BoneMap map{};
                if (resolve_bone_map(dma, pawn_raw[i].cmodel, map)) {
                    const std::int16_t neck_idx = map.index[kBoneNeck];
                    const std::int16_t head_idx = map.index[kBoneHead];
                    if (neck_idx >= 0 && head_idx >= 0 &&
                        static_cast<std::size_t>(neck_idx) < c.bones.size() &&
                        static_cast<std::size_t>(head_idx) < c.bones.size()) {
                        const Vec3 neck = c.bones[static_cast<std::size_t>(neck_idx)];
                        const Vec3 head = c.bones[static_cast<std::size_t>(head_idx)];
                        const Vec3 top{head.x + (head.x - neck.x) * 0.35f,
                                       head.y + (head.y - neck.y) * 0.35f,
                                       head.z + (head.z - neck.z) * 0.35f};
                        c.bones.push_back(top);
                        c.edges.push_back({static_cast<std::uint16_t>(head_idx), static_cast<std::uint16_t>(c.bones.size() - 1)});
                    }
                }
            }
        }
        // Stage 6: build snapshot.
        Vec3 local_position{};
        bool have_local = false;
        std::uint8_t local_team = 0;
        std::string local_name;
        for (const auto& c : controllers) {
            if (c.local && c.pawn_valid) {
                have_local = true;
                local_position = c.origin;
                local_team = c.team;
                local_name = c.name;
                break;
            }
        }
        if (!have_local) {
            for (const auto& c : controllers) {
                if (c.local) { local_team = c.team; local_name = c.name; break; }
            }
        }
        out.local_position = local_position;
        for (const auto& c : controllers) {
            if (!c.pawn_valid || c.pawn_entity == 0) continue;
            if (c.health <= 0 && !c.pdg_alive) continue;
            const bool alive = c.pdg_alive && c.life_state == 0 && c.health > 0;
            Entity e;
            e.kind = EntityKind::Player;
            e.name = c.name.empty() ? ("entity " + std::to_string(c.index)) : c.name;
            e.feet = c.origin;
            const float eye_height = (c.view_offset.z >= 20.f && c.view_offset.z <= 180.f) ? c.view_offset.z : 78.f;
            e.head = {c.origin.x, c.origin.y, c.origin.z + eye_height + 8.f};
            const float max_health = static_cast<float>(c.max_health > 0 ? c.max_health : c.pdg_max_health);
            e.max_health = max_health > 0.f ? max_health : 100.f;
            e.health = static_cast<float>(std::max(c.health, 0));
            e.alive = alive;
            e.local = c.local;
            if (have_local) e.distance = distance_3d(local_position, c.origin) * kUnitsToMeters;
            e.color = (have_local && c.team != local_team) ? std::array<float, 3>{1.0f, 0.38f, 0.38f}
                                                           : std::array<float, 3>{0.35f, 1.0f, 0.50f};
            e.bones = c.bones;
            e.skeleton_edges = c.edges;
            out.entities.push_back(std::move(e));
        }
        std::size_t pawn_ok = 0, skeleton_ok = 0;
        for (const auto& c : controllers) {
            if (c.pawn_valid) ++pawn_ok;
            if (c.pawn_valid && !c.edges.empty()) ++skeleton_ok;
        }
        char status[288]{};
        if (have_local)
            std::snprintf(status, sizeof(status), "Deadlock: %zu players (ctrl=%zu pawns=%zu skel=%zu local %s)",
                out.entities.size(), controllers.size(), pawn_ok, skeleton_ok, local_name.c_str());
        else
            std::snprintf(status, sizeof(status), "Deadlock: %zu players (ctrl=%zu pawns=%zu skel=%zu local not found)",
                out.entities.size(), controllers.size(), pawn_ok, skeleton_ok);
        out.status = status;
        return true;
    }

    std::uint32_t pid_{};
    std::uint64_t main_base_{};
    std::uint64_t client_base_{};
    std::uint64_t entity_system_global_{};
    std::uint64_t view_matrix_{};
    bool resolved_{};
    std::unordered_map<std::uint64_t, BoneMap> bone_maps_;
};

} // namespace

std::unique_ptr<GameModule> create_deadlock_game() {
    return std::make_unique<DeadlockGame>();
}

} // namespace base
