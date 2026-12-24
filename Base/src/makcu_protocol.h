// C++20, Windows x64, BasePanel: MAKCU serial protocol command formatting.
#pragma once
#include <algorithm>
#include <cstdio>
#include <string>

namespace base {

// MAKCU's text protocol uses CRLF-terminated commands; positive x moves right,
// positive y moves down, both relative and limited to the signed 16-bit range.
enum class MakcuCommand : int { Move = 0, MoveNow = 1 };

inline const char* makcu_command_name(MakcuCommand command) {
    return command == MakcuCommand::MoveNow ? "km.move_now" : "km.move";
}

inline std::string format_makcu_move(MakcuCommand command, int dx, int dy) {
    dx = std::clamp(dx, -32767, 32767);
    dy = std::clamp(dy, -32767, 32767);
    char text[64]{};
    std::snprintf(text, sizeof(text), "%s(%d,%d)\r\n", makcu_command_name(command), dx, dy);
    return text;
}

} // namespace base
