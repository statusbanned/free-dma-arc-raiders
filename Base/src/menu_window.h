// C++20, Windows x64, BasePanel: menu host window and ImGui UI toolkit.
#pragma once
#include <Windows.h>
#include <d3d11.h>
#include <string>
#include <filesystem>
#include "imgui.h"

// The menu owns a platform window; its coordinates are independent of the overlay.
class MenuWindow {
public:
    bool Create(HINSTANCE instance, ID3D11Device* device, ID3D11DeviceContext* context,
        const std::wstring& settings, const std::filesystem::path& font);
    void Destroy();
    void Show(bool visible);
    bool BeginFrame();
    bool Present();
    bool SavePlacement();
    void RecoverPlacement();
    HWND Handle() const { return window_; }
    ImGuiContext* Gui() const { return gui_; }
    bool Closed() const { return closed_; }
private:
    static LRESULT CALLBACK Procedure(HWND, UINT, WPARAM, LPARAM);
    bool CreateTarget();
    HWND window_{};
    HINSTANCE instance_{};
    ImGuiContext* gui_{};
    ID3D11Device* device_{};
    ID3D11DeviceContext* context_{};
    IDXGISwapChain* swap_{};
    ID3D11RenderTargetView* target_{};
    UINT width_{}, height_{};
    bool closed_{}, dirty_{}, visible_{true}, moving_{};
    ULONGLONG changedAt_{};
    std::wstring settings_;
};

namespace PanelUi {
// Top-bar settings tabs: 0 General, 1 Overlay, 2 AimBot, 3 Loot.
inline constexpr int TabGeneral = 0;
inline constexpr int TabOverlay = 1;
inline constexpr int TabAimBot = 2;
inline constexpr int TabLoot = 3;
inline constexpr int TabCount = 4;

struct Status {
    bool connected{};
    bool snapshotValid{};
    unsigned entities{};
    float sampleHz{};
    unsigned monitorHz{};
    int monitorWidth{};
    int monitorHeight{};
};

void Theme();
// Panel.ini path: remembers interface language, active left tab and per-tab sub-tabs.
void SetSettingsPath(const std::wstring& path);
// Interface language: 0 = English, 1 = Russian. Persisted as [Menu] Language in panel.ini.
int Language();
void SetLanguage(int language);
void ToggleLanguage();
// Explicit English/Russian pick for built strings and dynamic labels.
const char* Tr(const char* english, const char* russian);
// Table lookup used by every UI widget; returns the original text when no translation exists.
const char* Localize(const char* text);

// Top-bar settings tab selection (0..4). Selecting a tab persists it as [Menu] ActiveTab.
void OpenTab(int tab);
int ActiveTab();
// Inner sub-tab of a top-level tab, persisted as [Menu] SubTab<N>.
int TabSubTab(int tab);
void SetTabSubTab(int tab, int subtab);
// Key names shown in the footer hint line.
void SetHotkeyLabels(const char* menuKey, const char* exitKey);

// Draws the shell (top bar with horizontal tabs + scrollable page child) and returns
// the active top-level tab (0..4). The caller draws the active page inside the child and
// calls End(), which closes the page and draws the footer (status + key hints + FPS).
int Begin(HWND window, bool connected, const Status& status = {});
void End(bool saved, float fps);
ImVec2 BodyMin();
ImVec2 BodyMax();

// Inner underlined tab strip rendered inside a page. Returns true when the selection changed.
bool SubTabs(const char* id, const char* const* tabs, int count, int* current, float fixedWidth = 0.f);

// Screenshot-style widgets.
bool BeginGroup(const char* title, bool defaultOpen = true);
void EndGroup();
void BeginRow(int columns = 2);
void NextCell();
void EndRow();
bool Toggle(const char* label, bool* value);
bool ChipToggle(const char* label, bool* value);
bool SliderFloat(const char* label, float* value, float low, float high, const char* format = "%.3f", ImGuiSliderFlags flags = 0);
bool SliderInt(const char* label, int* value, int low, int high, const char* format = "%d", ImGuiSliderFlags flags = 0);
bool Combo(const char* label, int* current, const char* const* items, int count, float width = 0.f);
bool InputText(const char* label, char* buffer, size_t capacity);
bool ColorEdit3(const char* label, float* color, ImGuiColorEditFlags flags = 0);
bool Button(const char* label, float width = 0.f);
void Hint(const char* text);
void Text(const char* fmt, ...);
void LabelValue(const char* label, const char* fmt, ...);
}
