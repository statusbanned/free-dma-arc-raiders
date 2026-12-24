#pragma once
#include <string>
#include <cstdint>
#include <vector>
#include <unordered_map>
#include <utility>

// Unreal Engine structures
struct FVector {
    double X;
    double Y;
    double Z;
};

struct FRotator {
    double Pitch;
    double Yaw;
    double Roll;
};

struct FQuat {
    double x;
    double y;
    double z;
    double w;
};

struct FString {
    uintptr_t Data;
    int32_t Count;
    int32_t Max;
};

struct FTransform {
    FQuat Rotation;
    FVector Translation;
    char pad_0038[8];
    FVector Scale;
    char pad_0058[8];
};

// Loot system
enum class LootType : uint8_t {
    None = 0,
    EventLoot = 1,
    Container = 2
};

// Player state status (PioneerPlayerState)
enum class EPlayerStateStatus : uint8_t {
    Alive = 0x0,
    DBNO = 0x1,       // Down But Not Out
    Crabbed = 0x2,
    Dead = 0x3,
    Defeated = 0x4,
    EPlayerStateStatus_MAX = 0x5
};

inline bool IsPlayerDead(uint8_t status) {
    return status == static_cast<uint8_t>(EPlayerStateStatus::Dead) ||
           status == static_cast<uint8_t>(EPlayerStateStatus::Defeated);
}

struct LootInfo {
    uint64_t ActorAddress;
    FVector Location;
    LootType Type;
    uint8_t LootState;
    bool HasBeenOpened;
    float Distance;
    bool IsValid;

    LootInfo()
        : ActorAddress(0)
        , Location{ 0, 0, 0 }
        , Type(LootType::None)
        , LootState(0)
        , HasBeenOpened(false)
        , Distance(0.0f)
        , IsValid(false)
    {
    }
};

// ARC (enemy AI) entity – name + position for ESP
struct ArcInfo {
    uint64_t actorAddress = 0;
    FVector position = { 0, 0, 0 };
    std::string typeName;
    int typeIndex = -1;
    bool isValid = false;
    bool isDestroyed = false;
};

// Player data
// Player data
struct PlayerData {
    uint64_t actor;
    uint64_t mesh;
    uint64_t playerState;
    float health;
    float maxHealth;
    float armor;
    float maxArmor;
    FVector relativeLocation;
    FRotator relativeRotation;
    std::string name;
    uint8_t EPlayerStateStatus;
    uint64_t boneBase;
    bool isVisible;
    uint8_t TeamId;
    // Weapon ESP: pawn -> InventoryComponent -> LocalCurrentItemActors[0] -> Level
    std::string weaponName;   // optional display name (empty if not resolved)
    int32_t weaponLevel = -1; // -1 = none/unknown, else level from item +0x478
    // Same-frame bone world positions (filled in game thread with camera) so ESP stays solid when moving screen
    std::unordered_map<int, FVector> skeletonBoneWorldPositions;
    // Parent→child edges from RefBoneInfo (draw topology matches game skeleton)
    std::vector<std::pair<int, int>> skeletonBoneLinks;
};

// Actor info
struct ActorInfo {
    uint64_t ActorAddress;
    std::string Name;
    FVector RelativeLocation;
    FVector AbsoluteLocation;
    int32_t TeamID;
    float Health;
};

// Unreal Engine array
struct TArray {
    uintptr_t Data;
    int32_t Count;
    int32_t Max;
};

// Bone indices - matching your BoneIndex enum in main.cpp
enum BoneIndex {
    BONE_ROOT = 0,
    BONE_PELVIS = 1,
    BONE_SPINE_01 = 2,
    BONE_SPINE_02 = 3,
    BONE_SPINE_03 = 4,
    BONE_NECK_01 = 5,
    BONE_NECK_02 = 6,
    BONE_HEAD = 7,
    BONE_CLAVICLE_L = 8,
    BONE_UPPERARM_L = 9,
    BONE_LOWERARM_L = 10,
    BONE_HAND_L = 11,
    BONE_CLAVICLE_R = 42,
    BONE_UPPERARM_R = 43,
    BONE_LOWERARM_R = 44,
    BONE_HAND_R = 45,
    BONE_THIGH_L = 65,
    BONE_CALF_L = 66,
    BONE_FOOT_L = 67,
    BONE_BALL_L = 68,
    BONE_THIGH_R = 69,
    BONE_CALF_R = 70,
    BONE_FOOT_R = 71,
    BONE_BALL_R = 72
};

// Required bones for skeleton (matching g_SkeletonConnections)
constexpr int REQUIRED_BONE_INDICES[] = {
    BONE_ROOT,
    BONE_PELVIS,
    BONE_SPINE_01,
    BONE_SPINE_02,
    BONE_SPINE_03,
    BONE_NECK_01,
    BONE_NECK_02,
    BONE_HEAD,
    BONE_CLAVICLE_L,
    BONE_UPPERARM_L,
    BONE_LOWERARM_L,
    BONE_HAND_L,
    BONE_CLAVICLE_R,
    BONE_UPPERARM_R,
    BONE_LOWERARM_R,
    BONE_HAND_R,
    BONE_THIGH_L,
    BONE_CALF_L,
    BONE_FOOT_L,
    BONE_BALL_L,
    BONE_THIGH_R,
    BONE_CALF_R,
    BONE_FOOT_R,
    BONE_BALL_R
};

constexpr int REQUIRED_BONE_COUNT = sizeof(REQUIRED_BONE_INDICES) / sizeof(REQUIRED_BONE_INDICES[0]);

// Helper function to get required bones vector
inline std::vector<int> GetRequiredBones() {
    return std::vector<int>(
        REQUIRED_BONE_INDICES,
        REQUIRED_BONE_INDICES + REQUIRED_BONE_COUNT
    );
}
