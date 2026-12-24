cmake_minimum_required(VERSION 3.24)
project(FreeDmaArcRaiders LANGUAGES C CXX)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "Use MSVC x64 on Windows")
endif()
add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)

set(IMGUI ${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui)
add_library(imgui STATIC ${IMGUI}/imgui.cpp ${IMGUI}/imgui_draw.cpp
  ${IMGUI}/imgui_tables.cpp ${IMGUI}/imgui_widgets.cpp ${IMGUI}/imgui_demo.cpp
  ${IMGUI}/backends/imgui_impl_win32.cpp ${IMGUI}/backends/imgui_impl_dx11.cpp)
target_include_directories(imgui PUBLIC ${IMGUI} ${IMGUI}/backends)

add_library(abcurves STATIC
  src/ABCurves/ABCurvesPlanner.cpp
  src/ABCurves/ABCurvesRenderer.cpp
  src/ABCurves/ABCurvesRendererData.cpp
  src/ABCurves/c/src/abc_fixed.c
  src/ABCurves/c/src/abc_online.c
  src/ABCurves/c/src/abc_w5_stream.c)
target_include_directories(abcurves PUBLIC src/ABCurves src/ABCurves/c/include)
target_compile_options(abcurves PRIVATE /W4 /utf-8)
target_compile_definitions(abcurves PRIVATE _CRT_SECURE_NO_WARNINGS)
configure_file(assets/abcurves_continuous.bin ${CMAKE_CURRENT_BINARY_DIR}/abcurves_continuous.bin COPYONLY)

add_executable(ArcDMA WIN32
  src/main.cpp
  src/menu_window.cpp
  src/dma_client.cpp
  src/diag_log.cpp
  src/game_probe.cpp
  src/arc/game_arc.cpp
  src/arc/custom_items.cpp
  src/arc/loot_names.cpp
  src/arc/MemoryController.cpp
  src/arc/pioneer_decrypt.cpp
  src/arc/decrypt.cpp
  src/game_sampler.cpp
  src/esp_overlay.cpp
  src/radar_overlay.cpp
  src/makcu_serial.cpp)
target_include_directories(ArcDMA PRIVATE third_party)
target_link_libraries(ArcDMA PRIVATE imgui abcurves d3d11 dxgi dwmapi)
target_compile_options(ArcDMA PRIVATE /W4 /utf-8)
target_link_options(ArcDMA PRIVATE /MAP)

option(ENABLE_DMA "Build the Metick DMALibrary backend" OFF)
set(DMA_LIB_DIR "" CACHE PATH "Directory containing x64 vmm.lib and leechcore.lib")
if(ENABLE_DMA)
  foreach(lib vmm leechcore)
    if(NOT EXISTS "${DMA_LIB_DIR}/${lib}.lib")
      message(FATAL_ERROR "Missing ${DMA_LIB_DIR}/${lib}.lib (x64 import library)")
    endif()
  endforeach()
  # Adapt a build-directory copy; preserve the downloaded upstream source.
  set(DMA ${CMAKE_CURRENT_BINARY_DIR}/dma_source)
  file(COPY third_party/DMALibrary/DMALibrary/ DESTINATION ${DMA})
  file(READ ${DMA}/Memory/Memory.h header)
  string(REPLACE "inline Memory mem;" "inline Memory& DmaMemory() { static Memory instance; return instance; }\n#define mem DmaMemory()" header "${header}")
  string(REPLACE "VMM_HANDLE vHandle;" "VMM_HANDLE vHandle = nullptr;" header "${header}")
  file(WRITE ${DMA}/Memory/Memory.h "${header}")
  file(READ ${DMA}/Memory/Memory.cpp implementation)
  string(REPLACE "VMMDLL_Close(this->vHandle);" "if (this->vHandle) VMMDLL_Close(this->vHandle); this->vHandle = nullptr;" implementation "${implementation}")
  # This connection tracks one PID; service page-table cache in our discovery thread.
  string(REPLACE "LPCSTR args[] = {const_cast" "LPCSTR args[8] = {const_cast" implementation "${implementation}")
  string(REPLACE "DWORD argc = 3;" "DWORD argc = 3;\n\t\targs[argc++] = \"-norefresh\";" implementation "${implementation}")
  file(WRITE ${DMA}/Memory/Memory.cpp "${implementation}")
  # Preserve upstream files; add an uncached, checked single-key and bitmap accessor.
  file(READ third_party/DMALibrary/DMALibrary/Memory/InputManager.h input_header)
  string(REPLACE "bool InitKeyboard();" "bool InitKeyboard();\n\tbool ReadKeyState(uint32_t virtual_key_code, bool& down);\n\tbool ReadKeyBitmap(uint8_t* output, unsigned size);" input_header "${input_header}")
  file(WRITE ${DMA}/Memory/InputManager.h "${input_header}")
  file(READ src/dma_key_state.inc input_extension)
  file(READ third_party/DMALibrary/DMALibrary/Memory/InputManager.cpp input_implementation)
  file(WRITE ${DMA}/Memory/InputManager.cpp "${input_implementation}\n${input_extension}\n")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/dma_key_state.inc)
  add_library(dma_backend SHARED src/dma_backend.cpp ${DMA}/Memory/Memory.cpp
    ${DMA}/Memory/InputManager.cpp ${DMA}/Memory/Registry.cpp ${DMA}/Memory/Shellcode.cpp)
  target_include_directories(dma_backend PRIVATE ${DMA} src)
  target_compile_options(dma_backend PRIVATE /FI${CMAKE_CURRENT_SOURCE_DIR}/src/dma_prelude.h /utf-8)
  target_compile_definitions(dma_backend PRIVATE _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(dma_backend PRIVATE "${DMA_LIB_DIR}/vmm.lib" "${DMA_LIB_DIR}/leechcore.lib")
  target_link_options(dma_backend PRIVATE /DELAYLOAD:vmm.dll /DELAYLOAD:leechcore.dll)
  target_link_libraries(dma_backend PRIVATE delayimp)
endif()

option(BUILD_TESTING "Build offline tests" OFF)
include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()

install(TARGETS ArcDMA RUNTIME DESTINATION .)
install(FILES "${PROJECT_SOURCE_DIR}/assets/font.ttf" DESTINATION .)
install(FILES "${PROJECT_SOURCE_DIR}/assets/custom_items.json" DESTINATION .)
install(FILES "${PROJECT_SOURCE_DIR}/third_party/imgui/LICENSE.txt" DESTINATION licenses RENAME imgui.txt)
install(FILES "${PROJECT_SOURCE_DIR}/assets/abcurves_continuous.bin" DESTINATION .)
install(FILES "${PROJECT_SOURCE_DIR}/src/ABCurves/LICENSE.txt" DESTINATION licenses RENAME ABCurves.txt)
if(ENABLE_DMA)
  install(TARGETS dma_backend RUNTIME DESTINATION .)
  set(DMA_RUNTIME_DIR "${PROJECT_SOURCE_DIR}/runtime/memprocfs" CACHE PATH "MemProcFS runtime distribution")
  foreach(file vmm.dll leechcore.dll FTD3XX.dll FTD3XXWU.dll info.db)
    install(FILES "${DMA_RUNTIME_DIR}/${file}" DESTINATION .)
  endforeach()
  install(FILES "${DMA_RUNTIME_DIR}/LICENSE.txt" DESTINATION licenses RENAME MemProcFS.txt)
  install(FILES "${DMA_RUNTIME_DIR}/license_info_all.txt" DESTINATION licenses RENAME runtime-components.txt)
  install(FILES "${PROJECT_SOURCE_DIR}/third_party/DMALibrary/LICENSE" DESTINATION licenses RENAME DMALibrary.txt)
endif()
