set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin/$<CONFIG>")

add_executable(menu_window_tests menu_window_tests.cpp ${PROJECT_SOURCE_DIR}/src/menu_window.cpp)
target_include_directories(menu_window_tests PRIVATE "${PROJECT_SOURCE_DIR}/src")
target_compile_options(menu_window_tests PRIVATE /W4 /utf-8)
target_link_libraries(menu_window_tests PRIVATE imgui d3d11 dxgi dwmapi)
add_test(NAME menu_window COMMAND menu_window_tests)

add_executable(ini_settings_tests ini_settings_tests.cpp)
target_include_directories(ini_settings_tests PRIVATE "${PROJECT_SOURCE_DIR}/src")
target_compile_options(ini_settings_tests PRIVATE /W4 /utf-8)
add_test(NAME ini_settings COMMAND ini_settings_tests)

add_executable(dma_read_sharing_tests dma_read_sharing_tests.cpp)
target_include_directories(dma_read_sharing_tests PRIVATE "${PROJECT_SOURCE_DIR}/src")
target_compile_options(dma_read_sharing_tests PRIVATE /W4 /utf-8)
add_test(NAME dma_read_sharing COMMAND dma_read_sharing_tests)

add_executable(esp_math_tests esp_math_tests.cpp)
target_include_directories(esp_math_tests PRIVATE "${PROJECT_SOURCE_DIR}/src")
target_compile_options(esp_math_tests PRIVATE /W4 /utf-8)
add_test(NAME esp_math COMMAND esp_math_tests)

add_executable(arc_tests arc_tests.cpp ${PROJECT_SOURCE_DIR}/src/arc/custom_items.cpp)
target_include_directories(arc_tests PRIVATE "${PROJECT_SOURCE_DIR}/src")
target_compile_options(arc_tests PRIVATE /W4 /utf-8)
add_test(NAME arc_tests COMMAND arc_tests)

add_executable(esp_overlay_tests esp_overlay_tests.cpp ${PROJECT_SOURCE_DIR}/src/esp_overlay.cpp ${PROJECT_SOURCE_DIR}/src/arc/custom_items.cpp ${PROJECT_SOURCE_DIR}/src/arc/loot_names.cpp)
target_include_directories(esp_overlay_tests PRIVATE "${PROJECT_SOURCE_DIR}/src")
target_compile_options(esp_overlay_tests PRIVATE /W4 /utf-8)
target_link_libraries(esp_overlay_tests PRIVATE imgui)
add_test(NAME esp_overlay COMMAND esp_overlay_tests)
add_executable(radar_overlay_tests radar_overlay_tests.cpp ${PROJECT_SOURCE_DIR}/src/radar_overlay.cpp)
target_include_directories(radar_overlay_tests PRIVATE "${PROJECT_SOURCE_DIR}/src")
target_compile_options(radar_overlay_tests PRIVATE /W4 /utf-8)
target_link_libraries(radar_overlay_tests PRIVATE imgui)
add_test(NAME radar_overlay COMMAND radar_overlay_tests)
add_executable(loot_names_tests loot_names_tests.cpp ${PROJECT_SOURCE_DIR}/src/arc/loot_names.cpp)
target_include_directories(loot_names_tests PRIVATE "${PROJECT_SOURCE_DIR}/src")
target_compile_options(loot_names_tests PRIVATE /W4 /utf-8)
add_test(NAME loot_names COMMAND loot_names_tests)

add_executable(aim_curves_tests aim_curves_tests.cpp)
target_include_directories(aim_curves_tests PRIVATE "${PROJECT_SOURCE_DIR}/src")
target_compile_options(aim_curves_tests PRIVATE /W4 /utf-8)
target_link_libraries(aim_curves_tests PRIVATE abcurves)
add_custom_command(TARGET aim_curves_tests POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${PROJECT_SOURCE_DIR}/assets/abcurves_continuous.bin"
    "$<TARGET_FILE_DIR:aim_curves_tests>/abcurves_continuous.bin")
add_test(NAME aim_curves COMMAND aim_curves_tests)
