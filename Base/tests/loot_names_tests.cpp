// C++20, Windows x64, BasePanel: Russian loot/container name translation tests.
#include "arc/loot_names.h"
#include "arc/ArcNames.h"
#include <iostream>
#include <stdexcept>
#include <string>

int main() {
    try {
        const auto check = [](bool value, const char* message) { if (!value) throw std::runtime_error(message); };
        check(base::loot_localized("Torn Book", true) == "Порванная книга", "item translation failed");
        check(base::loot_localized("Torn Book", false) == "Torn Book", "English label must stay unchanged");
        check(base::loot_localized("Containers", true) == "Контейнеры", "container group translation failed");
        check(base::loot_localized("Common Containers", true) == "Обычные контейнеры", "container category translation failed");
        check(base::loot_localized("ARC Powercell", true) == "Элемент питания ARC", "ARC item translation failed");
        check(base::loot_localized("Custom User Item", true) == "Custom User Item", "unknown label must stay unchanged");
        struct BotNameCase { const char* en; const char* ru; };
        static constexpr BotNameCase kBotCases[]{
            {"Wasp", "Оса"}, {"Hornet", "Шершень"}, {"Firefly", "Светлячок"},
            {"Fireball", "Огнешар"}, {"Pop", "Взрывобот"}, {"Bombardier", "Бомбардир"},
            {"Rocketeer", "Ракетчик"}, {"Vaporizer", "Испепелитель"},
            {"Laser Rocketeer", "Испепелитель"}, {"Tick", "Клещ"}, {"Turret", "Турель"},
            {"Bastion", "Бастион"}, {"Leaper", "Прыгун"}, {"Spotter", "Наводчик"},
            {"Snitch", "Стукач"}, {"Shredder", "Измельчитель"}, {"The Queen", "Королева"},
            {"Queen", "Королева"}, {"Sentinel", "Часовой"}, {"Matriarch", "Матриарх"},
            {"Comet", "Комета"}, {"Rollbot Boom", "Комета"}, {"Surveyor", "Наблюдатель"},
            {"ARC Surveyor", "Наблюдатель"}, {"Turbine", "Турбина"},
            {"ARC Turbine", "Турбина"}, {"Bully", "Задира"}, {"Hydra", "Гидра"},
            {"Skulker", "Проныра"}, {"Assessor", "Оценщик"},
        };
        for (const auto& c : kBotCases) {
            if (std::string(LocalizedArcBotName(c.en, true)) != c.ru)
                throw std::runtime_error(std::string("bot name localization failed: ") + c.en);
            if (std::string(LocalizedArcBotName(c.en, false)) != c.en)
                throw std::runtime_error(std::string("bot EN name must stay unchanged: ") + c.en);
        }
        check(LocalizedArcBotName("Hornet", true) == "Шершень", "bot name translation failed");
        check(LocalizedArcBotName("Hornet", false) == "Hornet", "bot name must stay English when russian=false");
        check(LocalizedArcBotName("UnknownBot", true) == "UnknownBot", "unknown bot must stay unchanged");
        std::cout << "Loot name translation tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAILED: " << error.what() << std::endl;
        return 1;
    }
}
