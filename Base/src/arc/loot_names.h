// C++20, Windows x64, BasePanel: Russian display names for loot items and container/category names.
#pragma once
#include <string>

namespace base {
// Returns the Russian display name for a loot label/category, or the original text
// when russian is false or no translation exists. custom_items.json stays unchanged.
std::string loot_localized(const std::string& text, bool russian);
}
