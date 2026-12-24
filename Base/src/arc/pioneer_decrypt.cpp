// C++20, Windows x64, BasePanel: ARC Raiders (PioneerGame.exe CL-1479628) wrappers.
#include "pioneer_decrypt.h"
#include "decrypt.h"

namespace PioneerDecrypt {

void ResetForNewProcess() {
    arc_live::reset_caches();
}

std::uint32_t ComparisonIndex(std::uint64_t object) {
    // New slot layout carries FName index in the high 32 bits after XOR G.
    if (!arc_live::is_user_pointer(object)) return 0;
    const std::string name = arc_live::object_name(object);
    return name.empty() ? 0u : 1u;
}

std::string FNameToString(std::uint32_t comparisonIndex) {
    return arc_live::fname_string(comparisonIndex);
}

std::string ObjectName(std::uint64_t object) {
    return arc_live::object_name(object);
}

std::uint64_t ClassPointer(std::uint64_t object) {
    return arc_live::object_class(object);
}

std::string ClassName(std::uint64_t object) {
    return arc_live::class_name(object);
}

std::string DecodePlayerName(std::uint64_t playerState, std::uint64_t nameFieldOff) {
    return arc_live::decode_player_name(playerState, nameFieldOff);
}

} // namespace PioneerDecrypt
