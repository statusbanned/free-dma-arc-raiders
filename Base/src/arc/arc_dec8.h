#pragma once
#include <cstdint>

// C++20, Windows x64, BasePanel: ARC Raiders (PioneerGame.exe) CL-1479628 constants.
// File name is retained from the earlier Dec-8 port; all values below belong to
// pioneer_2.10.x-CL-1479628 (PioneerGame image size 0x12AEC000), verified live.
// Update this block when a patch changes the UEDumper-derived decryption inputs.

namespace ArcLive {

constexpr char kProcessName[] = "PioneerGame.exe";
constexpr std::uint64_t kImageSize = 0x12AEC000ULL;
constexpr std::uint64_t kModuleBase = 0x140000000ULL;
constexpr std::uint64_t kWorldVtable = 0x14CB60520ULL; // UWorld C++ vtable, live hit
constexpr std::uint64_t WorldVtable = kWorldVtable;

// --- UObject encrypted slots (new_UEDumper.lua Dec-16 schema) ---
constexpr std::uint64_t kUObjectSlotsXor = 0xDD5591F5F36C6A1FULL;
constexpr std::uint64_t kUObjectSlotMarker = 0x48F7991B3951F0B8ULL;
constexpr std::uint32_t kUObjectSlotBase = 0x20;
constexpr std::uint32_t kUObjectSlotStride = 0x20;
constexpr std::uint32_t kUObjectClassOffset = 0x60;
constexpr std::uint32_t kUObjectOuterOffset = 0x80;
constexpr std::uint32_t kUObjectNameOffset = 0x20;

// --- GObjects.Address decrypt inputs (static module .data) ---
constexpr std::uint64_t kGObjectsInput0Rva = 0xF80A440ULL;
constexpr std::uint64_t kGObjectsInput1Rva = 0xF80A448ULL;
constexpr std::uint64_t kGObjectsInput2Rva = 0xF80A480ULL;
constexpr std::uint64_t kGObjectsInput3Rva = 0xF80A488ULL;
constexpr std::uint64_t kGObjectsObjectsXor = 0x6A70B3A200000000ULL;
constexpr std::uint32_t kGObjectsCountXor = 0x4A959488u;
constexpr std::uint32_t kGObjectsItemsPerChunk = 0x10000u;
constexpr std::uint32_t kGObjectsItemStride = 24u;
// GObjects header offset inside its low private 64 KiB region (0x4C7C1D30 -> base 0x4C7C0000;
// relaunch PID 15908 -> 0x4BD41D30, base 0x4BD40000). Verified live CL-1479628.
constexpr std::uint64_t kGObjectsRegionOffset = 0x1D30ULL;
constexpr std::uint32_t kMaxStreamingLevelActors = 400u;
constexpr std::uint32_t kMinStreamingLevelActors = 21u; // skip 1-20 actor helper sublevels
constexpr std::uint32_t kGObjectsMaxElements = 8000000u;
constexpr std::uint32_t kGObjectsMaxChunks = 128u;
constexpr std::uint32_t kGObjectsObjectPointerOffset = 8u;
constexpr std::uint32_t kGObjectsObjectsOffset = 0x20u;
constexpr std::uint32_t kGObjectsNumElementsOffset = 0x14u;

// --- FName / GNames pool decrypt (fname_live.py / new_UEDumper.lua) ---
constexpr std::uint64_t kNamePoolRva = 0xF53ADC0ULL;
constexpr std::uint64_t kNamePoolFlagRva = 0xF53AD98ULL;
constexpr std::uint64_t kNameHashSeed = 0x8E586CA9464EA642ULL;
constexpr std::uint64_t kNameRollAnchorConst = 0xF1DC2E7ULL;
constexpr std::uint64_t kNameNarrowKeyTableRvaLow = 0xF13F1BBULL; // combined with base+0x2C809A
constexpr std::uint64_t kNameNarrowKeyBaseRva = 0x2C809AULL;
constexpr std::uint64_t kNameWideKeyTableRva = 0xF40725CULL;

// --- PlayerNamePrivate (FObfuscatedString, PS+0x470) ---
constexpr std::uint32_t kPlayerNameFnv = 0x01000193u;
constexpr std::uint32_t kPlayerNameAdd = 0x5E7A8FC5u;
constexpr unsigned kPlayerNameRot = 27u;

// --- Live gameplay layout (also documented in offsets.h) ---
namespace Game {
    constexpr std::uint64_t WorldVtable = kWorldVtable;
    constexpr std::uint32_t LevelCollections = 0x320;
    constexpr std::uint32_t PersistentLevelInCollection = 0x20;
    constexpr std::uint32_t LevelActors = 0x110;
    constexpr std::uint32_t LevelActorCount = 0x118;
    constexpr std::uint32_t RootComponent = 0x258;
    constexpr std::uint32_t PlayerStateOnPawn = 0x3F8;
    constexpr std::uint32_t PawnOnController = 0x428;
    constexpr std::uint32_t PlayerStateOnController = 0x408;
    constexpr std::uint32_t MeshOnCharacter = 0x458;
    constexpr std::uint32_t HealthOnPioneerCharacter = 0xD70;
    constexpr std::uint32_t TeamId = 0x812;
    constexpr std::uint32_t PlayerStatus = 0x510;
    constexpr std::uint32_t PlayerNamePrivate = 0x470;
    constexpr std::uint32_t SceneComponentToWorld = 0x300;
    constexpr std::uint32_t MeshBoneSpaceTransforms = 0xB08;
    constexpr std::uint32_t SkeletalMeshPtr = 0x6F0;
    constexpr std::uint32_t SkeletonPtr = 0x188;
    constexpr std::uint32_t RefBoneInfo = 0xC8;
    constexpr std::uint32_t MeshBoneInfoStride = 0x0C;
    constexpr std::uint32_t MeshBoneParent = 0x08;
    constexpr std::uint32_t HealthCachedHealth = 0x490;
    constexpr std::uint32_t HealthMaxHealth = 0x360;
    constexpr std::uint32_t CameraPOVLocation = 0x500;
    constexpr std::uint32_t CameraPOVRotation = 0x528;
    constexpr std::uint32_t CameraPOVFOV = 0x550;
    constexpr std::uint32_t ConstructableDestroyed = 0x1240;
}

} // namespace ArcLive
