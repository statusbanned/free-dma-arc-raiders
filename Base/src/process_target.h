// C++20, Windows x64, BasePanel: DMA target process name validation.
#pragma once
#include <cctype>
#include <cstddef>
#include <cstdio>

namespace base {

inline bool process_name_equals(const char* left, const char* right) {
    if (!left || !right) return false;
    while (*left && *right) {
        if (std::tolower(static_cast<unsigned char>(*left)) !=
            std::tolower(static_cast<unsigned char>(*right))) return false;
        ++left;
        ++right;
    }
    return *left == 0 && *right == 0;
}

// Rewrites a stale UI/panel.ini process name to the module's required target.
inline bool enforce_process_name(char* name, std::size_t capacity, const char* required) {
    if (!name || !capacity || !required || !*required) return false;
    if (process_name_equals(name, required)) return false;
    std::snprintf(name, capacity, "%s", required);
    return true;
}

} // namespace base
