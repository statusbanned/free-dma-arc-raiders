// C++20, Windows x64, BasePanel: generic DMA overlay and menu base (no game-specific logic).
#include <Windows.h>
#include <objbase.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dwmapi.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <limits>
#include <string>
#include <utility>
#include <vector>
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include "dma_client.h"
#include "diag_log.h"
#include "frame_pacer.h"
#include "ini_settings.h"
#include "process_target.h"
#include "menu_window.h"
#include "game_probe.h"
#include "arc/game_arc.h"
#include "arc/custom_items.h"
#include "arc/loot_names.h"
#include "game_sampler.h"
#include "esp_math.h"
#include "esp_overlay.h"
#include "radar_overlay.h"
#include "aim_math.h"
#include "aim_curves.h"
#include "makcu_serial.h"

namespace {

std::string trim_text(const std::string& text) {
    std::size_t a = 0, b = text.size();
    while (a < b && std::isspace(static_cast<unsigned char>(text[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(text[b - 1]))) --b;
    return text.substr(a, b - a);
}
bool name_equals_ci(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) return false;
    return true;
}

// Copy UTF-8 text to the Windows clipboard (CF_UNICODETEXT).
bool copy_text_to_clipboard(HWND owner, const std::string& text) {
    if (text.empty()) return false;
    const int wide_len = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
    if (wide_len <= 0) return false;
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, static_cast<SIZE_T>(wide_len) * sizeof(wchar_t));
    if (!mem) return false;
    wchar_t* dst = static_cast<wchar_t*>(GlobalLock(mem));
    if (!dst) { GlobalFree(mem); return false; }
    const int converted = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, dst, wide_len);
    GlobalUnlock(mem);
    if (converted <= 0) { GlobalFree(mem); return false; }
    bool ok = false;
    for (int attempt = 0; attempt < 5 && !ok; ++attempt) {
        if (OpenClipboard(owner)) {
            EmptyClipboard();
            if (SetClipboardData(CF_UNICODETEXT, mem)) { ok = true; mem = nullptr; }
            CloseClipboard();
        }
        if (!ok) Sleep(5);
    }
    if (mem) GlobalFree(mem);
    return ok;
}

ID3D11Device* device{};
ID3D11DeviceContext* context{};
IDXGISwapChain* swapChain{};
ID3D11RenderTargetView* target{};
ImGuiContext* overlayGui{};
UINT resizeWidth{}, resizeHeight{};
bool monitorsChanged{};

struct Monitor {
    RECT rect{};
    std::string name;
    std::wstring id;
    unsigned hz{};
    std::vector<unsigned> refreshRates;
};
std::vector<Monitor> monitors{};

struct KeyChoice { unsigned vk; const char* name; };
constexpr std::array<KeyChoice, 18> kKeyChoices{{
    {VK_LBUTTON, "Left mouse button"},
    {VK_RBUTTON, "Right mouse button"},
    {VK_MBUTTON, "Middle mouse button"},
    {VK_XBUTTON1, "Mouse 4"},
    {VK_XBUTTON2, "Mouse 5"},
    {VK_SHIFT, "Shift"},
    {VK_CONTROL, "Ctrl"},
    {VK_MENU, "Alt"},
    {VK_SPACE, "Space"},
    {VK_CAPITAL, "Caps Lock"},
    {VK_TAB, "Tab"},
    {VK_RETURN, "Enter"},
    {VK_ESCAPE, "Esc"},
    {VK_F1, "F1"},
    {VK_F2, "F2"},
    {VK_F3, "F3"},
    {VK_F4, "F4"},
    {VK_F5, "F5"},
}};

int key_choice_index(unsigned vk) {
    for (int i = 0; i < static_cast<int>(kKeyChoices.size()); ++i)
        if (kKeyChoices[i].vk == vk) return i;
    return 0;
}

std::string key_name(unsigned vk) {
    if (vk == 0) return "None";
    if (vk >= 'A' && vk <= 'Z') return std::string(1, static_cast<char>(vk));
    if (vk >= '0' && vk <= '9') return std::string(1, static_cast<char>(vk));
    if (vk >= VK_F1 && vk <= VK_F24) return "F" + std::to_string(vk - VK_F1 + 1);
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return "Num " + std::to_string(vk - VK_NUMPAD0);
    const int index = key_choice_index(vk);
    if (kKeyChoices[static_cast<std::size_t>(index)].vk == vk) return kKeyChoices[static_cast<std::size_t>(index)].name;
    switch (vk) {
    case VK_BACK: return "Backspace";
    case VK_CLEAR: return "Clear";
    case VK_PAUSE: return "Pause";
    case VK_PRIOR: return "Page Up";
    case VK_NEXT: return "Page Down";
    case VK_END: return "End";
    case VK_HOME: return "Home";
    case VK_LEFT: return "Left";
    case VK_UP: return "Up";
    case VK_RIGHT: return "Right";
    case VK_DOWN: return "Down";
    case VK_INSERT: return "Insert";
    case VK_DELETE: return "Delete";
    case VK_LWIN: return "Left Windows";
    case VK_RWIN: return "Right Windows";
    case VK_APPS: return "Menu";
    case VK_MULTIPLY: return "Num *";
    case VK_ADD: return "Num +";
    case VK_SUBTRACT: return "Num -";
    case VK_DECIMAL: return "Num .";
    case VK_DIVIDE: return "Num /";
    case VK_NUMLOCK: return "Num Lock";
    case VK_SCROLL: return "Scroll Lock";
    case VK_LSHIFT: return "Left Shift";
    case VK_RSHIFT: return "Right Shift";
    case VK_LCONTROL: return "Left Ctrl";
    case VK_RCONTROL: return "Right Ctrl";
    case VK_LMENU: return "Left Alt";
    case VK_RMENU: return "Right Alt";
    case VK_OEM_1: return ";";
    case VK_OEM_PLUS: return "=";
    case VK_OEM_COMMA: return ",";
    case VK_OEM_MINUS: return "-";
    case VK_OEM_PERIOD: return ".";
    case VK_OEM_2: return "/";
    case VK_OEM_3: return "`";
    case VK_OEM_4: return "[";
    case VK_OEM_5: return "\\";
    case VK_OEM_6: return "]";
    case VK_OEM_7: return "'";
    }
    char fallback[16]{};
    std::snprintf(fallback, sizeof(fallback), "VK 0x%02X", vk);
    return fallback;
}

// Keyboard keys that can be registered as global hotkeys (RegisterHotKey):
// mouse buttons, modifier-only keys and Windows keys are excluded.
bool hotkey_vk_allowed(unsigned vk) {
    if (vk < 0x07 || vk > 0xFE) return false;
    switch (vk) {
    case VK_SHIFT: case VK_CONTROL: case VK_MENU:
    case VK_LSHIFT: case VK_RSHIFT: case VK_LCONTROL: case VK_RCONTROL:
    case VK_LMENU: case VK_RMENU: case VK_LWIN: case VK_RWIN:
    case VK_APPS: case VK_SLEEP: case VK_PACKET:
    case VK_NUMLOCK: case VK_SCROLL:
        return false;
    default: return true;
    }
}

BOOL CALLBACK CollectMonitor(HMONITOR handle, HDC, LPRECT, LPARAM) {
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(handle, &info)) return TRUE;
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &mode);
    const unsigned currentHz = mode.dmDisplayFrequency > 1 ? mode.dmDisplayFrequency : 0;
    std::vector<unsigned> rates;
    DEVMODEW candidate{};
    candidate.dmSize = sizeof(candidate);
    for (DWORD index = 0; EnumDisplaySettingsW(info.szDevice, index, &candidate); ++index) {
        if (candidate.dmPelsWidth != mode.dmPelsWidth || candidate.dmPelsHeight != mode.dmPelsHeight ||
            candidate.dmBitsPerPel != mode.dmBitsPerPel || candidate.dmDisplayFrequency <= 1) continue;
        if (std::find(rates.begin(), rates.end(), candidate.dmDisplayFrequency) == rates.end())
            rates.push_back(candidate.dmDisplayFrequency);
    }
    std::sort(rates.begin(), rates.end());
    if (currentHz && std::find(rates.begin(), rates.end(), currentHz) == rates.end()) rates.push_back(currentHz);
    char deviceName[256]{};
    WideCharToMultiByte(CP_UTF8, 0, info.szDevice, -1, deviceName, sizeof(deviceName), nullptr, nullptr);
    std::string deviceLabel = deviceName;
    if (deviceLabel.rfind("\\\\.\\", 0) == 0) deviceLabel.erase(0, 4);
    std::string label = deviceLabel + "  " + std::to_string(info.rcMonitor.right - info.rcMonitor.left)
        + " x " + std::to_string(info.rcMonitor.bottom - info.rcMonitor.top);
    if (currentHz) label += " @ " + std::to_string(currentHz) + " Hz";
    if (info.dwFlags & MONITORINFOF_PRIMARY) label += "  (primary)";
    monitors.push_back({info.rcMonitor, label, info.szDevice, currentHz, std::move(rates)});
    return TRUE;
}

void RefreshMonitors() {
    monitors.clear();
    EnumDisplayMonitors(nullptr, nullptr, CollectMonitor, 0);
}

// Fuser mode hides only the desktop layer and the taskbar: the overlay is placed
// at the bottom of the normal Z-order (above the desktop, below every app window)
// and taskbar windows are hidden while the mode is active.
std::vector<HWND> focusHiddenTaskbars{};

BOOL CALLBACK CollectVisibleTaskbars(HWND window, LPARAM data) {
    wchar_t className[64]{};
    if (!GetClassNameW(window, className, 64)) return TRUE;
    if (std::wcscmp(className, L"Shell_TrayWnd") != 0 &&
        std::wcscmp(className, L"Shell_SecondaryTrayWnd") != 0) return TRUE;
    if (!IsWindowVisible(window) || IsIconic(window)) return TRUE;
    auto& hidden = *reinterpret_cast<std::vector<HWND>*>(data);
    if (std::find(hidden.begin(), hidden.end(), window) == hidden.end()) hidden.push_back(window);
    return TRUE;
}
void HideTaskbarsForFocus() {
    EnumWindows(CollectVisibleTaskbars, reinterpret_cast<LPARAM>(&focusHiddenTaskbars));
    for (HWND taskbar : focusHiddenTaskbars)
        if (IsWindow(taskbar) && IsWindowVisible(taskbar)) ShowWindow(taskbar, SW_HIDE);
}
BOOL CALLBACK ShowHiddenTaskbar(HWND window, LPARAM) {
    wchar_t className[64]{};
    if (!GetClassNameW(window, className, 64)) return TRUE;
    if (std::wcscmp(className, L"Shell_TrayWnd") != 0 &&
        std::wcscmp(className, L"Shell_SecondaryTrayWnd") != 0) return TRUE;
    if (IsWindow(window) && !IsWindowVisible(window))
        ShowWindowAsync(window, SW_SHOWNOACTIVATE);
    return TRUE;
}
void RestoreTaskbarsFromFocus() {
    // Show every current taskbar, not only handles remembered by this process:
    // Explorer may have restarted, or the taskbar may already be hidden by a
    // previous crashed/killed run before Fuser mode was enabled.
    for (HWND taskbar : focusHiddenTaskbars)
        if (IsWindow(taskbar)) ShowWindowAsync(taskbar, SW_SHOWNOACTIVATE);
    focusHiddenTaskbars.clear();
    EnumWindows(ShowHiddenTaskbar, 0);
}

bool ApplyDisplayRefreshRate(const Monitor& monitor, unsigned hz, std::string& message) {
    if (!hz) { message = PanelUi::Localize("Refresh rate unavailable"); return false; }
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    if (!EnumDisplaySettingsW(monitor.id.c_str(), ENUM_CURRENT_SETTINGS, &mode)) {
        message = PanelUi::Localize("Cannot query the current display mode");
        return false;
    }
    if (mode.dmDisplayFrequency == hz) { message = PanelUi::Localize("Refresh rate already active"); return true; }
    DEVMODEW targetMode = mode;
    targetMode.dmDisplayFrequency = hz;
    targetMode.dmFields = DM_DISPLAYFREQUENCY;
    const LONG result = ChangeDisplaySettingsExW(monitor.id.c_str(), &targetMode, nullptr, CDS_UPDATEREGISTRY, nullptr);
    if (result != DISP_CHANGE_SUCCESSFUL) {
        char text[128]{};
        std::snprintf(text, sizeof(text),
            PanelUi::Tr("Display rejected %u Hz (code %ld)", "Дисплей отклонил %u Гц (код %ld)"),
            hz, result);
        message = text;
        diag::warn("display refresh rate rejected device=%ls hz=%u code=%ld", monitor.id.c_str(), hz, result);
        return false;
    }
    char text[128]{};
    std::snprintf(text, sizeof(text),
        PanelUi::Tr("Refresh rate set to %u Hz", "Частота обновления установлена: %u Гц"), hz);
    message = text;
    diag::info("display refresh rate device=%ls hz=%u applied", monitor.id.c_str(), hz);
    return true;
}

struct EspSettings {
    bool enabled{true};
    bool boxes{true};
    bool skeletons{true};
    bool names{true};
    bool distance{true};
    bool health{true};
    bool shields{true};
    bool snaplines{false};
    bool show_local{false};
    bool bots{true};
    bool show_classes{false};
    float bot_max_distance{1000.f};
    bool debug_all_classes{false};
    float debug_classes_distance{100.f};
    std::array<float, 3> bot_color{1.00f, 0.62f, 0.16f};
    std::array<float, 3> dead_bot_color{0.55f, 0.55f, 0.60f};
    std::array<float, 3> knocked_color{1.00f, 0.78f, 0.20f};
    std::array<float, 3> dead_player_color{0.55f, 0.55f, 0.60f};
    std::array<float, 3> visible_box_color{0.35f, 0.93f, 0.43f};
    std::array<float, 3> invisible_box_color{0.93f, 0.35f, 0.35f};
    std::array<float, 3> visible_skeleton_color{0.35f, 0.93f, 0.43f};
    std::array<float, 3> invisible_skeleton_color{0.93f, 0.35f, 0.35f};
    std::array<float, 3> visible_name_color{0.35f, 0.93f, 0.43f};
    std::array<float, 3> invisible_name_color{0.93f, 0.35f, 0.35f};
    std::array<float, 3> visible_distance_color{0.35f, 0.93f, 0.43f};
    std::array<float, 3> invisible_distance_color{0.93f, 0.35f, 0.35f};
    std::array<float, 3> visible_snapline_color{0.35f, 0.93f, 0.43f};
    std::array<float, 3> invisible_snapline_color{0.93f, 0.35f, 0.35f};
    bool dead_bots{true};
    bool dead_bot_tag{true};
    bool dead_players{true};
    bool dead_boxes{true};
    bool dead_skeletons{true};
    bool dead_names{true};
    bool dead_tag{true};
    bool dead_distance{true};
    bool knocked_tag{true};
    bool visibility_check{true};
    float max_distance{300.f};
    float name_size{14.f};
    float name_offset{3.f};
    float skeleton_thickness{1.5f};
    float box_thickness{1.0f};
    bool distance_color_by_distance{true};
    bool snapline_color_by_distance{false};
    int snapline_origin{0};
    int box_style{0};
    int health_mode{2};
    int health_bar_pos{0};
    float health_bar_width{4.f};
    float health_bar_length{0.f};
    int shield_mode{1};
    int shield_bar_pos{0};
    float shield_bar_width{4.f};
    float shield_bar_length{0.f};
    bool battle_mode{false};
    unsigned battle_mode_key{VK_F1};
    int battle_mode_activation{0};
    bool battle_mode_boxes{true};
    bool battle_mode_skeletons{true};
    bool battle_mode_names{true};
    bool battle_mode_distance{true};
    bool battle_mode_health{true};
    bool battle_mode_snaplines{true};
    bool battle_mode_bots{true};
    bool battle_mode_dead_bots{true};
    bool battle_mode_dead_players{true};
    bool battle_mode_local{true};
    bool battle_mode_loot{true};
};

struct RadarSettings {
    bool enabled{true};
    bool rings{true};
    bool show_bots{false};
    bool show_dead_bots{true};
    bool show_player_names{true};
    bool show_dead_player_names{true};
    bool show_bot_names{true};
    float range{80.f};
    float size{170.f};
    float pos_x{16.f};
    float pos_y{64.f};
    std::array<float, 3> visible_color{0.35f, 0.93f, 0.43f};
    std::array<float, 3> invisible_color{0.93f, 0.35f, 0.35f};
    std::array<float, 3> knocked_color{1.00f, 0.78f, 0.20f};
    std::array<float, 3> dead_player_color{0.55f, 0.55f, 0.60f};
    std::array<float, 3> bot_color{1.00f, 0.62f, 0.16f};
    std::array<float, 3> dead_bot_color{0.55f, 0.55f, 0.60f};
};

struct LootSettings {
    bool enabled{true};
    unsigned activation_key{0}; // 0 = unbound: loot follows Enabled only
    int activation{0};          // 0 = Hold, 1 = Toggle
    bool hide_opened_containers{false};
};

struct AimSettings {
    bool enabled{false};
    bool draw_fov{true};
    float fov_radius{150.f};
    float max_distance{300.f};
    float speed{1.00f};
    float smoothness{0.35f};
    int smooth_algorithm{0};   // 0 EMA, 1 Linear, 2 Bezier, 3 ABCurves
    float curve_speed{1.00f};  // 0.25 .. 3.0 for Linear / Bezier / ABCurves
    float bezier_bend{0.35f};  // 0.0 .. 1.0
    float abcurves_scale{1.00f}; // 0.25 .. 4.0
    bool abcurves_renderer{false};
    int abcurves_seed{0};
    unsigned hold_key{VK_RBUTTON};       // activation for human players
    unsigned bot_hold_key{VK_RBUTTON};   // activation for ARC bots (separate key)
    bool check_visibility{true};         // skip targets known to be invisible
    bool makcu_auto_connect{false};
    char makcu_port[16]{};
    int makcu_baud_index{0};
    int makcu_command_index{0};
};

void release_target() {
    if (target) { target->Release(); target = nullptr; }
}

bool create_target() {
    ID3D11Texture2D* buffer{};
    if (FAILED(swapChain->GetBuffer(0, IID_PPV_ARGS(&buffer)))) return false;
    const auto result = device->CreateRenderTargetView(buffer, nullptr, &target);
    buffer->Release();
    return SUCCEEDED(result);
}

void cleanup_device() {
    release_target();
    if (swapChain) { swapChain->Release(); swapChain = nullptr; }
    if (context) { context->Release(); context = nullptr; }
    if (device) { device->Release(); device = nullptr; }
}

bool create_device(HWND window) {
    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferCount = 2;
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.OutputWindow = window;
    desc.SampleDesc.Count = 1;
    desc.Windowed = TRUE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    const D3D_FEATURE_LEVEL levels[]{D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    auto result = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
        levels, 2, D3D11_SDK_VERSION, &desc, &swapChain, &device, nullptr, &context);
    if (result == DXGI_ERROR_UNSUPPORTED)
        result = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
            levels, 2, D3D11_SDK_VERSION, &desc, &swapChain, &device, nullptr, &context);
    if (SUCCEEDED(result)) {
        IDXGIDevice1* latencyDevice{};
        if (SUCCEEDED(device->QueryInterface(IID_PPV_ARGS(&latencyDevice)))) {
            latencyDevice->SetMaximumFrameLatency(1);
            latencyDevice->Release();
        }
    }
    return SUCCEEDED(result) && create_target();
}

} // namespace

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

LRESULT WINAPI WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(overlayGui);
    const auto handled = ImGui_ImplWin32_WndProcHandler(window, message, wParam, lParam);
    ImGui::SetCurrentContext(previous);
    if (handled) return TRUE;
    switch (message) {
    case WM_SIZE:
        if (wParam != SIZE_MINIMIZED) { resizeWidth = LOWORD(lParam); resizeHeight = HIWORD(lParam); }
        return 0;
    case WM_DISPLAYCHANGE: monitorsChanged = true; return 0;
    case WM_ERASEBKGND: return 1;
    case WM_QUERYENDSESSION:
        RestoreTaskbarsFromFocus();
        return TRUE;
    case WM_ENDSESSION:
        RestoreTaskbarsFromFocus();
        return 0;
    case WM_CLOSE:
    case WM_DESTROY:
        RestoreTaskbarsFromFocus();
        PostQuitMessage(0);
        return 0;
    case WM_SYSCOMMAND: if ((wParam & 0xfff0) == SC_KEYMENU) return 0; break;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

void bind_color(IniSettings& settings, const wchar_t* section, const wchar_t* prefix, float* color) {
    const wchar_t* channels[3]{L"R", L"G", L"B"};
    for (int i = 0; i < 3; ++i) {
        const std::wstring key = std::wstring(prefix) + channels[i];
        settings.Bind(section, key.c_str(), color[i], 0.f, 1.f);
    }
}

// Russian display for DMA/MAKCU/input status strings (dynamic prefixes included).
std::string localize_status(const std::string& status) {
    if (PanelUi::Language() != 1 || status.empty()) return status;
    const std::string localized = PanelUi::Localize(status.c_str());
    if (localized != status) return localized;
    struct Prefix { const char* en; const char* ru; };
    static constexpr Prefix prefixes[]{
        {"Missing runtime file: ", "Нет файла среды выполнения: "},
        {"Backend load failed, Windows error ", "Ошибка загрузки бэкенда, код Windows "},
        {"Target unavailable; waiting for ", "Цель недоступна; ожидание "},
        {"Target exited; waiting for ", "Процесс завершился; ожидание "},
        {"Disconnected: no port", "Отключено: порт не выбран"},
        {"Disconnected: bad baud", "Отключено: неверная скорость"},
        {"Disconnected: ", "Отключено: "},
        {"Connected: MAKCU verified (", "Подключено: MAKCU подтверждён ("},
        {"Connected: ", "Подключено: "},
    };
    for (const auto& prefix : prefixes) {
        const std::size_t length = std::strlen(prefix.en);
        if (status.rfind(prefix.en, 0) == 0) return std::string(prefix.ru) + status.substr(length);
    }
    return localized;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR commandLine, int) {
    ImGui_ImplWin32_EnableDpiAwareness();
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    wchar_t executable[32768]{};
    GetModuleFileNameW(nullptr, executable, 32768);
    const auto executableDir = std::filesystem::path(executable).parent_path();
    diag::init(executableDir.wstring());
    diag::install_crash_handler();
    diag::info("=== Free DMA Arc Raiders start build=%s %s exe=%ls ===", __DATE__, __TIME__, executable);
    const std::filesystem::path customItemsPath = executableDir / L"custom_items.json";
    {
        if (base::load_custom_items(customItemsPath)) {
            const auto& cfg = base::custom_items();
            diag::info("loot layout loaded: %zu groups, %zu categories, %zu entries (%ls)",
                cfg.big_classes.size(), cfg.mini_classes.size(), cfg.items.size(), customItemsPath.c_str());
        } else {
            diag::warn("loot layout not loaded: %ls", customItemsPath.c_str());
        }
    }

    const std::wstring args = commandLine ? commandLine : L"";
    const bool smokeConnect = args.find(L"--smoke-connect") != std::wstring::npos;
    const bool smoke = smokeConnect || args.find(L"--smoke") != std::wstring::npos;
    const bool connectAtStart = args.find(L"--connect") != std::wstring::npos;

    SetLastError(0);
    HANDLE singleInstance = CreateMutexW(nullptr, TRUE, L"Local\\BasePanel_SingleInstance");
    if (singleInstance && GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(singleInstance);
        diag::warn("second Free DMA Arc Raiders instance rejected (single-instance mutex held)");
        MessageBoxW(nullptr, L"Free DMA Arc Raiders is already running.", L"Free DMA Arc Raiders", MB_OK | MB_ICONWARNING | MB_TOPMOST);
        diag::shutdown();
        return 0;
    }

    RefreshMonitors();
    if (monitors.empty()) {
        diag::error("no monitors detected");
        diag::shutdown();
        return 1;
    }
    const auto config = (executableDir / L"panel.ini").wstring();
    wchar_t savedMonitor[64]{};
    GetPrivateProfileStringW(L"Display", L"Monitor", L"", savedMonitor, 64, config.c_str());
    int selected = 0;
    for (int i = 0; i < static_cast<int>(monitors.size()); ++i)
        if (monitors[i].id == savedMonitor) selected = i;
    RECT rect = monitors[selected].rect;
    diag::info("monitors=%zu selected=%d monitor=%s %ldx%ld@%uHz", monitors.size(), selected,
        monitors[selected].name.c_str(), rect.right - rect.left, rect.bottom - rect.top, monitors[selected].hz);

    WNDCLASSEXW wc{sizeof(wc), CS_CLASSDC, WindowProc, 0, 0, instance, nullptr, nullptr, nullptr, nullptr,
        L"BasePanelOverlay", nullptr};
    RegisterClassExW(&wc);
    HWND window = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE,
        wc.lpszClassName, L"Free DMA Arc Raiders Overlay", WS_POPUP, rect.left, rect.top,
        rect.right - rect.left, rect.bottom - rect.top, nullptr, nullptr, instance, nullptr);
    if (!window) return 1;
    SetLayeredWindowAttributes(window, RGB(0, 0, 0), 255, LWA_ALPHA);
    MARGINS margins{-1};
    DwmExtendFrameIntoClientArea(window, &margins);
    if (!create_device(window)) {
        cleanup_device();
        DestroyWindow(window);
        UnregisterClassW(wc.lpszClassName, instance);
        return 1;
    }

    IMGUI_CHECKVERSION();
    overlayGui = ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    auto load_font = [&](const std::filesystem::path& path) -> ImFont* {
        std::error_code error;
        if (!std::filesystem::is_regular_file(path, error)) return nullptr;
        ImFontConfig fontConfig;
        fontConfig.Flags |= ImFontFlags_NoLoadError;
        const auto utf8 = path.u8string();
        return io.Fonts->AddFontFromFileTTF(reinterpret_cast<const char*>(utf8.c_str()), 14.f,
            &fontConfig, io.Fonts->GetGlyphRangesCyrillic());
    };
    ImFont* uiFont = load_font(executableDir / L"font.ttf");
    if (!uiFont) {
        wchar_t windowsDirectory[MAX_PATH]{};
        GetWindowsDirectoryW(windowsDirectory, MAX_PATH);
        uiFont = load_font(std::filesystem::path(windowsDirectory) / L"Fonts" / L"segoeui.ttf");
    }
    io.FontDefault = uiFont ? uiFont : io.Fonts->AddFontDefault();
    PanelUi::Theme();
    {
        // No anti-aliasing for anything drawn in the overlay context: ESP
        // lines, skeletons, boxes, bars, snaplines, circles, HUD primitives.
        ImGuiStyle& overlayStyle = ImGui::GetStyle();
        overlayStyle.AntiAliasedLines = false;
        overlayStyle.AntiAliasedLineEnds = false;
        overlayStyle.AntiAliasedFill = false;
        overlayStyle.AntiAliasedLinesUseTex = false;
    }
    ImGui_ImplWin32_Init(window);
    ImGui_ImplDX11_Init(device, context);

    MenuWindow menu;
    if (!menu.Create(instance, device, context, config, executableDir / L"font.ttf")) {
        ImGui::SetCurrentContext(overlayGui);
        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        overlayGui = nullptr;
        cleanup_device();
        DestroyWindow(window);
        UnregisterClassW(wc.lpszClassName, instance);
        return 1;
    }
    ImGui::SetCurrentContext(overlayGui);
    ShowWindow(window, SW_SHOWNOACTIVATE);
    UpdateWindow(window);
    // Persistent settings (panel.ini, next to the executable).
    auto game = base::create_arc_game();
    IniSettings settings(config);
    char processName[128]{"PioneerGame.exe"};
    char moduleName[128]{};
    bool autoConnect{false};
    bool overlayHud{true};
    bool focusMode{false};
    unsigned menuKey{VK_INSERT};
    unsigned exitKey{VK_END};
    unsigned reconnectKey{0};
    unsigned fuserKey{0};
    float renderHz{300.f};
    float updateHz{60.f};
    unsigned watchedKey{VK_RBUTTON};
    EspSettings esp;
    LootSettings loot;
    AimSettings aim;
    RadarSettings radar;

    settings.Bind(L"Display", L"OverlayHud", overlayHud);
    settings.Bind(L"Display", L"FocusMode", focusMode);
    settings.Bind(L"Display", L"RenderHz", renderHz, 30.f, 300.f);
    settings.Bind(L"Hotkeys", L"MenuKey", menuKey, 0u, 255u);
    settings.Bind(L"Hotkeys", L"ExitKey", exitKey, 0u, 255u);
    settings.Bind(L"Hotkeys", L"ReconnectKey", reconnectKey, 0u, 255u);
    settings.Bind(L"Hotkeys", L"FuserModeKey", fuserKey, 0u, 255u);
    settings.BindText(L"DMA", L"Process", processName, sizeof(processName));
    if (game && game->process_name()) {
        // A panel.ini carried over from another game (for example deadlock.exe)
        // must not keep this ARC-only module pointed at the wrong process.
        char previous[128]{};
        std::snprintf(previous, sizeof(previous), "%s", processName);
        if (base::enforce_process_name(processName, sizeof(processName), game->process_name()))
            diag::warn("DMA process '%s' does not match %s; using %s",
                previous, game->name(), game->process_name());
    }
    settings.BindText(L"DMA", L"Module", moduleName, sizeof(moduleName));
    settings.Bind(L"DMA", L"AutoConnect", autoConnect);
    settings.Bind(L"DMA", L"UpdateRateHz", updateHz, 5.f, 300.f);
    settings.Bind(L"Input", L"WatchedKey", watchedKey, 1u, 255u);
    settings.Bind(L"ESP", L"Enabled", esp.enabled);
    settings.Bind(L"ESP", L"Boxes", esp.boxes);
    settings.Bind(L"ESP", L"Skeletons", esp.skeletons);
    settings.Bind(L"ESP", L"Names", esp.names);
    settings.Bind(L"ESP", L"Distance", esp.distance);
    settings.Bind(L"ESP", L"Health", esp.health);
    settings.Bind(L"ESP", L"Shields", esp.shields);
    settings.Bind(L"ESP", L"Snaplines", esp.snaplines);
    settings.Bind(L"ESP", L"ShowLocal", esp.show_local);
    settings.Bind(L"ESP", L"Bots", esp.bots);
    settings.Bind(L"ESP", L"ShowClasses", esp.show_classes);
    settings.Bind(L"ESP", L"BotMaxDistance", esp.bot_max_distance, 10.f, 2000.f);
    settings.Bind(L"ESP", L"DebugAllClasses", esp.debug_all_classes);
    settings.Bind(L"ESP", L"DebugClassesDistance", esp.debug_classes_distance, 10.f, 500.f);
    bind_color(settings, L"ESP", L"BotColor", esp.bot_color.data());
    bind_color(settings, L"ESP", L"DeadBotColor", esp.dead_bot_color.data());
    bind_color(settings, L"ESP", L"KnockedColor", esp.knocked_color.data());
    bind_color(settings, L"ESP", L"DeadPlayerColor", esp.dead_player_color.data());
    bind_color(settings, L"ESP", L"VisibleBoxColor", esp.visible_box_color.data());
    bind_color(settings, L"ESP", L"InvisibleBoxColor", esp.invisible_box_color.data());
    bind_color(settings, L"ESP", L"VisibleSkeletonColor", esp.visible_skeleton_color.data());
    bind_color(settings, L"ESP", L"InvisibleSkeletonColor", esp.invisible_skeleton_color.data());
    bind_color(settings, L"ESP", L"VisibleNameColor", esp.visible_name_color.data());
    bind_color(settings, L"ESP", L"InvisibleNameColor", esp.invisible_name_color.data());
    bind_color(settings, L"ESP", L"VisibleDistanceColor", esp.visible_distance_color.data());
    bind_color(settings, L"ESP", L"InvisibleDistanceColor", esp.invisible_distance_color.data());
    bind_color(settings, L"ESP", L"VisibleSnaplineColor", esp.visible_snapline_color.data());
    bind_color(settings, L"ESP", L"InvisibleSnaplineColor", esp.invisible_snapline_color.data());
    settings.Bind(L"ESP", L"DeadBots", esp.dead_bots);
    settings.Bind(L"ESP", L"DeadBotTag", esp.dead_bot_tag);
    settings.Bind(L"ESP", L"DeadPlayers", esp.dead_players);
    settings.Bind(L"ESP", L"DeadBoxes", esp.dead_boxes);
    settings.Bind(L"ESP", L"DeadSkeletons", esp.dead_skeletons);
    settings.Bind(L"ESP", L"DeadNames", esp.dead_names);
    settings.Bind(L"ESP", L"DeadTag", esp.dead_tag);
    settings.Bind(L"ESP", L"DeadDistance", esp.dead_distance);
    settings.Bind(L"ESP", L"KnockedTag", esp.knocked_tag);
    settings.Bind(L"ESP", L"VisibilityCheck", esp.visibility_check);
    settings.Bind(L"ESP", L"MaxDistance", esp.max_distance, 10.f, 1000.f);
    settings.Bind(L"ESP", L"NameSize", esp.name_size, 8.f, 36.f);
    settings.Bind(L"ESP", L"NameOffset", esp.name_offset, 0.f, 40.f);
    settings.Bind(L"ESP", L"SkeletonThickness", esp.skeleton_thickness, 1.f, 2.5f);
    settings.Bind(L"ESP", L"DistanceColorByDistance", esp.distance_color_by_distance);
    settings.Bind(L"ESP", L"SnaplineColorByDistance", esp.snapline_color_by_distance);
    settings.Bind(L"ESP", L"SnaplineOrigin", esp.snapline_origin, 0, 2);
    settings.Bind(L"ESP", L"BoxStyle", esp.box_style, 0, 1);
    settings.Bind(L"ESP", L"BoxThickness", esp.box_thickness, 1.f, 5.f);
    settings.Bind(L"ESP", L"HealthMode", esp.health_mode, 0, 2);
    settings.Bind(L"ESP", L"HealthBarPos", esp.health_bar_pos, 0, 3);
    settings.Bind(L"ESP", L"HealthBarWidth", esp.health_bar_width, 1.f, 24.f);
    settings.Bind(L"ESP", L"HealthBarLength", esp.health_bar_length, 0.f, 400.f);
    settings.Bind(L"ESP", L"ShieldMode", esp.shield_mode, 0, 2);
    settings.Bind(L"ESP", L"ShieldBarPos", esp.shield_bar_pos, 0, 3);
    settings.Bind(L"ESP", L"ShieldBarWidth", esp.shield_bar_width, 1.f, 24.f);
    settings.Bind(L"ESP", L"ShieldBarLength", esp.shield_bar_length, 0.f, 400.f);
    settings.Bind(L"ESP", L"BattleMode", esp.battle_mode);
    settings.Bind(L"ESP", L"BattleModeKey", esp.battle_mode_key, 1u, 255u);
    settings.Bind(L"ESP", L"BattleModeActivation", esp.battle_mode_activation, 0, 1);
    settings.Bind(L"ESP", L"BattleModeBoxes", esp.battle_mode_boxes);
    settings.Bind(L"ESP", L"BattleModeSkeletons", esp.battle_mode_skeletons);
    settings.Bind(L"ESP", L"BattleModeNames", esp.battle_mode_names);
    settings.Bind(L"ESP", L"BattleModeDistance", esp.battle_mode_distance);
    settings.Bind(L"ESP", L"BattleModeHealth", esp.battle_mode_health);
    settings.Bind(L"ESP", L"BattleModeSnaplines", esp.battle_mode_snaplines);
    settings.Bind(L"ESP", L"BattleModeBots", esp.battle_mode_bots);
    settings.Bind(L"ESP", L"BattleModeDeadBots", esp.battle_mode_dead_bots);
    settings.Bind(L"ESP", L"BattleModeDeadPlayers", esp.battle_mode_dead_players);
    settings.Bind(L"ESP", L"BattleModeLocal", esp.battle_mode_local);
    settings.Bind(L"ESP", L"BattleModeLoot", esp.battle_mode_loot);
    settings.Bind(L"LOOT", L"Enabled", loot.enabled);
    settings.Bind(L"LOOT", L"ActivationKey", loot.activation_key, 0u, 255u);
    settings.Bind(L"LOOT", L"ActivationMode", loot.activation, 0, 1);
    settings.Bind(L"LOOT", L"HideOpenedContainers", loot.hide_opened_containers);
    settings.Bind(L"AIM", L"Enabled", aim.enabled);
    settings.Bind(L"AIM", L"DrawFov", aim.draw_fov);
    settings.Bind(L"AIM", L"FovRadius", aim.fov_radius, 10.f, 800.f);
    settings.Bind(L"AIM", L"MaxDistance", aim.max_distance, 10.f, 1000.f);
    settings.Bind(L"AIM", L"Speed", aim.speed, 0.05f, 5.f);
    settings.Bind(L"AIM", L"Smoothness", aim.smoothness, 0.f, 0.95f);
    settings.Bind(L"AIM", L"SmoothAlgorithm", aim.smooth_algorithm, 0, 3);
    settings.Bind(L"AIM", L"CurveSpeed", aim.curve_speed, 0.25f, 3.f);
    settings.Bind(L"AIM", L"BezierBend", aim.bezier_bend, 0.f, 1.f);
    settings.Bind(L"AIM", L"ABCurvesScale", aim.abcurves_scale, 0.25f, 4.f);
    settings.Bind(L"AIM", L"ABCurvesRenderer", aim.abcurves_renderer);
    settings.Bind(L"AIM", L"ABCurvesSeed", aim.abcurves_seed, 0, 1000000);
    settings.Bind(L"AIM", L"HoldKey", aim.hold_key, 1u, 255u);
    settings.Bind(L"AIM", L"BotHoldKey", aim.bot_hold_key, 1u, 255u);
    settings.Bind(L"AIM", L"CheckVisibility", aim.check_visibility);
    settings.Bind(L"AIM", L"MakcuAutoConnect", aim.makcu_auto_connect);
    settings.BindText(L"AIM", L"MakcuPort", aim.makcu_port, sizeof(aim.makcu_port));
    settings.Bind(L"AIM", L"MakcuBaud", aim.makcu_baud_index, 0, 1);
    settings.Bind(L"AIM", L"MakcuCommand", aim.makcu_command_index, 0, 1);
    {
        // Legacy ShowNames=0 disabled all radar names; map it to the new per-category toggles.
        wchar_t legacyNames[8]{};
        GetPrivateProfileStringW(L"RADAR", L"ShowNames", L"1", legacyNames, 8, config.c_str());
        if (legacyNames[0] == L'0' && legacyNames[1] == 0) {
            radar.show_player_names = false;
            radar.show_dead_player_names = false;
            radar.show_bot_names = false;
        }
    }
    settings.Bind(L"RADAR", L"Enabled", radar.enabled);
    settings.Bind(L"RADAR", L"Rings", radar.rings);
    settings.Bind(L"RADAR", L"ShowBots", radar.show_bots);
    settings.Bind(L"RADAR", L"ShowDeadBots", radar.show_dead_bots);
    settings.Bind(L"RADAR", L"ShowPlayerNames", radar.show_player_names);
    settings.Bind(L"RADAR", L"ShowDeadPlayerNames", radar.show_dead_player_names);
    settings.Bind(L"RADAR", L"ShowBotNames", radar.show_bot_names);
    settings.Bind(L"RADAR", L"Range", radar.range, 10.f, 500.f);
    settings.Bind(L"RADAR", L"Size", radar.size, 80.f, 360.f);
    settings.Bind(L"RADAR", L"PosX", radar.pos_x, 0.f, 8000.f);
    settings.Bind(L"RADAR", L"PosY", radar.pos_y, 0.f, 8000.f);
    bind_color(settings, L"RADAR", L"VisibleColor", radar.visible_color.data());
    bind_color(settings, L"RADAR", L"InvisibleColor", radar.invisible_color.data());
    bind_color(settings, L"RADAR", L"KnockedColor", radar.knocked_color.data());
    bind_color(settings, L"RADAR", L"DeadColor", radar.dead_player_color.data());
    bind_color(settings, L"RADAR", L"BotColor", radar.bot_color.data());
    bind_color(settings, L"RADAR", L"DeadBotColor", radar.dead_bot_color.data());
    // If panel.ini is absent (or empty), write a complete default config once at startup.
    settings.WriteDefaultsIfMissing();
    // Global hotkeys: Menu Key, Exit Key, Reconnect, Fuser mode. Each bind is a
    // Windows hotkey (works even when the game is focused); 0 = unbound.
    constexpr int kHotkeyMenu = 1, kHotkeyExit = 2, kHotkeyReconnect = 3, kHotkeyFuser = 4;
    std::array<bool, 5> hotkeyRegistered{};
    auto hotkey_vk_for = [&](int id) -> unsigned {
        if (id == kHotkeyMenu) return menuKey;
        if (id == kHotkeyExit) return exitKey;
        if (id == kHotkeyReconnect) return reconnectKey;
        if (id == kHotkeyFuser) return fuserKey;
        return 0;
    };
    auto unregister_hotkeys = [&]() {
        for (int id = kHotkeyMenu; id <= kHotkeyFuser; ++id) {
            if (hotkeyRegistered[static_cast<std::size_t>(id)]) {
                UnregisterHotKey(window, id);
                hotkeyRegistered[static_cast<std::size_t>(id)] = false;
            }
        }
    };
    auto register_hotkeys = [&]() {
        unregister_hotkeys();
        for (int id = kHotkeyMenu; id <= kHotkeyFuser; ++id) {
            const unsigned vk = hotkey_vk_for(id);
            if (vk == 0) continue;
            hotkeyRegistered[static_cast<std::size_t>(id)] = RegisterHotKey(window, id, MOD_NOREPEAT, vk) != FALSE;
            if (!hotkeyRegistered[static_cast<std::size_t>(id)])
                diag::warn("global hotkey unavailable id=%d key=%s", id, key_name(vk).c_str());
        }
    };
    auto hotkeys_available = [&]() {
        for (int id = kHotkeyMenu; id <= kHotkeyFuser; ++id)
            if (hotkey_vk_for(id) != 0 && !hotkeyRegistered[static_cast<std::size_t>(id)]) return false;
        return true;
    };
    register_hotkeys();

    DmaClient dma;
    base::GameSampler sampler;
    sampler.start(&dma, game.get(), updateHz);
    base::MakcuSerial makcu;
    const unsigned kMakcuBaud[2]{4000000u, 115200u};
    auto connect_target = [&]() {
        if (game && game->process_name() &&
            base::enforce_process_name(processName, sizeof(processName), game->process_name()))
            diag::warn("DMA process corrected to %s for %s", game->process_name(), game->name());
        dma.Connect(processName);
    };
    if (autoConnect || connectAtStart || smokeConnect) connect_target();

    std::vector<std::string> comPorts = base::list_com_ports();
    std::vector<std::string> lastComPorts = comPorts;
    std::vector<std::string> makcuRejectedPorts;
    bool makcuAutoSuppressed = false;
    auto nextComPortRefresh = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    auto nextMakcuAuto = std::chrono::steady_clock::now();
    if (aim.makcu_port[0] == 0 && !comPorts.empty())
        std::snprintf(aim.makcu_port, sizeof(aim.makcu_port), "%s", comPorts[0].c_str());
    {
        std::string portList;
        for (const auto& port : comPorts) {
            if (!portList.empty()) portList += ", ";
            portList += port;
        }
        diag::info("COM ports detected: %zu (%s), selected port=%s", comPorts.size(), portList.c_str(), aim.makcu_port);
    }
    int keyCaptureTarget = 0; // 1 aim players key, 2 overlay Battle Mode, 3 Loot activation, 4 aim bots key
    DmaKeyBitmap keyCapturePrevious{};
    bool keyCapturePreviousValid = false;
    int hotkeyCaptureTarget = 0; // 1 Menu Key, 2 Exit Key, 3 Reconnect, 4 Fuser mode
    std::array<bool, 256> hotkeyCapturePrevious{};
    bool pendingReconnect = false;

    auto draw_hotkey_bind = [&](const char* label, unsigned& key, int target_id, float width) {
        const bool capturing = hotkeyCaptureTarget == target_id;
        std::string text(PanelUi::Localize(label));
        text += ": ";
        text += capturing ? PanelUi::Localize("press a key...") : PanelUi::Localize(key_name(key).c_str());
        if (PanelUi::Button(text.c_str(), width)) {
            if (capturing) {
                hotkeyCaptureTarget = 0;
                register_hotkeys();
            } else {
                hotkeyCaptureTarget = target_id;
                unregister_hotkeys(); // do not fire the old bind while capturing a new key
                for (int vk = 0; vk < 256; ++vk)
                    hotkeyCapturePrevious[static_cast<std::size_t>(vk)] = (GetAsyncKeyState(vk) & 0x8000) != 0;
            }
        }
        if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
            key = 0;
            if (hotkeyCaptureTarget == target_id) hotkeyCaptureTarget = 0;
            register_hotkeys();
            diag::info("hotkey bind cleared: %s", label);
        }
        if (capturing) {
            PanelUi::Hint("Click the bind and press the desired keyboard key; right-click the bind to clear it.");
        }
    };
    auto poll_hotkey_capture = [&]() {
        if (hotkeyCaptureTarget == 0) return;
        for (int vk = 1; vk < 256; ++vk) {
            if (!hotkey_vk_allowed(static_cast<unsigned>(vk))) continue;
            const bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
            const bool wasDown = hotkeyCapturePrevious[static_cast<std::size_t>(vk)];
            hotkeyCapturePrevious[static_cast<std::size_t>(vk)] = down;
            if (!down || wasDown) continue;
            if (hotkeyCaptureTarget == 1) menuKey = static_cast<unsigned>(vk);
            else if (hotkeyCaptureTarget == 2) exitKey = static_cast<unsigned>(vk);
            else if (hotkeyCaptureTarget == 3) reconnectKey = static_cast<unsigned>(vk);
            else if (hotkeyCaptureTarget == 4) fuserKey = static_cast<unsigned>(vk);
            hotkeyCaptureTarget = 0;
            register_hotkeys();
            diag::info("hotkey bind updated id=%d key=%s", vk, key_name(static_cast<unsigned>(vk)).c_str());
            break;
        }
    };
    bool battleToggle = false, battlePrevDown = false;
    bool lootToggle = true, lootPrevDown = false;

    auto draw_key_capture = [&](const char* label, unsigned& key, int target_id, float width) {
        const bool capturing = keyCaptureTarget == target_id;
        std::string text(PanelUi::Localize(label));
        text += ": ";
        text += capturing ? PanelUi::Localize("press a button...") : PanelUi::Localize(key_name(key).c_str());
        if (PanelUi::Button(text.c_str(), width)) {
            if (capturing) {
                keyCaptureTarget = 0;
                keyCapturePreviousValid = false;
            } else {
                keyCaptureTarget = target_id;
                keyCapturePreviousValid = false;
            }
        }
        if (capturing) {
            PanelUi::Hint("Press the desired mouse button or key on the target; the key is read through DMA input. Click the box again to cancel.");
        }
    };
    auto poll_key_capture = [&](const DmaInputSnapshot& input) {
        if (keyCaptureTarget == 0) { keyCapturePreviousValid = false; return; }
        const auto captureNow = std::chrono::steady_clock::now();
        if (!input.Fresh(captureNow)) { keyCapturePreviousValid = false; return; }
        if (!keyCapturePreviousValid) {
            keyCapturePrevious = input.keys;
            keyCapturePreviousValid = true;
            return;
        }
        for (unsigned vk = 1; vk < 256; ++vk) {
            if (!DmaKeyPressed(input.keys, vk) || DmaKeyPressed(keyCapturePrevious, vk)) continue;
            if (keyCaptureTarget == 1) aim.hold_key = vk;
            else if (keyCaptureTarget == 2) esp.battle_mode_key = vk;
            else if (keyCaptureTarget == 3) loot.activation_key = vk;
            else if (keyCaptureTarget == 4) aim.bot_hold_key = vk;
            keyCaptureTarget = 0;
            keyCapturePreviousValid = false;
            break;
        }
        if (keyCaptureTarget != 0) keyCapturePrevious = input.keys;
    };

    bool running = true;
    bool showMenu = true;
    bool relocate = true;
    bool focusModeWasActive = false;
    std::string displayRateMessage;
    std::uint64_t selected_class_actor{};
    bool lootLayoutDirty{};
    std::string lootStatus;
    std::string copied_class;
    std::chrono::steady_clock::time_point copied_class_at{};
    char queriedModule[64]{};
    std::uint64_t moduleBaseResult{};
    bool moduleQueried = false;
    std::string lastSnapshotLog;
    auto lastSnapshotLogTime = std::chrono::steady_clock::now();
    base::AimCurveState aimState;
    bool aimWriteErrorLogged = false;
    unsigned renderedFrames = 0;
    float renderFps = 0.f;
    auto fpsMark = std::chrono::steady_clock::now();
    unsigned fpsFrames = 0;
    float renderMs = 0.f;
    FramePacer framePacer;
    auto nextRenderFrame = std::chrono::steady_clock::now();
    auto nextFocusTaskbarCheck = std::chrono::steady_clock::now();

    while (running) {
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) {
                running = false;
                break;
            }
            if (message.message == WM_HOTKEY) {
                if (message.wParam == kHotkeyMenu) {
                    showMenu = !showMenu;
                    menu.Show(showMenu);
                } else if (message.wParam == kHotkeyExit) {
                    running = false;
                } else if (message.wParam == kHotkeyReconnect) {
                    pendingReconnect = true;
                } else if (message.wParam == kHotkeyFuser) {
                    focusMode = !focusMode;
                    diag::info("fuser mode toggled by hotkey: %s", focusMode ? "on" : "off");
                }
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (menu.Closed()) running = false;
        if (!running) break;

        if (monitorsChanged) {
            const auto oldId = monitors[selected].id;
            RefreshMonitors();
            if (monitors.empty()) break;
            selected = 0;
            for (int i = 0; i < static_cast<int>(monitors.size()); ++i)
                if (monitors[i].id == oldId) selected = i;
            relocate = true;
            monitorsChanged = false;
        }
        if (relocate) {
            rect = monitors[selected].rect;
            SetWindowPos(window, focusMode ? HWND_BOTTOM : HWND_TOPMOST, rect.left, rect.top,
                rect.right - rect.left, rect.bottom - rect.top, SWP_NOACTIVATE);
            resizeWidth = static_cast<UINT>(rect.right - rect.left);
            resizeHeight = static_cast<UINT>(rect.bottom - rect.top);
            relocate = false;
        }
        if (focusMode != focusModeWasActive) {
            focusModeWasActive = focusMode;
            if (focusMode) {
                // Focus background sits above the desktop but below normal app
                // windows, so open programs and the panel menu stay visible.
                SetWindowPos(window, HWND_BOTTOM, rect.left, rect.top,
                    rect.right - rect.left, rect.bottom - rect.top,
                    SWP_NOACTIVATE | SWP_SHOWWINDOW);
                HideTaskbarsForFocus();
            } else {
                RestoreTaskbarsFromFocus();
                SetWindowPos(window, HWND_TOPMOST, rect.left, rect.top,
                    rect.right - rect.left, rect.bottom - rect.top,
                    SWP_NOACTIVATE | SWP_SHOWWINDOW);
            }
        }
        if (resizeWidth && resizeHeight) {
            release_target();
            if (FAILED(swapChain->ResizeBuffers(0, resizeWidth, resizeHeight, DXGI_FORMAT_UNKNOWN, 0)) || !create_target()) break;
            resizeWidth = resizeHeight = 0;
        }

        dma.Poll();
        sampler.set_rate(updateHz);

        bool requestConnect = false;
        bool requestDisconnect = false;
        if (pendingReconnect && !dma.Busy()) {
            pendingReconnect = false;
            requestDisconnect = dma.Connected();
            requestConnect = true;
            diag::info("DMA reconnect requested by hotkey (was %s)", dma.Connected() ? "connected" : "disconnected");
        }
        base::Snapshot snapshot = sampler.latest();
        if (dma.Connected()) {
            const auto logNow = std::chrono::steady_clock::now();
            if (snapshot.status != lastSnapshotLog || logNow - lastSnapshotLogTime >= std::chrono::seconds(5)) {
                diag::info("snapshot: %s | entities=%zu | work=%.2f ms | hz=%.1f | render=%.0f fps (%.2f ms)",
                    snapshot.status.c_str(), snapshot.entities.size(), snapshot.work_ms, sampler.measured_rate(),
                    renderFps, renderMs);
                lastSnapshotLog = snapshot.status;
                lastSnapshotLogTime = logNow;
            }
        }
        const auto overlayInput = dma.Input();
        const auto inputNow = std::chrono::steady_clock::now();
        if (focusMode && inputNow >= nextFocusTaskbarCheck) {
            // Keep hiding the taskbar if Explorer restarts while Fuser mode is on.
            HideTaskbarsForFocus();
            nextFocusTaskbarCheck = inputNow + std::chrono::seconds(1);
        }
        const bool inputFresh = overlayInput.Fresh(inputNow);
        poll_key_capture(overlayInput);
        poll_hotkey_capture();

        if (inputNow >= nextComPortRefresh) {
            comPorts = base::list_com_ports();
            nextComPortRefresh = inputNow + std::chrono::seconds(2);
        }
        if (comPorts != lastComPorts) {
            lastComPorts = comPorts;
            makcuRejectedPorts.clear();
            nextMakcuAuto = inputNow;
        }
        if (aim.makcu_auto_connect && !makcu.connected() && !makcuAutoSuppressed && inputNow >= nextMakcuAuto) {
            nextMakcuAuto = inputNow + std::chrono::seconds(5);
            std::vector<std::string> candidates;
            if (aim.makcu_port[0]) candidates.emplace_back(aim.makcu_port);
            for (const auto& port : comPorts)
                if (std::find(candidates.begin(), candidates.end(), port) == candidates.end()) candidates.push_back(port);
            const unsigned baud = kMakcuBaud[std::clamp(aim.makcu_baud_index, 0, 1)];
            for (const auto& port : candidates) {
                if (std::find(makcuRejectedPorts.begin(), makcuRejectedPorts.end(), port) != makcuRejectedPorts.end()) continue;
                std::string error;
                if (!makcu.connect(port, baud, error)) continue;
                if (makcu.status().find("MAKCU") == std::string::npos) {
                    const std::string replyStatus = makcu.status();
                    makcu.disconnect();
                    makcuRejectedPorts.push_back(port);
                    diag::info("MAKCU auto-connect: port=%s baud=%u is not MAKCU (%s)", port.c_str(), baud, replyStatus.c_str());
                    continue;
                }
                std::snprintf(aim.makcu_port, sizeof(aim.makcu_port), "%s", port.c_str());
                diag::info("MAKCU auto-connected port=%s baud=%u status=%s", port.c_str(), baud, makcu.status().c_str());
                break;
            }
        }

        bool battleActive = false;
        if (esp.battle_mode) {
            if (!inputFresh) {
                battleActive = esp.battle_mode_activation == 1 ? battleToggle : false;
            } else {
                const bool down = overlayInput.KeyDown(esp.battle_mode_key);
                if (esp.battle_mode_activation == 1) {
                    if (down && !battlePrevDown) battleToggle = !battleToggle;
                    battlePrevDown = down;
                    battleActive = battleToggle;
                } else {
                    battlePrevDown = down;
                    battleActive = down;
                }
            }
        } else {
            battleToggle = false;
            battlePrevDown = false;
        }

        bool lootKeyActive = true;
        if (loot.activation_key != 0) {
            if (!inputFresh) {
                lootKeyActive = loot.activation == 1 ? lootToggle : false;
            } else {
                const bool down = overlayInput.KeyDown(loot.activation_key);
                if (loot.activation == 1) {
                    if (down && !lootPrevDown) lootToggle = !lootToggle;
                    lootPrevDown = down;
                    lootKeyActive = lootToggle;
                } else {
                    lootPrevDown = down;
                    lootKeyActive = down;
                }
            }
        } else {
            lootToggle = true;
            lootPrevDown = false;
            lootKeyActive = true;
        }

        PanelUi::Status uiStatus;
        uiStatus.connected = dma.Connected();
        uiStatus.snapshotValid = snapshot.valid;
        uiStatus.entities = static_cast<unsigned>(snapshot.entities.size());
        uiStatus.sampleHz = sampler.measured_rate();
        uiStatus.monitorHz = monitors[selected].hz;
        uiStatus.monitorWidth = static_cast<int>(rect.right - rect.left);
        uiStatus.monitorHeight = static_cast<int>(rect.bottom - rect.top);

        const bool menuFrame = showMenu && menu.BeginFrame();
        if (menuFrame) {
            ImGui::SetCurrentContext(menu.Gui());
            const int activeTab = PanelUi::Begin(menu.Handle(), dma.Connected(), uiStatus);
            const bool uiRussian = PanelUi::Language() == 1;
            PanelUi::SetHotkeyLabels(key_name(menuKey).c_str(), key_name(exitKey).c_str());

            const char* keyNames[18]{};
            for (size_t i = 0; i < kKeyChoices.size(); ++i) keyNames[i] = kKeyChoices[i].name;

            auto draw_input_content = [&]() {
                const auto input = dma.Input();
                const auto now = std::chrono::steady_clock::now();
                const bool fresh = input.Fresh(now);
                double ageMs = 0.0;
                if (input.captured.time_since_epoch().count() != 0 && now >= input.captured)
                    ageMs = std::chrono::duration<double, std::milli>(now - input.captured).count();
                if (PanelUi::BeginGroup("DMA input")) {
                    int watchedIndex = key_choice_index(watchedKey);
                    if (PanelUi::Combo("Watched key", &watchedIndex, keyNames, static_cast<int>(kKeyChoices.size())))
                        watchedKey = kKeyChoices[static_cast<std::size_t>(watchedIndex)].vk;
                    PanelUi::LabelValue("State", "%s", fresh
                        ? PanelUi::Localize(input.KeyDown(watchedKey) ? "DOWN" : "UP")
                        : PanelUi::Localize("NO DATA"));
                    PanelUi::LabelValue("Snapshot", "%s", input.valid
                        ? PanelUi::Localize(fresh ? "fresh" : "stale")
                        : PanelUi::Localize("invalid"));
                    if (input.valid) PanelUi::LabelValue("Age", "%.1f ms", ageMs);
                    PanelUi::LabelValue("Status", "%s", input.initialized ? localize_status(input.status).c_str()
                        : PanelUi::Localize(dma.Connected() ? "initializing..." : "DMA disconnected"));
                    PanelUi::LabelValue("Aim hold key", "%s / %s", PanelUi::Localize(key_name(aim.hold_key).c_str()), PanelUi::Localize(key_name(aim.bot_hold_key).c_str()));
                    PanelUi::Hint("The input worker polls the target async key-state bitmap through DMA at about 125 Hz. New modules read the same snapshot via DmaClient::Input().KeyDown(vk).");
                }
                PanelUi::EndGroup();
                if (PanelUi::BeginGroup("Common keys")) {
                    if (fresh) {
                        PanelUi::BeginRow(2);
                        for (int i = 0; i < static_cast<int>(kKeyChoices.size()); ++i) {
                            const auto& choice = kKeyChoices[i];
                            const bool down = input.KeyDown(choice.vk);
                            ImGui::TextColored(down ? ImVec4(0.34f, 0.72f, 1.f, 1.f) : ImVec4(0.55f, 0.58f, 0.64f, 1.f),
                                "%s", PanelUi::Localize(down ? "DOWN" : "UP  "));
                            ImGui::SameLine(0.f, 8.f);
                            PanelUi::Text("%s", PanelUi::Localize(choice.name));
                            if (i + 1 < static_cast<int>(kKeyChoices.size())) PanelUi::NextCell();
                        }
                        PanelUi::EndRow();
                    } else {
                        PanelUi::Hint("Connect to a target process in General -> DMA connection.");
                    }
                }
                PanelUi::EndGroup();
                if (PanelUi::BeginGroup("Pressed keys")) {
                    if (fresh) {
                        std::string pressed;
                        unsigned count = 0;
                        for (unsigned vk = 1; vk < 256; ++vk) {
                            if (!DmaKeyPressed(input.keys, vk)) continue;
                            ++count;
                            if (pressed.size() < 600) {
                                if (!pressed.empty()) pressed += ", ";
                                pressed += PanelUi::Localize(key_name(vk).c_str());
                            }
                        }
                        PanelUi::LabelValue("Held (bitmap)", "%u", count);
                        PanelUi::Text("%s", pressed.empty() ? "-" : pressed.c_str());
                        PanelUi::Hint("The DMA bitmap covers virtual keys 0x01..0xFF: mouse buttons, keyboard keys and modifiers.");
                    } else {
                        PanelUi::Hint("No key-state snapshot yet.");
                    }
                }
                PanelUi::EndGroup();
            };

            auto draw_diagnostics_content = [&]() {
                if (PanelUi::BeginGroup("Overlay & diagnostics")) {
                    PanelUi::LabelValue("Overlay", "%ld x %ld at %u Hz",
                        rect.right - rect.left, rect.bottom - rect.top, monitors[selected].hz);
                    PanelUi::LabelValue("Render", "%.1f FPS (limit %.0f)", renderFps, renderHz);
                    PanelUi::LabelValue("Monitor", "%s", monitors[selected].name.c_str());
                    PanelUi::LabelValue("DMA", "%s", PanelUi::Localize(dma.Connected() ? "connected" : "offline"));
                    PanelUi::LabelValue("Snapshot", "%s", PanelUi::Localize(snapshot.valid ? "valid" : "unavailable"));
                    PanelUi::LabelValue("Status", "%s", snapshot.status.c_str());
                    PanelUi::LabelValue("Entities", "%zu | work %.2f ms", snapshot.entities.size(), snapshot.work_ms);
                    PanelUi::LabelValue("Sampler", "%.1f Hz", sampler.measured_rate());
                    PanelUi::LabelValue("Game module", "%s", game->name());
                    PanelUi::Hint("Window position and size are saved automatically in panel.ini, including monitors to the left of the primary display.");
                }
                PanelUi::EndGroup();
                if (PanelUi::BeginGroup("DMA diagnostics")) {
                    const auto readStats = dma.ReadStatistics();
                    const auto [batchRequested, batchPhysical] = dma.BatchReadStatistics();
                    PanelUi::Text("Reads: %llu   physical: %llu   shared: %llu",
                        static_cast<unsigned long long>(readStats.requests),
                        static_cast<unsigned long long>(readStats.physical),
                        static_cast<unsigned long long>(readStats.shared));
                    PanelUi::Text("Batch requests: %llu   physical: %llu",
                        static_cast<unsigned long long>(batchRequested),
                        static_cast<unsigned long long>(batchPhysical));
                    PanelUi::InputText("Module", queriedModule, sizeof(queriedModule));
                    ImGui::BeginDisabled(!dma.Connected() || queriedModule[0] == 0);
                    if (PanelUi::Button("Resolve module base")) {
                        moduleBaseResult = dma.ModuleBase(queriedModule);
                        moduleQueried = true;
                    }
                    ImGui::EndDisabled();
                    if (moduleQueried) PanelUi::Text("Module base: %s (0x%llX)",
                        PanelUi::Localize(moduleBaseResult ? "found" : "not found"),
                        static_cast<unsigned long long>(moduleBaseResult));
                    else PanelUi::Hint("Module base: not queried");
                    PanelUi::Hint("Logs: basepanel.log, basepanel-crash.log");
                }
                PanelUi::EndGroup();
                if (PanelUi::BeginGroup("ARC Raiders target")) {
                    PanelUi::LabelValue("Camera position", "%.1f, %.1f, %.1f",
                        snapshot.local_position.x, snapshot.local_position.y, snapshot.local_position.z);
                    PanelUi::Hint("ARC module reads PioneerGame.exe through DMA: UWorld, players, health, skeletons and ARC bots. Candidate RVAs/offsets are listed in docs/arc-raiders.md.");
                }
                PanelUi::EndGroup();
            };

            static const char* const kGeneralTabs[]{"General", "Input", "Diagnostics"};
            static const char* const kAimTabs[]{"General", "MAKCU"};
            static const char* const kStyleNames[]{"Square", "Container"};
            static const char* const kHealthModeNames[]{"Text", "Bar", "Text + bar"};
            static const char* const kHealthPosNames[]{"Left", "Right", "Top", "Bottom"};
            static const char* const kSnaplineOriginNames[]{"Bottom", "Center", "Top"};
            static const char* const kBattleModes[]{"Hold", "Toggle"};
            auto compact_dropdown_width = [](const char* const* items, int count) {
                float w = 0.f;
                for (int i = 0; i < count; ++i)
                    w = std::max(w, ImGui::CalcTextSize(PanelUi::Localize(items[i])).x);
                return w + 46.f;
            };
            const float battleModeWidth = compact_dropdown_width(kBattleModes, 2);

            // ---------------- General (top tab 0): General / Input / Diagnostics ----------------
            if (activeTab == PanelUi::TabGeneral) {
                int tab = PanelUi::TabSubTab(PanelUi::TabGeneral);
                if (PanelUi::SubTabs("general_tabs", kGeneralTabs, 3, &tab))
                    PanelUi::SetTabSubTab(PanelUi::TabGeneral, tab);
                if (tab == 0) {
                    if (PanelUi::BeginGroup("Keybinds")) {
                        PanelUi::BeginRow(2);
                        draw_hotkey_bind("Menu Key", menuKey, 1, 0.f);
                        PanelUi::NextCell();
                        draw_hotkey_bind("Exit Key", exitKey, 2, 0.f);
                        PanelUi::NextCell();
                        draw_hotkey_bind("Reconnect", reconnectKey, 3, 0.f);
                        PanelUi::NextCell();
                        draw_hotkey_bind("Fuser mode", fuserKey, 4, 0.f);
                        PanelUi::EndRow();
                        PanelUi::Hint("Global hotkeys work system-wide, even when the game is focused. Click a bind and press the desired key; right-click a bind to clear it.");
                        if (!hotkeys_available()) PanelUi::Hint("A global hotkey is unavailable (already in use or duplicate).");
                        PanelUi::Hint("Menu Key toggles the menu, Exit Key exits the panel. Settings are stored in panel.ini.");
                    }
                    PanelUi::EndGroup();
                    if (PanelUi::BeginGroup("Display")) {
                        std::vector<const char*> monitorItems;
                        monitorItems.reserve(monitors.size());
                        for (const auto& monitor : monitors) monitorItems.push_back(monitor.name.c_str());
                        if (PanelUi::Combo("Monitor", &selected, monitorItems.data(), static_cast<int>(monitorItems.size()))) {
                            if (selected >= 0 && selected < static_cast<int>(monitors.size())) {
                                WritePrivateProfileStringW(L"Display", L"Monitor", monitors[selected].id.c_str(), config.c_str());
                                rect = monitors[selected].rect;
                                relocate = true;
                                displayRateMessage.clear();
                            }
                        }
                        const auto& currentMonitor = monitors[std::clamp(selected, 0, static_cast<int>(monitors.size()) - 1)];
                        std::vector<std::string> rateText;
                        for (unsigned hz : currentMonitor.refreshRates) rateText.push_back(std::to_string(hz) + " Hz");
                        std::vector<const char*> rateItems;
                        for (const auto& text : rateText) rateItems.push_back(text.c_str());
                        int rateIndex = 0;
                        for (int i = 0; i < static_cast<int>(currentMonitor.refreshRates.size()); ++i)
                            if (currentMonitor.refreshRates[i] == currentMonitor.hz) rateIndex = i;
                        if (!rateItems.empty() &&
                            PanelUi::Combo("Display refresh rate", &rateIndex, rateItems.data(), static_cast<int>(rateItems.size()))) {
                            const int picked = std::clamp(rateIndex, 0, static_cast<int>(currentMonitor.refreshRates.size()) - 1);
                            if (ApplyDisplayRefreshRate(currentMonitor, currentMonitor.refreshRates[picked], displayRateMessage))
                                monitorsChanged = true;
                        }
                        PanelUi::BeginRow(2);
                        PanelUi::SliderFloat("FPS limit", &renderHz, 30.f, 300.f, "%.0f");
                        PanelUi::NextCell();
                        PanelUi::SliderFloat("Refresh rate", &updateHz, 30.f, 300.f, "%.0f Hz");
                        PanelUi::EndRow();
                        PanelUi::Toggle("Fuser mode (black background)", &focusMode);
                        PanelUi::Hint("Fuser mode fills the selected monitor with an opaque black background behind ESP: the desktop and taskbar are hidden, while open applications and the panel menu stay above it. Input stays click-through. FPS limit paces the overlay render loop (30-300). Refresh rate sets the ESP sampler update rate (30-300 Hz). Display refresh rate is applied to the selected Windows monitor.");
                        if (!displayRateMessage.empty()) PanelUi::Hint(displayRateMessage.c_str());
                        char overlayInfo[256]{};
                        std::snprintf(overlayInfo, sizeof(overlayInfo),
                            PanelUi::Tr("Overlay %ld x %ld at %u Hz  |  render %.0f Hz  |  %s",
                                "Оверлей %ld x %ld при %u Гц  |  рендер %.0f Гц  |  %s"),
                            rect.right - rect.left, rect.bottom - rect.top, currentMonitor.hz, renderHz,
                            PanelUi::Localize(dma.Connected() ? "DMA connected" : "DMA offline"));
                        PanelUi::Hint(overlayInfo);
                    }
                    PanelUi::EndGroup();
                    if (PanelUi::BeginGroup("Overlay HUD")) {
                        PanelUi::Toggle("Overlay HUD", &overlayHud);
                        PanelUi::Hint("Overlay HUD shows Free DMA Arc Raiders status in the corner. Settings are stored in panel.ini.");
                    }
                    PanelUi::EndGroup();
                    if (PanelUi::BeginGroup("DMA connection")) {
                        ImGui::BeginDisabled(dma.Busy() || dma.Connected());
                        PanelUi::InputText("Process", processName, sizeof(processName));
                        const bool connectPressed = PanelUi::Button("Connect", 110.f);
                        ImGui::EndDisabled();
                        if (connectPressed && processName[0] != 0) requestConnect = true;
                        ImGui::SameLine(0.f, 8.f);
                        ImGui::BeginDisabled(dma.Busy() || !dma.Connected());
                        if (PanelUi::Button("Disconnect", 110.f)) requestDisconnect = true;
                        ImGui::EndDisabled();
                        ImGui::SameLine(0.f, 12.f);
                        PanelUi::Text("Status: %s", localize_status(dma.Status()).c_str());
                        if (dma.Connected()) {
                            PanelUi::Text("PID %u   base 0x%llX   module size 0x%llX", dma.Info().pid,
                                static_cast<unsigned long long>(dma.Info().base),
                                static_cast<unsigned long long>(dma.Info().size));
                        }
                        PanelUi::Toggle("Auto connect at start", &autoConnect);
                        PanelUi::Hint("Connect loads dma_backend.dll from the executable folder; the process name is stored in [DMA] Process inside panel.ini. This ARC module always targets PioneerGame.exe; stale process names are corrected automatically.");
                    }
                    PanelUi::EndGroup();
                } else if (tab == 1) {
                    draw_input_content();
                } else {
                    draw_diagnostics_content();
                }
            }
            // ---------------- Overlay (top tab 1): sub-tabs Players / Arc / Battle Mode ----------------
            else if (activeTab == PanelUi::TabOverlay) {
                static const char* const kOverlayTabs[]{"Players", "Arc", "Radar", "Battle Mode"};
                int overlayTab = PanelUi::TabSubTab(PanelUi::TabOverlay);
                if (PanelUi::SubTabs("overlay_tabs", kOverlayTabs, 4, &overlayTab))
                    PanelUi::SetTabSubTab(PanelUi::TabOverlay, overlayTab);
                if (overlayTab == 0) {
                    PanelUi::BeginRow(2);
                    if (PanelUi::BeginGroup("Overlay")) {
                        PanelUi::Toggle("Enabled", &esp.enabled);
                        PanelUi::Toggle("Show local player", &esp.show_local);
                        PanelUi::Toggle("Check visibility", &esp.visibility_check);
                        PanelUi::SliderFloat("Max distance", &esp.max_distance, 10.f, 1000.f, "%.0f m");
                        PanelUi::Hint("Master switch and player visibility check. When Check visibility is off, alive and knocked players use the Invisible colors for box, distance and snaplines; knocked players' skeleton and nickname always use Knocked color. Max distance limits players; ARC bots use their own range.");
                    }
                    PanelUi::EndGroup();
                    PanelUi::NextCell();
                    if (PanelUi::BeginGroup("Names")) {
                        PanelUi::Toggle("Enabled", &esp.names);
                        PanelUi::ColorEdit3("Invisible color", esp.invisible_name_color.data());
                        PanelUi::ColorEdit3("Visible color", esp.visible_name_color.data());
                        PanelUi::BeginRow(2);
                        PanelUi::SliderFloat("Size", &esp.name_size, 8.f, 36.f, "%.0f px");
                        PanelUi::NextCell();
                        PanelUi::SliderFloat("Offset", &esp.name_offset, 0.f, 80.f, "%.0f px");
                        PanelUi::EndRow();
                        PanelUi::ColorEdit3("Knocked color", esp.knocked_color.data());
                        PanelUi::Toggle("Show [knocked] tag", &esp.knocked_tag);
                        PanelUi::Hint("Name colors for alive and knocked players follow visibility, except knocked players: their nickname is drawn in Knocked color. Offset is the gap between the name row and the entity box. Show [knocked] tag adds the knocked label under the name.");
                    }
                    PanelUi::EndGroup();
                    PanelUi::EndRow();
                    PanelUi::BeginRow(2);
                    if (PanelUi::BeginGroup("Skeletons")) {
                        PanelUi::Toggle("Enabled", &esp.skeletons);
                        PanelUi::ColorEdit3("Invisible color", esp.invisible_skeleton_color.data());
                        PanelUi::ColorEdit3("Visible color", esp.visible_skeleton_color.data());
                        PanelUi::SliderFloat("Width", &esp.skeleton_thickness, 1.f, 2.f, "%.1f px");
                        PanelUi::Hint("Skeleton colors for alive and knocked players follow visibility, except knocked players: their skeleton is drawn in Knocked color.");
                    }
                    PanelUi::EndGroup();
                    PanelUi::NextCell();
                    if (PanelUi::BeginGroup("Boxes")) {
                        PanelUi::Toggle("Enabled", &esp.boxes);
                        PanelUi::ColorEdit3("Invisible color", esp.invisible_box_color.data());
                        PanelUi::ColorEdit3("Visible color", esp.visible_box_color.data());
                        PanelUi::Combo("Style", &esp.box_style, kStyleNames, 2);
                        PanelUi::SliderFloat("Thickness", &esp.box_thickness, 1.f, 5.f, "%.1f px");
                        PanelUi::Hint("Square draws a full rectangular box; Container draws framing corner brackets. Minimum box size is 6x7 px; the box encloses the skeleton with a small margin and corners/borders scale proportionally at distance. Box colors for alive and knocked players follow visibility; ARC bots draw no boxes.");
                    }
                    PanelUi::EndGroup();
                    PanelUi::EndRow();
                    PanelUi::BeginRow(2);
                    if (PanelUi::BeginGroup("Health & shields")) {
                        PanelUi::Toggle("Health enabled", &esp.health);
                        PanelUi::Combo("Health mode", &esp.health_mode, kHealthModeNames, 3);
                        PanelUi::Combo("Health position", &esp.health_bar_pos, kHealthPosNames, 4);
                        PanelUi::BeginRow(2);
                        PanelUi::SliderFloat("Health length", &esp.health_bar_length, 0.f, 200.f, "%.0f px");
                        PanelUi::NextCell();
                        PanelUi::SliderFloat("Health width", &esp.health_bar_width, 1.f, 24.f, "%.0f px");
                        PanelUi::EndRow();
                        PanelUi::Toggle("Shield enabled", &esp.shields);
                        PanelUi::Combo("Shield mode", &esp.shield_mode, kHealthModeNames, 3);
                        PanelUi::Combo("Shield position", &esp.shield_bar_pos, kHealthPosNames, 4);
                        PanelUi::BeginRow(2);
                        PanelUi::SliderFloat("Shield length", &esp.shield_bar_length, 0.f, 200.f, "%.0f px");
                        PanelUi::NextCell();
                        PanelUi::SliderFloat("Shield width", &esp.shield_bar_width, 1.f, 24.f, "%.0f px");
                        PanelUi::EndRow();
                        PanelUi::Hint("Bars sit next to the entity box with a proportional gap (16% of box width/height, min 1 px). On the same side health stays closer to the box and shield is stacked outside it with a gap; the name row keeps clear of top bars. Mode: Text, Bar, Text + bar. Length 0 = automatic (box size). Ctrl+click a slider to type a value.");
                    }
                    PanelUi::EndGroup();
                    PanelUi::NextCell();
                    if (PanelUi::BeginGroup("Dead entities")) {
                        PanelUi::Toggle("Show dead players", &esp.dead_players);
                        PanelUi::ColorEdit3("Dead player color", esp.dead_player_color.data());
                        PanelUi::Toggle("Show boxes", &esp.dead_boxes);
                        PanelUi::Toggle("Show skeletons", &esp.dead_skeletons);
                        PanelUi::Toggle("Show names", &esp.dead_names);
                        PanelUi::Toggle("Show state tag", &esp.dead_tag);
                        PanelUi::Toggle("Show distance", &esp.dead_distance);
                        PanelUi::Hint("Show dead players toggles dead players; Dead player color applies to them. Show boxes, skeletons, names/classes, state tag and distance control dead players only. Dead ARC bots use Arc -> Show dead, Show [corpse] tag, Dead color, plus the global Names/Distance toggles. HP is always hidden for dead entities.");
                    }
                    PanelUi::EndGroup();
                    PanelUi::EndRow();
                    PanelUi::BeginRow(2);
                    if (PanelUi::BeginGroup("Distance")) {
                        PanelUi::Toggle("Enabled", &esp.distance);
                        PanelUi::ColorEdit3("Invisible color", esp.invisible_distance_color.data());
                        PanelUi::ColorEdit3("Visible color", esp.visible_distance_color.data());
                        PanelUi::Toggle("Color by distance", &esp.distance_color_by_distance);
                        PanelUi::Hint("Distance colors for alive and knocked players follow visibility; Color by distance overrides them with the red-to-green gradient.");
                    }
                    PanelUi::EndGroup();
                    PanelUi::NextCell();
                    if (PanelUi::BeginGroup("Lines (snaplines)")) {
                        PanelUi::Toggle("Enabled", &esp.snaplines);
                        PanelUi::ColorEdit3("Invisible color", esp.invisible_snapline_color.data());
                        PanelUi::ColorEdit3("Visible color", esp.visible_snapline_color.data());
                        PanelUi::Toggle("Color by distance", &esp.snapline_color_by_distance);
                        PanelUi::Combo("Origin", &esp.snapline_origin, kSnaplineOriginNames, 3);
                        PanelUi::Hint("Snaplines start at the bottom, screen center or top. Line colors for alive and knocked players follow visibility unless Color by distance is on.");
                    }
                    PanelUi::EndGroup();
                    PanelUi::EndRow();
                } else if (overlayTab == 1) {
                    if (PanelUi::BeginGroup("ARC bots")) {
                        PanelUi::Toggle("Enabled", &esp.bots);
                        PanelUi::Toggle("Show dead", &esp.dead_bots);
                        PanelUi::Toggle("Show [corpse] tag", &esp.dead_bot_tag);
                        PanelUi::SliderFloat("Bot max distance", &esp.bot_max_distance, 10.f, 2000.f, "%.0f m");
                        PanelUi::ColorEdit3("Color", esp.bot_color.data());
                        PanelUi::ColorEdit3("Dead color", esp.dead_bot_color.data());
                        PanelUi::Hint("Shows all ARC enemy actors (C_* classes) with name and distance; bots draw no boxes. Dead bots use Dead color; Show dead and Show [corpse] tag control them independently from dead players; names/distance follow the global Names/Distance toggles. Bot max distance is separate from the player range. Class debug controls are in Loot -> Main.");
                    }
                    PanelUi::EndGroup();
                } else if (overlayTab == 2) {
                    const float screenW = static_cast<float>(std::max<long>(800, rect.right - rect.left));
                    const float screenH = static_cast<float>(std::max<long>(600, rect.bottom - rect.top));
                    if (PanelUi::BeginGroup("Mini radar")) {
                        PanelUi::Toggle("Enabled", &radar.enabled);
                        PanelUi::Toggle("Range rings", &radar.rings);
                        PanelUi::Toggle("Show bots", &radar.show_bots);
                        PanelUi::Toggle("Show dead bots", &radar.show_dead_bots);
                        PanelUi::Toggle("Show player names", &radar.show_player_names);
                        PanelUi::Toggle("Show dead player names", &radar.show_dead_player_names);
                        PanelUi::Toggle("Show bot names", &radar.show_bot_names);
                        PanelUi::BeginRow(2);
                        PanelUi::SliderFloat("Range", &radar.range, 10.f, 500.f, "%.0f m");
                        PanelUi::NextCell();
                        PanelUi::SliderFloat("Size", &radar.size, 80.f, 360.f, "%.0f px");
                        PanelUi::EndRow();
                        PanelUi::BeginRow(2);
                        PanelUi::SliderFloat("Position X", &radar.pos_x, 0.f, screenW, "%.0f px");
                        PanelUi::NextCell();
                        PanelUi::SliderFloat("Position Y", &radar.pos_y, 0.f, screenH, "%.0f px");
                        PanelUi::EndRow();
                        PanelUi::BeginRow(2);
                        PanelUi::ColorEdit3("Visible color", radar.visible_color.data());
                        PanelUi::NextCell();
                        PanelUi::ColorEdit3("Invisible color", radar.invisible_color.data());
                        PanelUi::EndRow();
                        PanelUi::BeginRow(2);
                        PanelUi::ColorEdit3("Dead player color", radar.dead_player_color.data());
                        PanelUi::NextCell();
                        PanelUi::ColorEdit3("Knocked color", radar.knocked_color.data());
                        PanelUi::EndRow();
                        PanelUi::BeginRow(2);
                        PanelUi::ColorEdit3("Bot color", radar.bot_color.data());
                        PanelUi::NextCell();
                        PanelUi::ColorEdit3("Dead bot color", radar.dead_bot_color.data());
                        PanelUi::EndRow();
                        PanelUi::Hint("World-space circular radar that always rotates with the camera. Center is the local player. Colors: Visible/Invisible for players, Knocked for knocked players, Dead player for dead players (ring), Bot and Dead bot for ARC bots. Show dead bots hides dead bots only; names have separate toggles for players, dead players and bots. Position X/Y are screen pixels clamped to the display; range is in meters.");
                    }
                    PanelUi::EndGroup();
                } else {
                    if (PanelUi::BeginGroup("Battle Mode")) {
                        PanelUi::Toggle("Enabled", &esp.battle_mode);
                        draw_key_capture("Activation key", esp.battle_mode_key, 2, 0.f);
                        PanelUi::Combo("Activation mode", &esp.battle_mode_activation, kBattleModes, 2, battleModeWidth);
                        PanelUi::Hint("When Battle mode is active, the checked visual elements are hidden. Hold: active while the activation button is held. Toggle: each press of the activation button switches it on/off.");
                        PanelUi::Toggle("Hide boxes", &esp.battle_mode_boxes);
                        PanelUi::Toggle("Hide skeletons", &esp.battle_mode_skeletons);
                        PanelUi::Toggle("Hide names / nicknames", &esp.battle_mode_names);
                        PanelUi::Toggle("Hide distance", &esp.battle_mode_distance);
                        PanelUi::Toggle("Hide health / shields", &esp.battle_mode_health);
                        PanelUi::Toggle("Hide snaplines", &esp.battle_mode_snaplines);
                        PanelUi::Toggle("Hide ARC bots", &esp.battle_mode_bots);
                        PanelUi::Toggle("Hide dead ARC bots", &esp.battle_mode_dead_bots);
                        PanelUi::Toggle("Hide dead players", &esp.battle_mode_dead_players);
                        PanelUi::Toggle("Hide local player", &esp.battle_mode_local);
                        PanelUi::Toggle("Hide loot", &esp.battle_mode_loot);
                    }
                    PanelUi::EndGroup();
                }
            }
            // ---------------- AimBot (top tab 2): General / MAKCU ----------------
            else if (activeTab == PanelUi::TabAimBot) {
                int aimTab = PanelUi::TabSubTab(PanelUi::TabAimBot);
                if (PanelUi::SubTabs("aim_tabs", kAimTabs, 2, &aimTab))
                    PanelUi::SetTabSubTab(PanelUi::TabAimBot, aimTab);
                if (aimTab == 0) {
                    if (PanelUi::BeginGroup("Aimbot")) {
                        PanelUi::Toggle("Enabled", &aim.enabled);
                        PanelUi::Toggle("Show FOV circle", &aim.draw_fov);
                        draw_key_capture("Activation key (players)", aim.hold_key, 1, 0.f);
                        draw_key_capture("Activation key (ARC bots)", aim.bot_hold_key, 4, 0.f);
                        PanelUi::Toggle("Check visibility", &aim.check_visibility);
                        PanelUi::SliderFloat("FOV radius", &aim.fov_radius, 10.f, 800.f, "%.0f px");
                        PanelUi::SliderFloat("Max distance", &aim.max_distance, 10.f, 1000.f, "%.0f m");
                        static const char* const kSmoothModes[]{"EMA", "Linear", "Bezier", "ABCurves"};
                        PanelUi::Combo("Smoothing curve", &aim.smooth_algorithm, kSmoothModes, 4);
                        if (aim.smooth_algorithm == 0) {
                            PanelUi::BeginRow(2);
                            PanelUi::SliderFloat("Speed", &aim.speed, 0.05f, 5.f, "%.2f");
                            PanelUi::NextCell();
                            PanelUi::SliderFloat("Smoothness", &aim.smoothness, 0.f, 0.95f, "%.2f");
                            PanelUi::EndRow();
                        } else {
                            PanelUi::BeginRow(2);
                            PanelUi::SliderFloat("Curve speed", &aim.curve_speed, 0.25f, 3.f, "%.2f");
                            PanelUi::NextCell();
                            PanelUi::SliderFloat("Smoothness", &aim.smoothness, 0.f, 0.95f, "%.2f");
                            PanelUi::EndRow();
                            if (aim.smooth_algorithm == 2)
                                PanelUi::SliderFloat("Bezier bend", &aim.bezier_bend, 0.f, 1.f, "%.2f");
                            if (aim.smooth_algorithm == 3) {
                                PanelUi::SliderFloat("ABCurves scale", &aim.abcurves_scale, 0.25f, 4.f, "%.2f");
                                PanelUi::Hint(Base::ABCurves::ContinuousStream::Available()
                                    ? "ABCurves model loaded: abcurves_continuous.bin"
                                    : "ABCurves model missing: abcurves_continuous.bin (Bezier fallback)");
                            }
                        }
                        PanelUi::Toggle("ABCurves packet renderer", &aim.abcurves_renderer);
                        PanelUi::Hint("Hold the activation key to aim at the target closest to the crosshair in the FOV radius. Separate activation keys control players and ARC bots; output is active only while a matching key is down, MAKCU is connected and the DMA snapshot is valid. Check visibility skips targets confirmed invisible (missing visibility data stays allowed). EMA uses Speed and Smoothness; Linear, Bezier and ABCurves use Curve speed, Smoothness as response time, and the optional packet renderer.");
                    }
                    PanelUi::EndGroup();
                } else {
                    if (PanelUi::BeginGroup("MAKCU connection")) {
                        if (PanelUi::Toggle("Auto-connect", &aim.makcu_auto_connect) && aim.makcu_auto_connect) {
                            makcuAutoSuppressed = false;
                            makcuRejectedPorts.clear();
                            if (!makcu.connected()) nextMakcuAuto = inputNow;
                        }
                        if (PanelUi::Button("Refresh ports", 130.f)) {
                            comPorts = base::list_com_ports();
                            makcuRejectedPorts.clear();
                            if (aim.makcu_auto_connect && !makcu.connected()) nextMakcuAuto = inputNow;
                        }
                        ImGui::SameLine(0.f, 12.f);
                        PanelUi::Text("%zu port(s) detected", comPorts.size());
                        bool selectionChanged = false;
                        ImGui::BeginDisabled(makcu.connected());
                        std::vector<std::string> portLabels = comPorts;
                        if (aim.makcu_port[0] && std::find(portLabels.begin(), portLabels.end(), std::string(aim.makcu_port)) == portLabels.end())
                            portLabels.insert(portLabels.begin(), aim.makcu_port);
                        std::vector<const char*> portItems;
                        for (const auto& port : portLabels) portItems.push_back(port.c_str());
                        int portIndex = 0;
                        for (int i = 0; i < static_cast<int>(portLabels.size()); ++i)
                            if (std::strcmp(aim.makcu_port, portLabels[i].c_str()) == 0) portIndex = i;
                        if (!portItems.empty()) {
                            if (PanelUi::Combo("COM port", &portIndex, portItems.data(), static_cast<int>(portItems.size())))
                                selectionChanged = true;
                        } else {
                            PanelUi::Text("COM port: %s", PanelUi::Localize("(no COM port)"));
                        }
                        static const char* baudNames[]{"4000000", "115200"};
                        if (PanelUi::Combo("Baud rate", &aim.makcu_baud_index, baudNames, 2)) selectionChanged = true;
                        ImGui::EndDisabled();
                        const unsigned aimBaud = kMakcuBaud[std::clamp(aim.makcu_baud_index, 0, 1)];
                        if (!portItems.empty()) {
                            const int picked = std::clamp(portIndex, 0, static_cast<int>(portLabels.size()) - 1);
                            if (std::strcmp(aim.makcu_port, portLabels[picked].c_str()) != 0) {
                                std::snprintf(aim.makcu_port, sizeof(aim.makcu_port), "%s", portLabels[picked].c_str());
                                selectionChanged = true;
                            }
                        }
                        if (selectionChanged) {
                            makcuRejectedPorts.clear();
                            if (aim.makcu_auto_connect && !makcu.connected()) nextMakcuAuto = inputNow;
                        }
                        ImGui::BeginDisabled(makcu.connected() || aim.makcu_port[0] == 0);
                        if (PanelUi::Button("Connect", 110.f)) {
                            std::string connectError;
                            makcuAutoSuppressed = false;
                            makcuRejectedPorts.clear();
                            if (!makcu.connect(aim.makcu_port, aimBaud, connectError))
                                diag::warn("MAKCU connect port=%s baud=%u failed: %s", aim.makcu_port, aimBaud, connectError.c_str());
                            else
                                diag::info("MAKCU connect port=%s baud=%u status=%s", aim.makcu_port, aimBaud, makcu.status().c_str());
                        }
                        ImGui::EndDisabled();
                        if (makcu.connected()) {
                            ImGui::SameLine(0.f, 8.f);
                            if (PanelUi::Button("Disconnect", 110.f)) {
                                diag::info("MAKCU disconnected by user port=%s", makcu.port().c_str());
                                makcuAutoSuppressed = true;
                                makcu.disconnect();
                            }
                        }
                        static const char* const commands[]{"km.move", "km.move_now"};
                        PanelUi::Combo("Movement command", &aim.makcu_command_index, commands, 2);
                        PanelUi::LabelValue("Status", "%s", localize_status(makcu.status()).c_str());
                        PanelUi::LabelValue("Commands sent", "%llu", static_cast<unsigned long long>(makcu.commands_sent()));
                        PanelUi::Hint("MAKCU USB2 serial: 8N1, no flow control, commands end with CRLF. Auto-connect probes the selected COM port first, then other detected ports, and accepts only a port that answers km.version() with a MAKCU identity. Manual Disconnect pauses auto-connect until Auto-connect is toggled or Connect is pressed.");
                    }
                    PanelUi::EndGroup();
                }
            }
            // ---------------- Loot (top tab 3): loot ESP + item editor ----------------
            else if (activeTab == PanelUi::TabLoot) {
                auto& cfg = base::custom_items();
                static char lootSearch[128]{};
                if (PanelUi::BeginGroup("Item search")) {
                    PanelUi::InputText("Search", lootSearch, sizeof(lootSearch));
                    PanelUi::Hint("Search all loot items by name, class, category or subcategory. Results show the category / subcategory path; click a row to toggle the item on or off.");
                    if (lootSearch[0] != 0) {
                        auto lower_text = [](std::string text) {
                            for (char& c : text) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
                            for (std::size_t i = 0; i + 1 < text.size(); ++i) {
                                const unsigned char b0 = static_cast<unsigned char>(text[i]);
                                const unsigned char b1 = static_cast<unsigned char>(text[i + 1]);
                                if (b0 == 0xD0 && b1 >= 0x90 && b1 <= 0x9F) {
                                    text[i + 1] = static_cast<char>(0xB0 + (b1 - 0x90));
                                    ++i;
                                } else if (b0 == 0xD0 && b1 >= 0xA0 && b1 <= 0xAF) {
                                    text[i] = static_cast<char>(0xD1);
                                    text[i + 1] = static_cast<char>(0x80 + (b1 - 0xA0));
                                    ++i;
                                } else if (b0 == 0xD0 && b1 == 0x81) {
                                    text[i] = static_cast<char>(0xD1);
                                    text[i + 1] = static_cast<char>(0x91);
                                    ++i;
                                } else if (b0 == 0xD0 || b0 == 0xD1) {
                                    ++i;
                                }
                            }
                            return text;
                        };
                        const std::string query = lower_text(lootSearch);
                        struct LootSearchHit { int item; std::string label; };
                        std::vector<LootSearchHit> hits;
                        for (std::size_t i = 0; i < cfg.items.size(); ++i) {
                            const auto& item = cfg.items[i];
                            const base::CustomMiniClass* mini = item.mini_index >= 0 && item.mini_index < static_cast<int>(cfg.mini_classes.size())
                                ? &cfg.mini_classes[static_cast<std::size_t>(item.mini_index)] : nullptr;
                            const base::CustomBigClass* big = mini && mini->big_index >= 0 && mini->big_index < static_cast<int>(cfg.big_classes.size())
                                ? &cfg.big_classes[static_cast<std::size_t>(mini->big_index)] : nullptr;
                            const std::string display = item.show_name.empty() ? item.object_name : item.show_name;
                            const std::string bigName = big ? big->name : "?";
                            const std::string miniName = mini ? mini->name : "?";
                            const std::string displayRu = base::loot_localized(display, true);
                            const std::string bigRu = base::loot_localized(bigName, true);
                            const std::string miniRu = base::loot_localized(miniName, true);
                            const std::string haystack = lower_text(display + " " + item.object_name + " " + bigName + " " + miniName + " " + displayRu + " " + bigRu + " " + miniRu);
                            if (haystack.find(query) == std::string::npos) continue;
                            const std::string shownDisplay = uiRussian ? displayRu : display;
                            const std::string shownBig = uiRussian ? bigRu : bigName;
                            const std::string shownMini = uiRussian ? miniRu : miniName;
                            hits.push_back({static_cast<int>(i), shownDisplay + "  —  " + shownBig + " / " + shownMini});
                        }
                        if (hits.empty()) {
                            PanelUi::Hint("No items matched the search.");
                        } else {
                            constexpr std::size_t kMaxSearchRows = 250;
                            if (hits.size() > kMaxSearchRows)
                                PanelUi::Text("Showing first %zu of %zu items.", kMaxSearchRows, hits.size());
                            const std::size_t shown = std::min(hits.size(), kMaxSearchRows);
                            const float listHeight = std::clamp(30.f * static_cast<float>(shown) + 10.f, 44.f, 260.f);
                            ImGui::BeginChild("##loot_search_results", ImVec2(0.f, listHeight), ImGuiChildFlags_Borders);
                            for (std::size_t k = 0; k < shown; ++k) {
                                const int itemIndex = hits[k].item;
                                ImGui::PushID(itemIndex);
                                if (PanelUi::Toggle(hits[k].label.c_str(), &cfg.items[static_cast<std::size_t>(itemIndex)].is_draw))
                                    lootLayoutDirty = true;
                                ImGui::PopID();
                            }
                            ImGui::EndChild();
                        }
                    }
                }
                PanelUi::EndGroup();
                std::vector<std::string> lootTabLabels;
                lootTabLabels.reserve(cfg.big_classes.size() + 1);
                lootTabLabels.push_back(PanelUi::Localize("Main"));
                for (const auto& big : cfg.big_classes) lootTabLabels.push_back(base::loot_localized(big.name, uiRussian));
                std::vector<const char*> lootTabs;
                lootTabs.reserve(lootTabLabels.size());
                for (const auto& label : lootTabLabels) lootTabs.push_back(label.c_str());
                static int lootSubTab = 0;
                if (lootSubTab < 0 || lootSubTab >= static_cast<int>(lootTabs.size())) lootSubTab = 0;
                PanelUi::SubTabs("loot_layout_tabs", lootTabs.data(), static_cast<int>(lootTabs.size()), &lootSubTab,
                    static_cast<float>(cfg.button_width));
                if (lootSubTab == 0) {
                    if (PanelUi::BeginGroup("Loot")) {
                        PanelUi::Toggle("Enabled", &loot.enabled);
                        draw_key_capture("Activation key", loot.activation_key, 3, 0.f);
                        PanelUi::Combo("Activation mode", &loot.activation, kBattleModes, 2, battleModeWidth);
                        PanelUi::Toggle("Hide opened containers", &loot.hide_opened_containers);
                        PanelUi::Hint("Loot ESP reads custom_items.json (own schema arc_panel_loot_layout). Main tab creates and edits categories, sub categories and ESP items; category tabs edit draw distance, draw color and item visibility. Changes are saved to custom_items.json automatically. Activation key: Hold shows loot while the key is held; Toggle switches loot on/off on each press; None means loot follows Enabled only. Hide opened containers skips containers marked [opened].");
                    }
                    PanelUi::EndGroup();
                    static char categoryName[128]{};
                    static char subCategoryName[128]{};
                    static char objectName[256]{};
                    static char drawName[128]{};
                    static int editorBig = 0;
                    static int editorMini = -1;
                    static int editorItem = -1;
                    static int matchType = 0;
                    auto clampEditor = [&]() {
                        if (cfg.big_classes.empty()) editorBig = 0;
                        else editorBig = std::clamp(editorBig, 0, static_cast<int>(cfg.big_classes.size()) - 1);
                        if (editorMini < 0 || editorMini >= static_cast<int>(cfg.mini_classes.size()) ||
                            cfg.mini_classes[static_cast<std::size_t>(editorMini)].big_index != editorBig)
                            editorMini = -1;
                        if (editorItem < 0 || editorItem >= static_cast<int>(cfg.items.size()) ||
                            cfg.items[static_cast<std::size_t>(editorItem)].mini_index != editorMini)
                            editorItem = -1;
                    };
                    clampEditor();
                    auto markDirty = [&]() { lootLayoutDirty = true; };
                    PanelUi::BeginRow(2);
                    if (PanelUi::BeginGroup("Category")) {
                        float buttonWidth = static_cast<float>(cfg.button_width);
                        if (PanelUi::SliderFloat("Category Button Width", &buttonWidth, 60.f, 400.f, "%.0f px")) {
                            cfg.button_width = std::clamp(static_cast<int>(std::lround(buttonWidth)), 60, 400);
                            markDirty();
                        }
                        PanelUi::InputText("Category Name", categoryName, sizeof(categoryName));
                        if (PanelUi::Button("Add", 110.f)) {
                            const int idx = base::add_big_class(cfg, categoryName);
                            if (idx >= 0) {
                                editorBig = idx;
                                editorMini = -1;
                                editorItem = -1;
                                categoryName[0] = 0;
                                markDirty();
                                lootStatus = "Category added";
                            } else {
                                lootStatus = "Category name is empty or already exists";
                            }
                        }
                        ImGui::SameLine(0.f, 10.f);
                        if (PanelUi::Button("Remove", 110.f)) {
                            const std::string typed = trim_text(categoryName);
                            int deleteIndex = -1;
                            if (!typed.empty()) {
                                for (std::size_t b = 0; b < cfg.big_classes.size(); ++b)
                                    if (name_equals_ci(cfg.big_classes[b].name, typed) ||
                                        name_equals_ci(base::loot_localized(cfg.big_classes[b].name, true), typed)) {
                                        deleteIndex = static_cast<int>(b);
                                        break;
                                    }
                            } else if (!cfg.big_classes.empty()) {
                                deleteIndex = editorBig;
                            }
                            if (deleteIndex >= 0 && base::delete_big_class(cfg, deleteIndex)) {
                                editorBig = 0;
                                editorMini = -1;
                                editorItem = -1;
                                markDirty();
                                lootStatus = "Category deleted";
                            } else {
                                lootStatus = "Type a category name or select one in Category List to delete";
                            }
                        }
                    }
                    PanelUi::EndGroup();
                    if (PanelUi::BeginGroup("Sub Category")) {
                        std::vector<std::string> bigNameLabels;
                        bigNameLabels.reserve(cfg.big_classes.size());
                        for (const auto& big : cfg.big_classes) bigNameLabels.push_back(base::loot_localized(big.name, uiRussian));
                        std::vector<const char*> bigNames;
                        bigNames.reserve(bigNameLabels.size());
                        for (const auto& label : bigNameLabels) bigNames.push_back(label.c_str());
                        if (!bigNames.empty()) {
                            int picked = editorBig;
                            if (PanelUi::Combo("Category List", &picked, bigNames.data(), static_cast<int>(bigNames.size())) &&
                                picked != editorBig) {
                                editorBig = std::clamp(picked, 0, static_cast<int>(cfg.big_classes.size()) - 1);
                                editorMini = -1;
                                editorItem = -1;
                            }
                        } else {
                            PanelUi::Hint("Add a category first.");
                        }
                        PanelUi::InputText("Sub Category Name", subCategoryName, sizeof(subCategoryName));
                        if (PanelUi::Button("Add", 110.f)) {
                            const int idx = base::add_mini_class(cfg, editorBig, subCategoryName);
                            if (idx >= 0) {
                                editorMini = idx;
                                editorItem = -1;
                                subCategoryName[0] = 0;
                                markDirty();
                                lootStatus = "Sub category added";
                            } else {
                                lootStatus = "Sub category name is empty or already exists";
                            }
                        }
                        ImGui::SameLine(0.f, 10.f);
                        if (PanelUi::Button("Remove", 110.f)) {
                            const std::string typed = trim_text(subCategoryName);
                            int deleteIndex = -1;
                            if (!typed.empty()) {
                                for (std::size_t mi = 0; mi < cfg.mini_classes.size(); ++mi)
                                    if (cfg.mini_classes[mi].big_index == editorBig &&
                                        (name_equals_ci(cfg.mini_classes[mi].name, typed) ||
                                         name_equals_ci(base::loot_localized(cfg.mini_classes[mi].name, true), typed))) {
                                        deleteIndex = static_cast<int>(mi);
                                        break;
                                    }
                            } else {
                                deleteIndex = editorMini;
                            }
                            if (deleteIndex >= 0 && base::delete_mini_class(cfg, deleteIndex)) {
                                editorMini = -1;
                                editorItem = -1;
                                markDirty();
                                lootStatus = "Sub category deleted";
                            } else {
                                lootStatus = "Type a sub category name or select one in SubCategoryList to delete";
                            }
                        }
                        PanelUi::Hint("Category List selects the parent category; Remove deletes the typed name or the selected SubCategoryList entry.");
                    }
                    PanelUi::EndGroup();
                    PanelUi::NextCell();
                    if (PanelUi::BeginGroup("Add Esp Item")) {
                        std::vector<std::string> bigNameLabels;
                        bigNameLabels.reserve(cfg.big_classes.size());
                        for (const auto& big : cfg.big_classes) bigNameLabels.push_back(base::loot_localized(big.name, uiRussian));
                        std::vector<const char*> bigNames;
                        bigNames.reserve(bigNameLabels.size());
                        for (const auto& label : bigNameLabels) bigNames.push_back(label.c_str());
                        if (!bigNames.empty()) {
                            int picked = editorBig;
                            if (PanelUi::Combo("Category List", &picked, bigNames.data(), static_cast<int>(bigNames.size())) &&
                                picked != editorBig) {
                                editorBig = std::clamp(picked, 0, static_cast<int>(cfg.big_classes.size()) - 1);
                                editorMini = -1;
                                editorItem = -1;
                            }
                        } else {
                            PanelUi::Hint("Add a category first.");
                        }
                        std::vector<int> filteredMinis;
                        for (std::size_t mi = 0; mi < cfg.mini_classes.size(); ++mi)
                            if (cfg.mini_classes[mi].big_index == editorBig) filteredMinis.push_back(static_cast<int>(mi));
                        if (!filteredMinis.empty()) {
                            std::vector<std::string> miniNameLabels;
                            miniNameLabels.reserve(filteredMinis.size());
                            int miniSel = 0;
                            for (std::size_t j = 0; j < filteredMinis.size(); ++j) {
                                miniNameLabels.push_back(base::loot_localized(cfg.mini_classes[static_cast<std::size_t>(filteredMinis[j])].name, uiRussian));
                                if (filteredMinis[j] == editorMini) miniSel = static_cast<int>(j);
                            }
                            std::vector<const char*> miniNames;
                            miniNames.reserve(miniNameLabels.size());
                            for (const auto& label : miniNameLabels) miniNames.push_back(label.c_str());
                            if (PanelUi::Combo("SubCategoryList", &miniSel, miniNames.data(), static_cast<int>(miniNames.size()))) {
                                const int nextMini = filteredMinis[static_cast<std::size_t>(std::clamp(miniSel, 0, static_cast<int>(filteredMinis.size()) - 1))];
                                if (nextMini != editorMini) {
                                    editorMini = nextMini;
                                    editorItem = -1;
                                }
                            } else if (editorMini < 0) {
                                editorMini = filteredMinis[0];
                            }
                        } else {
                            editorMini = -1;
                            editorItem = -1;
                            PanelUi::Hint("Add a sub category first.");
                        }
                        PanelUi::InputText("ObjectClassName", objectName, sizeof(objectName));
                        PanelUi::InputText("DrawNameInGame", drawName, sizeof(drawName));
                        static const char* const kMatchTypes[]{"Full", "Contains"};
                        PanelUi::Combo("Match Type", &matchType, kMatchTypes, 2);
                        if (PanelUi::Button("Add", 110.f)) {
                            const int idx = base::add_esp_item(cfg, editorBig, editorMini, objectName, drawName, matchType, true);
                            if (idx >= 0) {
                                editorItem = idx;
                                markDirty();
                                lootStatus = "ESP item added";
                            } else {
                                lootStatus = "Fill ObjectClassName and select a category/subcategory";
                            }
                        }
                        ImGui::SameLine(0.f, 10.f);
                        if (PanelUi::Button("Save", 110.f)) {
                            if (editorItem >= 0 && editorItem < static_cast<int>(cfg.items.size())) {
                                const std::string obj = trim_text(objectName);
                                if (obj.empty()) {
                                    lootStatus = "ObjectClassName is empty";
                                } else {
                                    auto& it = cfg.items[static_cast<std::size_t>(editorItem)];
                                    it.object_name = obj;
                                    it.show_name = trim_text(drawName);
                                    it.find_type = matchType == 0 ? 0 : 1;
                                    it.match_by_class = it.find_type == 1 || obj.rfind("BP_", 0) == 0 ||
                                        obj.find("_C") != std::string::npos;
                                    base::normalize_custom_items(cfg);
                                    markDirty();
                                    lootStatus = "ESP item saved";
                                }
                            } else {
                                lootStatus = "Select an item in CurrentItemList first";
                            }
                        }
                        std::vector<int> filteredItems;
                        if (editorMini >= 0) {
                            for (std::size_t i = 0; i < cfg.items.size(); ++i)
                                if (cfg.items[i].mini_index == editorMini) filteredItems.push_back(static_cast<int>(i));
                        }
                        std::vector<std::string> itemLabels;
                        itemLabels.push_back("Select Esp Item");
                        for (int idx : filteredItems) {
                            const auto& it = cfg.items[static_cast<std::size_t>(idx)];
                            itemLabels.push_back(base::loot_localized(it.show_name.empty() ? it.object_name : it.show_name, uiRussian));
                        }
                        std::vector<const char*> itemPtrs;
                        itemPtrs.reserve(itemLabels.size());
                        for (const auto& s : itemLabels) itemPtrs.push_back(s.c_str());
                        int itemSel = 0;
                        if (editorItem >= 0) {
                            for (std::size_t j = 0; j < filteredItems.size(); ++j)
                                if (filteredItems[j] == editorItem) itemSel = static_cast<int>(j) + 1;
                        }
                        if (PanelUi::Combo("CurrentItemList", &itemSel, itemPtrs.data(), static_cast<int>(itemPtrs.size()))) {
                            if (itemSel <= 0 || itemSel > static_cast<int>(filteredItems.size())) {
                                editorItem = -1;
                            } else {
                                editorItem = filteredItems[static_cast<std::size_t>(itemSel - 1)];
                                const auto& it = cfg.items[static_cast<std::size_t>(editorItem)];
                                std::snprintf(objectName, sizeof(objectName), "%s", it.object_name.c_str());
                                std::snprintf(drawName, sizeof(drawName), "%s", it.show_name.c_str());
                                matchType = it.find_type == 0 ? 0 : 1;
                            }
                        }
                        if (PanelUi::Button("Remove", 110.f)) {
                            int deleteIndex = editorItem;
                            if (deleteIndex < 0) {
                                const std::string obj = trim_text(objectName);
                                if (!obj.empty() && editorMini >= 0) {
                                    for (int idx : filteredItems) {
                                        const auto& it = cfg.items[static_cast<std::size_t>(idx)];
                                        if (it.object_name == obj && it.find_type == matchType) { deleteIndex = idx; break; }
                                    }
                                }
                            }
                            if (deleteIndex >= 0 && deleteIndex < static_cast<int>(cfg.items.size()) &&
                                base::delete_esp_item(cfg, deleteIndex)) {
                                editorItem = -1;
                                markDirty();
                                lootStatus = "ESP item deleted";
                            } else {
                                lootStatus = "Select an item in CurrentItemList to delete";
                            }
                        }
                        if (!lootStatus.empty()) PanelUi::Text("%s", PanelUi::Localize(lootStatus.c_str()));
                    }
                    PanelUi::EndGroup();
                    PanelUi::EndRow();
                    if (PanelUi::BeginGroup("Class display (debug)")) {
                        PanelUi::Toggle("Show class names (debug)", &esp.show_classes);
                        PanelUi::Toggle("All actor classes (debug)", &esp.debug_all_classes);
                        PanelUi::SliderFloat("Class distance", &esp.debug_classes_distance, 10.f, 500.f, "%.0f m");
                        PanelUi::Hint("Lists classified bots and actors with a world position within Class distance. Left-click a row to draw a line from the screen center to that object and highlight its name; click it again or Clear selection to remove. World classes (below) lists every resolved actor class in the current world, including non-spatial system actors.");
                        struct ClassRow { std::uint64_t actor; std::string cls; float distance; bool dead; };
                        std::vector<ClassRow> rows;
                        const auto add_row = [&](std::uint64_t actor, const std::string& cls, float distance, bool dead) {
                            if (actor != 0 && !cls.empty() && std::isfinite(distance))
                                rows.push_back({actor, cls, distance, dead});
                        };
                        for (const auto& entity : snapshot.entities)
                            if (entity.kind == base::EntityKind::NPC && !entity.local &&
                                (!entity.dead || esp.dead_bots))
                                add_row(entity.actor, entity.class_name, entity.distance, entity.dead);
                        for (const auto& actor : snapshot.debug_actors)
                            add_row(actor.actor, actor.class_name, actor.distance, false);
                        std::sort(rows.begin(), rows.end(), [](const ClassRow& a, const ClassRow& b) {
                            return a.distance < b.distance;
                        });
                        if (rows.size() > 300) rows.resize(300);
                        if (selected_class_actor != 0 &&
                            std::none_of(rows.begin(), rows.end(), [&](const ClassRow& row) {
                                return row.actor == selected_class_actor;
                            })) {
                            selected_class_actor = 0;
                        }
                        PanelUi::LabelValue("Rows", "%zu", rows.size());
                        if (rows.empty()) {
                            PanelUi::Hint("No classified bots or readable actors in range.");
                        } else {
                            ImGui::BeginChild("##arc_class_list", ImVec2(0.f, 220.f),
                                ImGuiChildFlags_Borders, ImGuiWindowFlags_AlwaysVerticalScrollbar);
                            for (const ClassRow& row : rows) {
                                char text[256]{};
                                std::snprintf(text, sizeof(text), "%-44s %6.0f m%s", row.cls.c_str(),
                                    row.distance, row.dead ? " [corpse]" : "");
                                ImGui::PushID(static_cast<int>(row.actor & 0x7FFFFFFFu));
                                const bool row_selected = selected_class_actor == row.actor;
                                if (ImGui::Selectable(text, row_selected)) {
                                    if (row_selected) {
                                        selected_class_actor = 0;
                                    } else {
                                        selected_class_actor = row.actor;
                                        if (copy_text_to_clipboard(window, row.cls)) {
                                            copied_class = row.cls;
                                            copied_class_at = std::chrono::steady_clock::now();
                                            diag::info("Class name copied to clipboard: %s", row.cls.c_str());
                                        }
                                    }
                                }
                                ImGui::PopID();
                            }
                            ImGui::EndChild();
                        }
                        if (!copied_class.empty() && std::chrono::steady_clock::now() - copied_class_at < std::chrono::seconds(3))
                            PanelUi::Text("Copied: %s", copied_class.c_str());
                        if (PanelUi::Button("Clear selection", 140.f)) selected_class_actor = 0;
                        if (esp.debug_all_classes) {
                            PanelUi::LabelValue("World classes", "%zu", snapshot.actor_classes.size());
                            if (!snapshot.actor_classes.empty()) {
                                ImGui::BeginChild("##arc_world_classes", ImVec2(0.f, 180.f),
                                    ImGuiChildFlags_Borders, ImGuiWindowFlags_AlwaysVerticalScrollbar);
                                for (const auto& info : snapshot.actor_classes) {
                                    char text[256]{};
                                    std::snprintf(text, sizeof(text),
                                        PanelUi::Tr("%-44s x%u (%u in range)", "%-44s x%u (%u в радиусе)"),
                                        info.name.c_str(), info.count, info.spatial);
                                    ImGui::TextUnformatted(text);
                                }
                                ImGui::EndChild();
                            }
                        }
                    }
                    PanelUi::EndGroup();
                } else {
                    const int bigIndex = lootSubTab - 1;
                    if (bigIndex >= 0 && bigIndex < static_cast<int>(cfg.big_classes.size())) {
                        bool anyCategory = false;
                        int column = 0;
                        for (std::size_t mi = 0; mi < cfg.mini_classes.size(); ++mi) {
                            auto& category = cfg.mini_classes[mi];
                            if (category.big_index != bigIndex) continue;
                            anyCategory = true;
                            if (column == 0) PanelUi::BeginRow(2);
                            else PanelUi::NextCell();
                            const std::string categoryTitle = base::loot_localized(category.name, uiRussian);
                            if (PanelUi::BeginGroup(categoryTitle.c_str())) {
                                if (PanelUi::SliderFloat("Draw distance", &category.distance, 10.f, 2000.f, "%.0f m"))
                                    lootLayoutDirty = true;
                                if (PanelUi::ColorEdit3("Draw color", category.color.data()))
                                    lootLayoutDirty = true;
                                std::vector<int> itemIndices;
                                for (std::size_t i = 0; i < cfg.items.size(); ++i)
                                    if (cfg.items[i].mini_index == static_cast<int>(mi)) itemIndices.push_back(static_cast<int>(i));
                                if (itemIndices.empty()) {
                                    PanelUi::Hint("No mappings in this category. Add them in Main.");
                                } else {
                                    const float listHeight = std::clamp(34.f * static_cast<float>(itemIndices.size()) + 12.f, 70.f, 220.f);
                                    char childId[48]{};
                                    std::snprintf(childId, sizeof(childId), "##loot_items_%zu", mi);
                                    ImGui::BeginChild(childId, ImVec2(0.f, listHeight), ImGuiChildFlags_Borders);
                                    for (int idx : itemIndices) {
                                        ImGui::PushID(idx);
                                        auto& item = cfg.items[static_cast<std::size_t>(idx)];
                                        const std::string label = base::loot_localized(item.show_name.empty() ? item.object_name : item.show_name, uiRussian);
                                        if (PanelUi::Toggle(label.c_str(), &item.is_draw)) lootLayoutDirty = true;
                                        ImGui::PopID();
                                    }
                                    ImGui::EndChild();
                                }
                            }
                            PanelUi::EndGroup();
                            if (++column == 2) {
                                PanelUi::EndRow();
                                column = 0;
                            }
                        }
                        if (column != 0) PanelUi::EndRow();
                        if (!anyCategory) PanelUi::Hint("No categories in this group. Add them in Main.");
                    }
                }
            }

            if (lootLayoutDirty && !ImGui::IsAnyItemActive()) {
                lootLayoutDirty = false;
                const auto& cfg = base::custom_items();
                if (base::save_custom_items(customItemsPath, cfg)) {
                    diag::info("loot layout saved: %zu groups, %zu categories, %zu entries",
                        cfg.big_classes.size(), cfg.mini_classes.size(), cfg.items.size());
                } else {
                    lootStatus = "Failed to save custom_items.json";
                    diag::warn("loot layout save failed: %ls", customItemsPath.c_str());
                }
            }
            const bool saved = settings.SaveChanged();
            PanelUi::End(saved, renderFps);
            if (!menu.Present()) running = false;
        }

        if (requestDisconnect) {
            dma.Disconnect();
            diag::info("DMA disconnected by user");
        }
        if (requestConnect) {
            connect_target();
            diag::info("DMA connect requested process=%s module=%s", processName, moduleName);
        }

        // Overlay frame.
        ImGui::SetCurrentContext(overlayGui);
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        const ImVec2 display = ImGui::GetIO().DisplaySize;
        if (snapshot.camera_from_pov && display.x > 1.f && display.y > 1.f) {
            snapshot.view_projection = base::view_projection_from_camera(snapshot.camera_location,
                snapshot.camera_right, snapshot.camera_up, snapshot.camera_forward,
                snapshot.camera_fov, display.x / display.y);
        }
        auto* draw = ImGui::GetBackgroundDrawList();

        base::EspOptions espOptions;
        espOptions.enabled = esp.enabled;
        espOptions.boxes = esp.boxes && !(battleActive && esp.battle_mode_boxes);
        espOptions.skeletons = esp.skeletons && !(battleActive && esp.battle_mode_skeletons);
        espOptions.names = esp.names && !(battleActive && esp.battle_mode_names);
        espOptions.distance = esp.distance && !(battleActive && esp.battle_mode_distance);
        espOptions.health = esp.health && !(battleActive && esp.battle_mode_health);
        espOptions.snaplines = esp.snaplines && !(battleActive && esp.battle_mode_snaplines);
        espOptions.show_local = esp.show_local && !(battleActive && esp.battle_mode_local);
        espOptions.bots = esp.bots && !(battleActive && esp.battle_mode_bots);
        espOptions.show_classes = esp.show_classes;
        espOptions.bot_max_distance = esp.bot_max_distance;
        espOptions.debug_all_classes = esp.debug_all_classes;
        espOptions.selected_actor = selected_class_actor;
        game->set_debug_classes(esp.debug_all_classes, esp.debug_classes_distance);
        espOptions.bot_color = esp.bot_color;
        espOptions.dead_bot_color = esp.dead_bot_color;
        espOptions.knocked_color = esp.knocked_color;
        espOptions.dead_player_color = esp.dead_player_color;
        espOptions.visible_box_color = esp.visible_box_color;
        espOptions.invisible_box_color = esp.invisible_box_color;
        espOptions.visible_skeleton_color = esp.visible_skeleton_color;
        espOptions.invisible_skeleton_color = esp.invisible_skeleton_color;
        espOptions.visible_name_color = esp.visible_name_color;
        espOptions.invisible_name_color = esp.invisible_name_color;
        espOptions.visible_distance_color = esp.visible_distance_color;
        espOptions.invisible_distance_color = esp.invisible_distance_color;
        espOptions.visible_snapline_color = esp.visible_snapline_color;
        espOptions.invisible_snapline_color = esp.invisible_snapline_color;
        espOptions.visibility_check = esp.visibility_check;
        espOptions.dead_bots = esp.dead_bots && !(battleActive && esp.battle_mode_dead_bots);
        espOptions.dead_bot_tag = esp.dead_bot_tag;
        espOptions.dead_players = esp.dead_players && !(battleActive && esp.battle_mode_dead_players);
        espOptions.dead_boxes = esp.dead_boxes;
        espOptions.dead_skeletons = esp.dead_skeletons;
        espOptions.dead_names = esp.dead_names;
        espOptions.dead_tag = esp.dead_tag;
        espOptions.dead_distance = esp.dead_distance;
        espOptions.knocked_tag = esp.knocked_tag;
        espOptions.max_distance = esp.max_distance;
        espOptions.name_size = esp.name_size;
        espOptions.name_offset = esp.name_offset;
        espOptions.box_style = esp.box_style;
        espOptions.box_thickness = esp.box_thickness;
        espOptions.skeleton_thickness = esp.skeleton_thickness;
        espOptions.distance_color_by_distance = esp.distance_color_by_distance;
        espOptions.snapline_color_by_distance = esp.snapline_color_by_distance;
        espOptions.snapline_origin = esp.snapline_origin;
        espOptions.russian = PanelUi::Language() == 1;
        espOptions.loot_enabled = loot.enabled && lootKeyActive && !(battleActive && esp.battle_mode_loot);
        espOptions.hide_opened_containers = loot.hide_opened_containers;
        {
            const auto& cfg = base::custom_items();
            espOptions.loot_item_enabled.resize(cfg.items.size());
            for (std::size_t i = 0; i < cfg.items.size(); ++i)
                espOptions.loot_item_enabled[i] = cfg.items[i].is_draw ? 1u : 0u;
            espOptions.loot_mini_distance.resize(cfg.mini_classes.size());
            espOptions.loot_mini_color.resize(cfg.mini_classes.size());
            for (std::size_t i = 0; i < cfg.mini_classes.size(); ++i) {
                espOptions.loot_mini_distance[i] = cfg.mini_classes[i].distance;
                espOptions.loot_mini_color[i] = cfg.mini_classes[i].color;
            }
        }
        if (game) game->set_loot_enabled(espOptions.loot_enabled);
        espOptions.shields = esp.shields && !(battleActive && esp.battle_mode_health);
        espOptions.health_mode = esp.health_mode;
        espOptions.health_bar_pos = esp.health_bar_pos;
        espOptions.health_bar_width = esp.health_bar_width;
        espOptions.health_bar_length = esp.health_bar_length;
        espOptions.shield_mode = esp.shield_mode;
        espOptions.shield_bar_pos = esp.shield_bar_pos;
        espOptions.shield_bar_width = esp.shield_bar_width;
        espOptions.shield_bar_length = esp.shield_bar_length;
        espOptions.aim_fov_circle = aim.enabled && aim.draw_fov;
        espOptions.aim_fov_radius = aim.fov_radius;
        base::draw_esp(draw, snapshot, espOptions, display.x, display.y);
        {
            base::RadarOptions radarOptions;
            radarOptions.enabled = radar.enabled;
            radarOptions.rings = radar.rings;
            radarOptions.show_bots = radar.show_bots;
            radarOptions.show_dead_bots = radar.show_dead_bots;
            radarOptions.show_player_names = radar.show_player_names;
            radarOptions.show_dead_player_names = radar.show_dead_player_names;
            radarOptions.show_bot_names = radar.show_bot_names;
            radarOptions.range = radar.range;
            radarOptions.size = radar.size;
            radarOptions.pos_x = radar.pos_x;
            radarOptions.pos_y = radar.pos_y;
            radarOptions.visibility_check = esp.visibility_check;
            radarOptions.russian = PanelUi::Language() == 1;
            radarOptions.visible_color = radar.visible_color;
            radarOptions.invisible_color = radar.invisible_color;
            radarOptions.knocked_color = radar.knocked_color;
            radarOptions.dead_player_color = radar.dead_player_color;
            radarOptions.bot_color = radar.bot_color;
            radarOptions.dead_bot_color = radar.dead_bot_color;
            base::draw_radar(*draw, snapshot, radarOptions, display.x, display.y);
        }
        // Aim output is active only while a matching hold key is down and the device is connected.
        const bool holdPlayers = overlayInput.KeyDown(aim.hold_key);
        const bool holdBots = overlayInput.KeyDown(aim.bot_hold_key);
        const bool aimHold = aim.enabled && dma.Connected() && makcu.connected() && inputFresh &&
            (holdPlayers || holdBots) && snapshot.valid && display.x > 1.f && display.y > 1.f;
        if (aimHold) {
            const auto aimTarget = base::find_aim_target(snapshot, display.x, display.y,
                aim.fov_radius, aim.max_distance, holdPlayers, holdBots, aim.check_visibility);
            if (aimTarget.found) {
                int moveX = 0;
                int moveY = 0;
                base::AimCurveSettings curveSettings;
                curveSettings.algorithm = aim.smooth_algorithm;
                curveSettings.speed = aim.speed;
                curveSettings.smoothness = aim.smoothness;
                curveSettings.curve_speed = aim.curve_speed;
                curveSettings.bezier_bend = aim.bezier_bend;
                curveSettings.abcurves_scale = aim.abcurves_scale;
                curveSettings.abcurves_renderer = aim.abcurves_renderer;
                curveSettings.abcurves_seed = aim.abcurves_seed;
                base::compute_aim_curve(aimState, aimTarget.entity_index, aimTarget.delta_x, aimTarget.delta_y,
                    curveSettings, std::chrono::steady_clock::now(), moveX, moveY);
                if (moveX != 0 || moveY != 0) {
                    const auto command = aim.makcu_command_index >= 1
                        ? base::MakcuCommand::MoveNow : base::MakcuCommand::Move;
                    std::string writeError;
                    if (!makcu.move_command(command, moveX, moveY, writeError)) {
                        if (!aimWriteErrorLogged) {
                            diag::warn("MAKCU move failed: %s", writeError.c_str());
                            aimWriteErrorLogged = true;
                        }
                    } else {
                        aimWriteErrorLogged = false;
                    }
                }
            } else {
                base::reset_aim_curve(aimState);
            }
        } else {
            base::reset_aim_curve(aimState);
        }

        if (overlayHud) {
            char hud[320]{};
            std::snprintf(hud, sizeof(hud), PanelUi::Tr("Free DMA Arc Raiders | by Rezo  |  Render %.0f FPS  |  DMA: %s  |  Snapshot: %s  |  Entities: %zu",
                "Free DMA Arc Raiders | от Rezo  |  Рендер %.0f FPS  |  DMA: %s  |  Снимок: %s  |  Сущности: %zu"),
                renderFps, localize_status(dma.Status()).c_str(), snapshot.status.c_str(), snapshot.entities.size());
            draw->AddText({20.f, 20.f}, IM_COL32(245, 245, 245, 235), hud);
        }

        ImGui::Render();
        // Transparent overlay normally (alpha 0); Fuser mode clears to opaque black
        // so the topmost click-through window hides desktop icons and the taskbar.
        const float clear[4]{0.f, 0.f, 0.f, focusMode ? 1.f : 0.f};
        context->OMSetRenderTargets(1, &target, nullptr);
        context->ClearRenderTargetView(target, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        const auto present = swapChain->Present(0, 0);
        if (FAILED(present)) break;
        if (present == DXGI_STATUS_OCCLUDED) Sleep(20);

        ++fpsFrames;
        ++renderedFrames;
        const auto now = std::chrono::steady_clock::now();
        const auto fpsElapsed = now - fpsMark;
        if (fpsElapsed >= std::chrono::milliseconds(500)) {
            renderFps = static_cast<float>(fpsFrames) / std::chrono::duration<float>(fpsElapsed).count();
            renderMs = std::chrono::duration<float, std::milli>(fpsElapsed).count() / static_cast<float>(fpsFrames);
            fpsFrames = 0;
            fpsMark = now;
        }
        if (smoke && renderedFrames >= (smokeConnect ? 600u : 90u)) running = false;

        const auto step = std::chrono::nanoseconds(
            static_cast<long long>(1e9 / std::clamp(renderHz, 30.f, 300.f)));
        nextRenderFrame += step;
        const auto afterWork = std::chrono::steady_clock::now();
        if (nextRenderFrame < afterWork - step) nextRenderFrame = afterWork;
        framePacer.WaitUntil(nextRenderFrame);
    }

    RestoreTaskbarsFromFocus();
    sampler.stop();
    makcu.disconnect();
    settings.SaveChanged();
    dma.Disconnect();
    unregister_hotkeys();
    menu.Destroy();
    ImGui::SetCurrentContext(overlayGui);
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    overlayGui = nullptr;
    cleanup_device();
    DestroyWindow(window);
    UnregisterClassW(wc.lpszClassName, instance);
    if (singleInstance) CloseHandle(singleInstance);
    diag::info("=== Free DMA Arc Raiders stop exitCode=0 frames=%u ===", renderedFrames);
    diag::shutdown();
    return 0;
}
