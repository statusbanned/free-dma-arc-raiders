// C++20, Windows x64, BasePanel: loot layout catalog (custom_items.json) with editing/persistence.
#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace base {

// Own JSON schema: "arc_panel_loot_layout" (groups -> categories -> entries).
struct CustomBigClass {
    int id{};
    std::string key;
    std::string name;
};

struct CustomMiniClass {
    int id{};
    int big_class_id{};
    int big_index{-1};
    std::string key;
    std::string name;
    std::array<float, 3> color{1.f, 1.f, 1.f};
    float distance{500.f};
};

struct CustomEspItem {
    int big_class_id{};
    int mini_class_id{};
    int mini_index{-1};
    int find_type{0}; // 0 = exact/full, 1 = contains/substring
    bool is_draw{false};
    bool match_by_class{true}; // true: actor UClass, false: pickup item name
    std::string object_name;
    std::string show_name;
    std::string normalized_object_name;
};

struct CustomItemsConfig {
    bool loaded{};
    int button_width{180};
    std::uint64_t revision{1};
    std::vector<CustomBigClass> big_classes;
    std::vector<CustomMiniClass> mini_classes;
    std::vector<CustomEspItem> items;

    // Returns indices into items matching this actor.
    std::vector<int> match_actor(const std::string& class_name,
        const std::string& item_display_name = {}, const std::string& item_asset_name = {}) const;
    // True when the item belongs to the "storage" group (Containers: crates,
    // lockers, caches, salvage containers, etc.).
    bool item_is_container(int item_index) const;
};

CustomItemsConfig& custom_items();
bool parse_custom_items_json(const std::string& text, CustomItemsConfig& out);
bool load_custom_items(const std::filesystem::path& path);
bool save_custom_items(const std::filesystem::path& path, const CustomItemsConfig& cfg);

// Rebuilds internal links (big_index/mini_index/normalized names) and bumps revision.
void normalize_custom_items(CustomItemsConfig& cfg);

// Editor helpers. Category indices refer to big_classes; mini_index to mini_classes;
// item_index to items. Return new index or -1 on invalid/duplicate input.
int add_big_class(CustomItemsConfig& cfg, const std::string& name);
int add_mini_class(CustomItemsConfig& cfg, int big_index, const std::string& name);
int add_esp_item(CustomItemsConfig& cfg, int big_index, int mini_index,
    const std::string& object_name, const std::string& show_name,
    int find_type, bool is_draw = true);
bool delete_big_class(CustomItemsConfig& cfg, int big_index);
bool delete_mini_class(CustomItemsConfig& cfg, int mini_index);
bool delete_esp_item(CustomItemsConfig& cfg, int item_index);

} // namespace base
