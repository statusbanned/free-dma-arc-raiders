#pragma once
#include <cstdint>

// C++20, Windows x64, BasePanel: ARC Raiders (PioneerGame.exe) live offsets.
// Verified through ntExplorer/DMA against build pioneer_2.10.x-CL-1479628
// (PioneerGame.exe image size 0x12AEC000, module base 0x140000000).
// See docs/arc-raiders.md for the evidence for each value.

namespace Offsets {

namespace Live {
    constexpr std::uint32_t LevelCollections = 0x320;
    constexpr std::uint32_t PersistentLevelInCollection = 0x20;
    constexpr std::uint32_t ActorArray = 0x110;
    constexpr std::uint32_t ActorCount = 0x118;
    constexpr std::uint32_t RootComponent = 0x258;
    constexpr std::uint32_t Owner = 0x1E0;
    constexpr std::uint32_t InputComponent = 0x200;
    constexpr std::uint32_t PawnPlayerState = 0x3F8;
    constexpr std::uint32_t PawnController = 0x408;
    constexpr std::uint32_t PlayerControllerPawn = 0x428;
    constexpr std::uint32_t PlayerControllerPlayerState = 0x408;
    constexpr std::uint32_t PlayerControllerControlRotation = 0x440;
    constexpr std::uint32_t CharacterMesh = 0x458;
    constexpr std::uint32_t CharacterMovement = 0x460;
    constexpr std::uint32_t CharacterCapsule = 0x468;
    constexpr std::uint32_t HealthComponent = 0xD70;
    constexpr std::uint32_t TeamId = 0x812;
    constexpr std::uint32_t PlayerNamePrivate = 0x470;
    constexpr std::uint32_t PlayerPawnPrivate = 0x450;
    constexpr std::uint32_t PlayerStatus = 0x510;
    constexpr std::uint32_t PioneerCharacter = 0x528;
    constexpr std::uint32_t CurrentPawn = 0x530;
    constexpr std::uint32_t HealthCachedHealth = 0x490;
    constexpr std::uint32_t HealthMaxHealth = 0x360;
    constexpr std::uint32_t HealthArmorHealth = 0x1B0;
    constexpr std::uint32_t HealthArmorMax = 0x1B8;
    constexpr std::uint32_t SceneComponentToWorld = 0x300;
    constexpr std::uint32_t SkeletalMesh = 0x6F0;
    constexpr std::uint32_t SkinnedAsset = 0x6F8;
    constexpr std::uint32_t BoneSpaceTransforms = 0xB08;
    constexpr std::uint32_t SkeletonPtrInSkeletalMesh = 0x188;
    constexpr std::uint32_t RefBoneInfo = 0xC8;
    constexpr std::uint32_t MeshBoneInfoStride = 0x0C;
    constexpr std::uint32_t MeshBoneParent = 0x08;
    constexpr std::uint32_t CameraPCOwner = 0x450;
    constexpr std::uint32_t CameraTransformComponent = 0x458;
    constexpr std::uint32_t CameraViewTarget = 0x4E0;
    constexpr std::uint32_t CameraPOVLocation = 0x500;
    constexpr std::uint32_t CameraPOVRotation = 0x528;
    constexpr std::uint32_t CameraPOVFOV = 0x550;
    constexpr std::uint32_t GameInstanceLocalPlayers = 0x168;
    constexpr std::uint32_t LocalPlayerController = 0xA0;
    constexpr std::uint32_t ConstructableIsDestroyed = 0x1240;
}

namespace UWorld {
    constexpr std::uint64_t LevelCollections = 0x320;
    constexpr std::uint64_t OwningGameInstance = 0x348; // null on streamed PracticeRange world
    constexpr std::uint64_t GameState = 0x2E0;
}

namespace ULevel {
    constexpr std::uint64_t Actors = 0x110;
    constexpr std::uint64_t ActorCount = 0x118;
}

namespace LevelCollection {
    constexpr std::uint64_t PersistentLevel = 0x20;
    constexpr std::uint64_t GameState = 0x08;
    // TArray<TObjectPtr<ULevel>> Levels: Data at +0x28, Count u32 at +0x30, Max u32 at +0x34;
    // entries are 16 bytes (pointer + serial/handle) on live CL-1479628 (4 levels in Practice Range).
    constexpr std::uint64_t Levels = 0x28;
    constexpr std::uint64_t LevelsCount = 0x30;
    constexpr std::uint64_t LevelStride = 0x10;
    constexpr std::uint64_t StructStride = 0x78;
}

namespace AActor {
    constexpr std::uint64_t RootComponent = 0x258;
    constexpr std::uint64_t Owner = 0x1E0;
    constexpr std::uint64_t InputComponent = 0x200;
}

namespace USceneComponent {
    constexpr std::uint64_t ComponentToWorld = 0x300;
}

namespace AController {
    constexpr std::uint64_t PlayerState = 0x408;
    constexpr std::uint64_t Character = 0x420;
    constexpr std::uint64_t Pawn = 0x428;
    constexpr std::uint64_t ControlRotation = 0x440;
}

namespace APawn {
    constexpr std::uint64_t PlayerState = 0x3F8;
    constexpr std::uint64_t Controller = 0x408;
    constexpr std::uint64_t PreviousController = 0x410;
}

namespace ACharacter {
    constexpr std::uint64_t Mesh = 0x458;
    constexpr std::uint64_t CharacterMovement = 0x460;
    constexpr std::uint64_t CapsuleComponent = 0x468;
}

namespace AEmbarkCharacterBase {
    constexpr std::uint64_t TeamId = 0x812;
}

namespace APioneerPlayerCharacter {
    constexpr std::uint64_t HealthComponent = 0xD70;
    constexpr std::uint64_t InventoryComponent = 0xCB0;
}

namespace APioneerConstructablePawn {
    constexpr std::uint64_t bIsDestroyed = 0x1240;
}

namespace ContainerActor {
    // BP_SocketContainer*/BP_SalvageContainer*/BP_BuriedDetectableItem*:
    // +0xC00 = double LastOpenedTime (-1.0 closed, match/server time when opened;
    // observed opened values 164.5, 275.733, 1760.433), +0xC08 = u64 marker == 1.
    // Layout guard: marker == 1 and time is -1.0 or a sane positive value.
    // Other storage classes (RaiderCache/ARCHusk/Probe/ARC_CargoShip) differ.
    constexpr std::uint64_t OpenTime = 0xC00;
    constexpr std::uint64_t OpenMarker = 0xC08;
}

namespace BP_PickupBase {
    // UItemDataAsset* on dropped/pickup actors (live PID 13984: LightAmmo, DuctTape, OldBook).
    constexpr std::uint64_t ItemDataAsset = 0x4E8;
}

namespace APlayerCameraManager {
    constexpr std::uint64_t PCOwner = 0x450;
    constexpr std::uint64_t TransformComponent = 0x458;
    constexpr std::uint64_t ViewTarget = 0x4E0;
    // FMinimalViewInfo inside ViewTarget starts at ViewTarget + 0x10:
    // POV.Location at +0x20, Rotation at +0x48, FOV at +0x70.
    constexpr std::uint64_t POVLocation = 0x500;
    constexpr std::uint64_t POVRotation = 0x528;
    constexpr std::uint64_t POVFOV = 0x550;
}

namespace APlayerState {
    constexpr std::uint64_t PawnPrivate = 0x450;
    constexpr std::uint64_t PlayerNamePrivate = 0x470;
}

namespace APioneerPlayerState {
    constexpr std::uint64_t PlayerStatus = 0x510;
    constexpr std::uint64_t PioneerCharacter = 0x528;
    constexpr std::uint64_t CurrentPawn = 0x530;
}

namespace UHealthComponent {
    constexpr std::uint64_t Armor = 0x1B0;          // FArmorSlot current shield (double)
    constexpr std::uint64_t ArmorMax = 0x1B8;       // FArmorSlot max shield capacity (double, live 40/70/90)
    constexpr std::uint64_t MaxHealth = 0x360;
    constexpr std::uint64_t MaxDBNOHealth = 0x368;
    constexpr std::uint64_t CachedHealth = 0x490;
}

namespace USkeletalMeshComponent {
    constexpr std::uint64_t ComponentToWorld = 0x300;          // USceneComponent
    constexpr std::uint64_t LastRenderTime = 0x470;            // float; idle default -1000, rendered 726.177 in heap snapshot
    constexpr std::uint64_t LastRenderTimeOnScreen = 0x474;    // float; equals LastRenderTime while rendered on screen
    constexpr std::uint64_t SkeletalMesh = 0x6F0;
    constexpr std::uint64_t SkinnedAsset = 0x6F8;
    constexpr std::uint64_t CachedBoneSpaceTransforms = 0xB08; // TArray<FTransform>, 97 bones live
    constexpr std::uint64_t CachedComponentSpaceTransforms = 0xB98; // empty on live CL-1479628
}

namespace USkeletalMesh {
    constexpr std::uint64_t Skeleton = 0x188;
}

namespace USkeleton {
    constexpr std::uint64_t RefBoneInfo = 0xC8;
}

namespace FMeshBoneInfo {
    constexpr std::uint64_t Stride = 0x0C;
    constexpr std::uint64_t ParentIndex = 0x08;
}

namespace UGameInstance {
    constexpr std::uint64_t LocalPlayers = 0x168;
}

namespace ULocalPlayer {
    constexpr std::uint64_t PlayerController = 0xA0;
}

} // namespace Offsets
