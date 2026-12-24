// C++20, Windows x64, BasePanel: ARC Raiders classification, names and POV projection tests.
#include "arc/ArcNames.h"
#include "arc/arc_dec8.h"
#include "arc/arc_math.h"
#include "arc/custom_items.h"
#include "esp_math.h"
#include "game_api.h"
#include "process_target.h"
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
void check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
bool approx(float a, float b, float tolerance = 0.05f) {
    return std::fabs(a - b) <= tolerance;
}
}

int main() {
    try {
        // FName classification order: Mortar must win over the generic Chonk branch.
        check(ClassifyArcActor("C_LightDrone_Elite_C").index == 1, "Hornet classification failed");
        check(ClassifyArcActor("C_LightDrone_C").index == 0, "Wasp classification failed");
        check(ClassifyArcActor("C_LightDrone_02_C").index == 0, "Wasp 02 classification failed");
        check(ClassifyArcActor("BP_DummyDrone_C").index == 0 && ClassifyArcActor("BP_DummyDrone_C").name == "Wasp",
            "Practice Range dummy drone as Wasp classification failed");
        check(ClassifyArcActor("BP_DummyDroneWing_C").index == -1, "DummyDroneWing must not classify as Wasp");
        check(ClassifyArcActor("C_EliteDrone_Flamethrower_C").index == 17, "Firefly classification failed");
        check(ClassifyArcActor("C_HeavyDrone_Laser_C").index == 18 && ClassifyArcActor("C_HeavyDrone_Laser_C").name == "Vaporizer", "Vaporizer classification failed");
        check(ClassifyArcActor("C_HeavyDrone_Missile_C").index == 5, "Rocketeer classification failed");
        check(ClassifyArcActor("C_Chonk_C").index == 4, "Bastion classification failed");
        check(ClassifyArcActor("C_Pinger_C").index == 9, "Spotter classification failed");
        check(ClassifyArcActor("C_SnitchBot_01_C").index == 12, "Snitch classification failed");
        check(ClassifyArcActor("C_Runner_C").index == 13, "Shredder classification failed");
        check(ClassifyArcActor("C_TickBot_C").index == 2, "Tick classification failed");
        check(ClassifyArcActor("C_BullCrab_01_C").index == 8, "Leaper classification failed");
        check(ClassifyArcActor("C_Rollbot_Boom_C").index == 19 && ClassifyArcActor("C_Rollbot_Boom_C").name == "Comet", "Comet classification failed");
        check(ClassifyArcActor("C_RollBot_Flamethrower_C").index == 6, "Fireball classification failed");
        check(ClassifyArcActor("C_Sniper_C").index == 15, "Sentinel classification failed");
        check(ClassifyArcActor("C_Monolith_C").name == "Turbine", "Turbine classification failed");
        check(ClassifyArcActor("C_Monolith_C").index == 20, "Turbine index wrong");
        check(ClassifyArcActor("C_ChonkPlatform_Mortar_C").index == 10, "Bombardier classification failed");
        check(ClassifyArcActor("C_Chonk_01_C").index == 4, "Bastion classification failed");
        check(ClassifyArcActor("C_Runner_C").index == 13, "Shredder classification failed");
        check(ClassifyArcActor("C_PlayerStart").index == -1, "non-bot classified as ARC bot");

        // Dropped pickup item data asset names -> readable item labels.
        check(ItemAssetDisplayName("DA_Item_LightAmmo") == "Light Ammo", "LightAmmo label failed");
        check(ItemAssetDisplayName("DA_Item_Salvage_DuctTape") == "Duct Tape", "DuctTape label failed");
        check(ItemAssetDisplayName("DA_Item_Salvage_OldBook") == "Old Book", "OldBook label failed");
        check(ItemAssetDisplayName("DA_Item_Salvage_FrozenTrailMechanical1") == "Frozen Trail Mechanical 1",
            "camel-case pickup label failed");
        check(ItemAssetDisplayName("DA_Item_Armorpack") == "Armorpack", "plain pickup label failed");

        // custom_items.json parser and Loot ESP matching (class, item display name, aliases).
        {
            base::CustomItemsConfig cfg;
            const std::filesystem::path samplePath = std::filesystem::path(__FILE__).parent_path().parent_path() / "assets" / "custom_items.json";
            std::ifstream sampleFile(samplePath, std::ios::binary);
            std::ostringstream sampleStream;
            sampleStream << sampleFile.rdbuf();
            const std::string realText = sampleStream.str();
            const std::string sample = R"({"schema":"arc_panel_loot_layout","version":1,"category_tab_width":180,"groups":[{"key":"storage","title":"Containers","categories":[{"key":"common","title":"Common Containers","color":[1.0,0.5,0.0],"range_m":155},{"key":"rare","title":"Rare Containers","color":[1.0,0.25,0.15],"range_m":155}]},{"key":"loot","title":"Loot Items","categories":[{"key":"grey","title":"Grey Tier","color":[1.0,1.0,1.0],"range_m":2000}]},{"key":"world","title":"World Objects","categories":[{"key":"extract","title":"Extraction","color":[1.0,1.0,1.0],"range_m":499},{"key":"objects","title":"Useful Objects","color":[0.9,0.5,0.8],"range_m":499}]}],"entries":[{"group":"storage","category":"rare","match":"exact","target":"class","object":"BP_SocketContainer_Raider_AmmoBox_01_Lid_A_Dynamic_C","label":"AmmoBox","enabled":true},{"group":"storage","category":"rare","match":"contains","target":"class","object":"BP_BuriedDetectableItem","label":"Buried Cache","enabled":true},{"group":"loot","category":"grey","match":"exact","target":"item","object":"Light Ammo","label":"Light Ammo","enabled":false},{"group":"loot","category":"grey","match":"exact","target":"item","object":"Torn Book","label":"Torn Book","enabled":false},{"group":"loot","category":"grey","match":"exact","target":"item","object":"Air Freshener","label":"Air Freshener","enabled":true},{"group":"world","category":"extract","match":"exact","target":"class","object":"BP_SalvageExtractionPoint_Metro_C","label":"Metro Extract","enabled":true}]})";
            check(base::parse_custom_items_json(sample, cfg), "custom_items sample parse failed");
            check(cfg.items.size() == 6 && cfg.mini_classes.size() == 5 && cfg.big_classes.size() == 3, "custom_items counts wrong");
            check(cfg.items[3].mini_index == 2, "custom item mini index wrong");
            // Editor helpers: add category/subcategory/item, save to new schema, reparse, delete.
            {
                const int g = base::add_big_class(cfg, "Test Group");
                check(g == 3, "add big class failed");
                const int c = base::add_mini_class(cfg, g, "Test Sub");
                check(c >= 0, "add mini class failed");
                const int e = base::add_esp_item(cfg, g, c, "BP_TestPickup_C", "Test Pickup", 0, true);
                check(e >= 0, "add esp item failed");
                check(cfg.match_actor("BP_TestPickup_C").size() == 1, "added item match failed");
                const auto tmp = std::filesystem::temp_directory_path() / "basepanel_loot_test.json";
                check(base::save_custom_items(tmp, cfg), "save custom items failed");
                base::CustomItemsConfig reloaded;
                std::ifstream rf(tmp, std::ios::binary);
                std::ostringstream rs;
                rs << rf.rdbuf();
                check(base::parse_custom_items_json(rs.str(), reloaded), "reparse saved custom items failed");
                check(reloaded.big_classes.size() == 4 && reloaded.items.size() == 7, "saved custom items counts wrong");
                std::error_code ec2;
                std::filesystem::remove(tmp, ec2);
                check(base::delete_esp_item(cfg, e), "delete esp item failed");
                check(base::delete_mini_class(cfg, c), "delete mini class failed");
                check(cfg.match_actor("BP_TestPickup_C").empty(), "deleted item still matches");
            }
            check(cfg.match_actor("BP_SocketContainer_Raider_AmmoBox_01_Lid_A_Dynamic_C").size() == 1,
                "container class mapping failed");
            check(cfg.match_actor("BP_BuriedDetectableItem_C").size() == 1,
                "find_type substring mapping failed");
            const auto ammo = cfg.match_actor("BP_PickupBase_C", "Light Ammo", "DA_Item_LightAmmo");
            check(ammo.size() == 1 && cfg.items[static_cast<std::size_t>(ammo[0])].show_name == "Light Ammo",
                "item display mapping failed");
            const auto book = cfg.match_actor("BP_PickupBase_C", "Old Book", "DA_Item_Salvage_OldBook");
            check(book.size() == 1 && cfg.items[static_cast<std::size_t>(book[0])].show_name == "Torn Book",
                "item alias mapping failed");
            const auto air = cfg.match_actor("BP_PickupBase_C", "Air Freshener", "DA_Item_Salvage_Trinket_AirFreshener");
            check(air.size() == 1, "trinket prefix item mapping failed");
            check(cfg.match_actor("BP_SalvageExtractionPoint_Metro_C").size() == 1,
                "interaction object mapping failed");

            const std::filesystem::path realPath = std::filesystem::path(__FILE__).parent_path().parent_path() / "assets" / "custom_items.json";
            base::CustomItemsConfig real;
            std::ifstream file(realPath, std::ios::binary);
            if (file) {
                std::ostringstream ss;
                ss << file.rdbuf();
                check(base::parse_custom_items_json(ss.str(), real), "real custom_items.json parse failed");
                check(real.big_classes.size() == 3 && real.mini_classes.size() == 14 && real.items.size() == 482,
                    "real custom_items.json counts unexpected");
                const auto ammoReal = real.match_actor("BP_PickupBase_C", "Light Ammo", "DA_Item_LightAmmo");
                check(ammoReal.size() == 1 && real.items[static_cast<std::size_t>(ammoReal[0])].show_name == "Light Ammo",
                    "real Light Ammo mapping failed");
                const auto tapeReal = real.match_actor("BP_PickupBase_C", "Duct Tape", "DA_Item_Salvage_DuctTape");
                check(tapeReal.size() == 1 && real.items[static_cast<std::size_t>(tapeReal[0])].show_name == "Duct Tape",
                    "real Duct Tape mapping failed");
                const auto bookReal = real.match_actor("BP_PickupBase_C", "Old Book", "DA_Item_Salvage_OldBook");
                check(bookReal.size() == 1 && real.items[static_cast<std::size_t>(bookReal[0])].show_name == "Torn Book",
                    "real OldBook -> Torn Book mapping failed");
                const auto magnetReal = real.match_actor("BP_PickupBase_C", "Magnet", "DA_Item_Trinket_Magnet");
                check(magnetReal.size() == 1 && real.items[static_cast<std::size_t>(magnetReal[0])].show_name == "Magnet",
                    "exact item match must not widen Magnet to Magnetic Accelerator/Magnetron/Industrial Magnet");
                const auto boxReal = real.match_actor("BP_SocketContainer_Raider_AmmoBox_01_Lid_A_Dynamic_C");
                check(!boxReal.empty() && real.items[static_cast<std::size_t>(boxReal[0])].show_name == "AmmoBox",
                    "real container mapping failed");
                const auto extractReal = real.match_actor("BP_SalvageExtractionPoint_Metro_C");
                check(!extractReal.empty() && real.items[static_cast<std::size_t>(extractReal[0])].show_name == "Metro Extract",
                    "real extraction mapping failed");
                const auto hatchReal = real.match_actor("BP_SalvageExtractionPoint_Hatch_C");
                check(!hatchReal.empty() && real.items[static_cast<std::size_t>(hatchReal[0])].show_name == "Hatch",
                    "real hatch mapping failed");
            }
        }

        // POV camera at origin looking +X, horizontal FOV 90, square viewport.
        arc::CameraPov camera{};
        camera.fov = 90.f;
        const base::Mat4 vp = arc::camera_view_projection(camera, 1.f);
        base::ScreenPoint point;
        check(base::project_point(vp, {100.f, 20.f, 10.f}, 1000.f, 1000.f, point), "POV projection failed");
        check(point.visible && approx(point.x, 600.f) && approx(point.y, 450.f), "POV screen point wrong");
        check(!base::project_point(vp, {-50.f, 0.f, 0.f}, 1000.f, 1000.f, point), "behind-camera point accepted");

        // Aspect handling: 16:9 viewport must stretch X by 1/aspect relative to NDC.
        const base::Mat4 wide = arc::camera_view_projection(camera, 16.f / 9.f);
        check(base::project_point(wide, {100.f, 20.f, 10.f}, 1920.f, 1080.f, point), "wide projection failed");
        check(approx(point.x, 1068.f) && approx(point.y, 486.f), "wide aspect projection wrong");

        // Camera translation is subtracted from world coordinates.
        camera.x = 100.0;
        camera.y = 20.0;
        camera.z = 10.0;
        const base::Mat4 moved = arc::camera_view_projection(camera, 1.f);
        check(base::project_point(moved, {150.f, 40.f, 10.f}, 1000.f, 1000.f, point), "moved camera projection failed");
        check(approx(point.x, 700.f) && approx(point.y, 500.f), "moved camera point wrong");

        // The ARC module must never stay bound to a stale foreign process name.
        check(std::string(ArcLive::kProcessName) == "PioneerGame.exe", "ARC process name changed");
        check(base::process_name_equals("pioneergame.EXE", ArcLive::kProcessName),
            "process name comparison must be case-insensitive");
        check(!base::process_name_equals("deadlock.exe", ArcLive::kProcessName),
            "foreign process name matched ARC process");
        char stale[64] = "deadlock.exe";
        check(base::enforce_process_name(stale, sizeof(stale), ArcLive::kProcessName),
            "stale deadlock.exe process name was not corrected");
        check(std::strcmp(stale, "PioneerGame.exe") == 0, "corrected process name wrong");
        check(!base::enforce_process_name(stale, sizeof(stale), ArcLive::kProcessName),
            "matching process name reported a change");

        // Invalid FOV/aspect must not produce NaN projection.
        const base::Mat4 invalid = base::view_projection_from_camera({}, {0, 1, 0}, {0, 0, 1}, {1, 0, 0}, 0.f, 1.f);
        check(!base::project_point(invalid, {100.f, 0.f, 0.f}, 1000.f, 1000.f, point),
            "invalid camera produced projection");

        // Player visibility: both render timestamps must match the local frame reference.
        check(base::classify_visibility(726.177f, 726.177f, 726.177f) == base::EntityVisibility::Visible,
            "on-screen render timestamps not classified visible");
        check(base::classify_visibility(726.10f, 726.10f, 726.177f) == base::EntityVisibility::Visible,
            "near-frame render timestamps not classified visible");
        check(base::classify_visibility(500.0f, 500.0f, 726.177f) == base::EntityVisibility::Invisible,
            "stale equal render timestamps classified visible");
        check(base::classify_visibility(726.177f, 500.0f, 726.177f) == base::EntityVisibility::Invisible,
            "off-screen-only timestamp classified visible");
        check(base::classify_visibility(-1000.f, -1000.f, 726.177f) == base::EntityVisibility::Unknown,
            "unrendered mesh timestamps not unknown");
        check(base::classify_visibility(726.177f, 726.177f, 0.f) == base::EntityVisibility::Unknown,
            "missing local reference not unknown");
        check(base::classify_visibility(std::nanf(""), 726.177f, 726.177f) == base::EntityVisibility::Unknown,
            "non-finite render timestamp not unknown");

        std::cout << "ARC names, POV camera basis, projection and visibility tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAILED: " << error.what() << std::endl;
        return 1;
    }
}
