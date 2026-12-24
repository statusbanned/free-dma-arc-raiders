#pragma once
#include <cctype>
#include <cstring>
#include <string>

// Item data asset object name (DA_Item_Salvage_OldBook) -> readable label (Old Book).
inline std::string ItemAssetDisplayName(const std::string& asset_name) {
    constexpr const char* kAssetPrefix = "DA_Item_";
    std::string raw = asset_name;
    if (raw.rfind(kAssetPrefix, 0) == 0) raw.erase(0, std::strlen(kAssetPrefix));
    for (const char* prefix : {"Salvage_", "Weapon_"}) {
        const std::size_t n = std::strlen(prefix);
        if (raw.size() > n && raw.compare(0, n, prefix) == 0) {
            raw.erase(0, n);
            break;
        }
    }
    std::string out;
    out.reserve(raw.size() + 8);
    for (std::size_t i = 0; i < raw.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(raw[i]);
        if (c == '_') {
            if (!out.empty() && out.back() != ' ') out.push_back(' ');
            continue;
        }
        if (i > 0) {
            const unsigned char prev = static_cast<unsigned char>(raw[i - 1]);
            const unsigned char next = i + 1 < raw.size()
                ? static_cast<unsigned char>(raw[i + 1]) : 0;
            const bool lower_to_upper = std::islower(prev) && std::isupper(c);
            const bool acronym_end = std::isupper(prev) && std::isupper(c) && next && std::islower(next);
            const bool digit_after_alpha = std::isalpha(prev) && std::isdigit(c);
            if ((lower_to_upper || acronym_end || digit_after_alpha) &&
                !out.empty() && out.back() != ' ')
                out.push_back(' ');
        }
        out.push_back(static_cast<char>(c));
    }
    return out;
}

// ARC (enemy AI) classification by actor FName
struct ArcTypeInfo { int index; std::string name; };

inline ArcTypeInfo ClassifyArcActor(const std::string& fname) {
    // Practice Range target dummy blueprint: render it as the Wasp ARC type.
    if (fname.find("BP_DummyDrone_C") != std::string::npos) return { 0, "Wasp" };
    if (fname.find("C_ChonkPlatform_Mortar") != std::string::npos) return { 10, "Bombardier" };
    if (fname.find("C_LightDrone_Elite")     != std::string::npos) return {  1, "Hornet" };
    if (fname.find("C_EliteDrone_Flamethrower") != std::string::npos) return { 17, "Firefly" };
    if (fname.find("C_HeavyDrone_Missile")   != std::string::npos) return {  5, "Rocketeer" };
    if (fname.find("C_HeavyDrone_Laser")     != std::string::npos) return { 18, "Vaporizer" };
    if (fname.find("C_RollBot_Flamethrower") != std::string::npos) return {  6, "Fireball" };
    if (fname.find("C_RollBot_Pop")          != std::string::npos) return {  7, "Pop" };
    if (fname.find("C_Rollbot_Boom")         != std::string::npos) return { 19, "Comet" };
    if (fname.find("C_RollBot_01_Blockout")  != std::string::npos) return { 11, "Surveyor" };
    if (fname.find("C_LightDrone")           != std::string::npos) return {  0, "Wasp" };
    if (fname.find("C_TickBot")              != std::string::npos) return {  2, "Tick" };
    if (fname.find("C_TurretEnemy")          != std::string::npos) return {  3, "Turret" };
    if (fname.find("C_Chonk") != std::string::npos &&
        fname.find("C_ChonkPlatform") == std::string::npos)        return {  4, "Bastion" };
    if (fname.find("C_BullCrab")             != std::string::npos) return {  8, "Leaper" };
    if (fname.find("C_Pinger")               != std::string::npos) return {  9, "Spotter" };
    if (fname.find("C_SnitchBot")            != std::string::npos) return { 12, "Snitch" };
    if (fname.find("C_Runner")               != std::string::npos) return { 13, "Shredder" };
    if (fname.find("C_Peppermint")           != std::string::npos) return { 14, "The Queen" };
    if (fname.find("C_Sniper")               != std::string::npos) return { 15, "Sentinel" };
    if (fname.find("C_Spearmint")            != std::string::npos) return { 16, "Matriarch" };
    if (fname.find("C_Monolith")             != std::string::npos) return { 20, "Turbine" };
    return { -1, "" };
}

// Russian display names for ARC bots (ClassifyArcActor names and fallback "ARC").
inline std::string LocalizedArcBotName(const std::string& name, bool russian = true) {
    if (!russian || name.empty()) return name;
    struct Entry { const char* en; const char* ru; };
    // Official Russian localization names (ARC Raiders RU / ARC Tracker RU, ARC Scrappy RU).
    static constexpr Entry kEntries[]{
        {"Wasp", "Оса"}, {"Hornet", "Шершень"}, {"Firefly", "Светлячок"}, {"Fireball", "Огнешар"},
        {"Pop", "Взрывобот"}, {"Bombardier", "Бомбардир"}, {"Rocketeer", "Ракетчик"},
        {"Vaporizer", "Испепелитель"}, {"Laser Rocketeer", "Испепелитель"},
        {"Tick", "Клещ"}, {"Turret", "Турель"}, {"Bastion", "Бастион"}, {"Leaper", "Прыгун"},
        {"Spotter", "Наводчик"}, {"Snitch", "Стукач"}, {"Shredder", "Измельчитель"},
        {"The Queen", "Королева"}, {"Queen", "Королева"}, {"Sentinel", "Часовой"},
        {"Matriarch", "Матриарх"}, {"Comet", "Комета"}, {"Rollbot Boom", "Комета"},
        {"Surveyor", "Наблюдатель"}, {"ARC Surveyor", "Наблюдатель"},
        {"Turbine", "Турбина"}, {"ARC Turbine", "Турбина"},
        {"Bully", "Задира"}, {"Hydra", "Гидра"}, {"Skulker", "Проныра"},
        {"Assessor", "Оценщик"}, {"ARC Assessor", "Оценщик"},
    };
    for (const auto& entry : kEntries)
        if (name == entry.en) return entry.ru;
    return name;
}
