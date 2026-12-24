// C++20, Windows x64, BasePanel: menu window placement and PanelUi settings window tests.
#include "menu_window.h"
#include "imgui_impl_win32.h"
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

void Check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
BOOL CALLBACK Collect(HMONITOR handle, HDC, LPRECT, LPARAM data) {
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(handle, &info);
    reinterpret_cast<std::vector<RECT>*>(data)->push_back(info.rcWork);
    return TRUE;
}
void Pump() {
    MSG message{};
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&message); DispatchMessageW(&message); }
}
bool Near(float a, float b, float tolerance = 1.5f) { return std::fabs(a - b) <= tolerance; }

int main() {
    ImGui_ImplWin32_EnableDpiAwareness();
    std::filesystem::create_directories("work");
    const auto file = std::filesystem::absolute(std::filesystem::path("work") / (L"menu-" + std::to_wstring(GetCurrentProcessId()) + L".ini"));
    std::filesystem::remove(file);
    ID3D11Device* device{};
    ID3D11DeviceContext* context{};
    D3D_FEATURE_LEVEL level{};
    Check(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
        &device, &level, &context)), "WARP device failed");
    const auto instance = GetModuleHandleW(nullptr);
    // Production already has an overlay context when it creates the menu.
    auto* overlay = ImGui::CreateContext();
    PanelUi::SetLanguage(0);
    Check(PanelUi::Language() == 0 && std::string(PanelUi::Localize("Enabled")) == "Enabled",
        "Default interface language must be English");
    PanelUi::ToggleLanguage();
    Check(PanelUi::Language() == 1 && std::string(PanelUi::Localize("Enabled")) == "Включено" &&
        std::string(PanelUi::Tr("English", "Русский")) == "Русский",
        "Interface language toggle did not switch to Russian");
    PanelUi::ToggleLanguage();
    Check(PanelUi::Language() == 0 && std::string(PanelUi::Localize("Enabled")) == "Enabled",
        "Interface language toggle did not switch back to English");
    std::vector<RECT> monitors;
    EnumDisplayMonitors(nullptr, nullptr, Collect, reinterpret_cast<LPARAM>(&monitors));
    Check(!monitors.empty(), "No monitors");
    RECT expected{};
    for (const auto& work : monitors) {
        ImGui::SetCurrentContext(overlay);
        MenuWindow menu;
        Check(menu.Create(instance, device, context, file.wstring(), L"missing-font.ttf"), "Menu creation failed");
        Check(ImGui::GetCurrentContext() == overlay, "Create changed the caller context");
        Check(ImGui::GetIO().BackendRendererUserData == nullptr, "Menu backend leaked into the overlay context");
        Pump();
        const int width = std::min(1020L, work.right - work.left), height = std::min(700L, work.bottom - work.top);
        Check(SetWindowPos(menu.Handle(), nullptr, work.left, work.top, width, height, SWP_NOZORDER | SWP_NOACTIVATE) != FALSE,
            "Cross-monitor placement failed");
        Pump();
        SendMessageW(menu.Handle(), WM_EXITSIZEMOVE, 0, 0);
        Check(menu.SavePlacement(), "Placement save failed");
        GetWindowRect(menu.Handle(), &expected);
        menu.Show(false);
        Check(!IsWindowVisible(menu.Handle()), "Hide failed");
        menu.Show(true);
        Pump();
        for (int frame = 0; frame < 3; ++frame) {
            Check(menu.BeginFrame(), "Menu frame failed");
            PanelUi::Status status{};
            PanelUi::Begin(menu.Handle(), false, status);
            PanelUi::End(true, 144.f);
            Check(menu.Present(), "Menu present failed");
        }
        menu.Destroy();
        MenuWindow restored;
        Check(restored.Create(instance, device, context, file.wstring(), L"missing-font.ttf"), "Menu restore failed");
        Pump();
        RECT actual{};
        GetWindowRect(restored.Handle(), &actual);
        Check(EqualRect(&actual, &expected) != FALSE, "Monitor coordinates or window size changed on restart");
        SendMessageW(restored.Handle(), WM_CLOSE, 0, 0);
        Check(restored.Closed(), "Close did not request orderly shutdown");
        restored.Destroy();
    }

    // Top-bar settings tabs: one page at a time, sub-tab persistence, language persistence.
    ImGui::SetCurrentContext(overlay);
    MenuWindow ui;
    Check(ui.Create(instance, device, context, file.wstring(), L"missing-font.ttf"), "UI menu creation failed");
    { wchar_t title[128]{}; GetWindowTextW(ui.Handle(), title, 128); Check(std::wstring(title) == L"Free DMA Arc Raiders | by Rezo", "Menu window title must be Free DMA Arc Raiders | by Rezo"); }
    Check(PanelUi::ActiveTab() == PanelUi::TabGeneral, "Settings must open on General tab");
    PanelUi::SetLanguage(1);
    Check(PanelUi::Language() == 1, "Language switch to Russian was not applied");
    { wchar_t title[128]{}; GetWindowTextW(ui.Handle(), title, 128); Check(std::wstring(title) == L"Free DMA Arc Raiders | от Rezo", "Russian menu window title wrong"); }
    Check(std::string(PanelUi::Localize("AimBot")) == "АимБот" &&
        std::string(PanelUi::Localize("Keybinds")) == "Бинды" &&
        std::string(PanelUi::Localize("Menu Key")) == "Клавиша меню" &&
        std::string(PanelUi::Localize("Exit Key")) == "Клавиша выхода" &&
        std::string(PanelUi::Localize("Reconnect")) == "Реконнект" &&
        std::string(PanelUi::Localize("Fuser mode")) == "Fuser-режим" &&
        std::string(PanelUi::Localize("Fuser mode (black background)")) == "Fuser-режим (чёрный фон)" &&
        std::string(PanelUi::Localize("Players")) == "Игроки" &&
        std::string(PanelUi::Localize("Arc")) == "Arc" &&
        std::string(PanelUi::Localize("Battle Mode")) == "Боевой режим",
        "New left tabs / keybind / Fuser mode strings are not localized");
    Check(std::string(PanelUi::Localize("Focus mode (black background)")) == "Focus mode (black background)",
        "Old Focus mode label must be gone from the translation table");
    Check(std::string(PanelUi::Localize("Smoothing curve")) == "Кривая сглаживания" &&
        std::string(PanelUi::Localize("Curve speed")) == "Скорость кривой" &&
        std::string(PanelUi::Localize("Bezier bend")) == "Изгиб Безье" &&
        std::string(PanelUi::Localize("ABCurves scale")) == "Масштаб ABCurves" &&
        std::string(PanelUi::Localize("ABCurves packet renderer")) == "Пакетный рендерер ABCurves" &&
        std::string(PanelUi::Localize("Linear")) == "Линейная" &&
        std::string(PanelUi::Localize("Bezier")) == "Безье" &&
        std::string(PanelUi::Localize("ABCurves model loaded: abcurves_continuous.bin")) ==
            "Модель ABCurves загружена: abcurves_continuous.bin" &&
        std::string(PanelUi::Localize("Activation key (players)")) == "Клавиша активации (игроки)" &&
        std::string(PanelUi::Localize("Activation key (ARC bots)")) == "Клавиша активации (ARC-боты)" &&
        std::string(PanelUi::Localize("Show dead bots")) == "Показывать мёртвых ботов" &&
        std::string(PanelUi::Localize("Show player names")) == "Показывать имена игроков" &&
        std::string(PanelUi::Localize("Show dead player names")) == "Показывать имена мёртвых игроков" &&
        std::string(PanelUi::Localize("Show bot names")) == "Показывать имена ботов" &&
        std::string(PanelUi::Localize("Dead bot color")) == "Цвет мёртвых ботов",
        "ABCurves aim smoothing / radar strings are not localized");
    Pump();
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(MonitorFromWindow(ui.Handle(), MONITOR_DEFAULTTONEAREST), &info);
    const RECT work = info.rcWork;
    const int uiW = std::min(1020L, work.right - work.left), uiH = std::min(700L, work.bottom - work.top);
    Check(SetWindowPos(ui.Handle(), nullptr, work.left, work.top, uiW, uiH, SWP_NOZORDER | SWP_NOACTIVATE) != FALSE, "UI placement failed");
    Pump();
    SendMessageW(ui.Handle(), WM_EXITSIZEMOVE, 0, 0);
    bool groupToggle{};
    float uiValue = 60.f;
    int drawnTab = -1;
    auto render = [&](MenuWindow& window) {
        Check(window.BeginFrame(), "UI frame failed");
        PanelUi::Status status{};
        status.connected = true;
        status.snapshotValid = true;
        status.entities = 3;
        const int active = PanelUi::Begin(window.Handle(), true, status);
        drawnTab = active;
        Check(active >= 0 && active < PanelUi::TabCount, "Active tab out of range");
        Check(PanelUi::BodyMin().y >= 40.f && PanelUi::BodyMax().y > PanelUi::BodyMin().y + 100.f &&
            PanelUi::BodyMax().x > PanelUi::BodyMin().x,
            "Top tab bar must reserve space above the page area");
        if (active == PanelUi::TabGeneral) {
            int sub = PanelUi::TabSubTab(PanelUi::TabGeneral);
            static const char* const generalTabs[]{"General", "Input", "Diagnostics"};
            if (PanelUi::SubTabs("general_tabs", generalTabs, 3, &sub))
                PanelUi::SetTabSubTab(PanelUi::TabGeneral, sub);
        } else if (active == PanelUi::TabOverlay) {
            int sub = PanelUi::TabSubTab(PanelUi::TabOverlay);
            static const char* const overlayTabs[]{"Players", "Arc", "Battle Mode"};
            if (PanelUi::SubTabs("overlay_tabs", overlayTabs, 3, &sub))
                PanelUi::SetTabSubTab(PanelUi::TabOverlay, sub);
        } else if (active == PanelUi::TabAimBot) {
            int sub = PanelUi::TabSubTab(PanelUi::TabAimBot);
            static const char* const aimTabs[]{"General", "MAKCU"};
            if (PanelUi::SubTabs("aim_tabs", aimTabs, 2, &sub))
                PanelUi::SetTabSubTab(PanelUi::TabAimBot, sub);
        }
        // Outer two-column row whose groups open nested rows (Overlay -> Players layout).
        PanelUi::BeginRow(2);
        if (PanelUi::BeginGroup("Left group")) {
            PanelUi::BeginRow(2);
            PanelUi::SliderFloat("Inner A", &uiValue, 30.f, 300.f, "%.0f");
            PanelUi::NextCell();
            PanelUi::SliderFloat("Inner B", &uiValue, 30.f, 300.f, "%.0f");
            PanelUi::EndRow();
        }
        PanelUi::EndGroup();
        PanelUi::NextCell();
        if (PanelUi::BeginGroup("Right group")) {
            PanelUi::Toggle("Right toggle", &groupToggle);
        }
        PanelUi::EndGroup();
        PanelUi::EndRow();
        if (PanelUi::BeginGroup("Display")) {
            PanelUi::Toggle("Enabled", &groupToggle);
            PanelUi::SliderFloat("FPS limit", &uiValue, 30.f, 300.f, "%.0f");
            PanelUi::BeginRow(2);
            PanelUi::SliderFloat("A", &uiValue, 30.f, 300.f, "%.0f");
            PanelUi::NextCell();
            PanelUi::SliderFloat("B", &uiValue, 30.f, 300.f, "%.0f");
            PanelUi::EndRow();
            float color[3]{1.f, 0.5f, 0.25f};
            PanelUi::ColorEdit3("Color", color);
            PanelUi::ChipToggle("Chip", &groupToggle);
            PanelUi::Button("Apply", 100.f);
            PanelUi::Hint("test");
        }
        PanelUi::EndGroup();
        PanelUi::SetHotkeyLabels("F6", "F7");
        PanelUi::End(true, 300.f);
        Check(window.Present(), "UI present failed");
    };
    render(ui);
    Check(drawnTab == PanelUi::TabGeneral, "Default page must be General");
    for (int tab = 0; tab < PanelUi::TabCount; ++tab) {
        PanelUi::OpenTab(tab);
        render(ui);
        Check(PanelUi::ActiveTab() == tab && drawnTab == tab, "Top tab selection did not switch the active page");
    }
    PanelUi::OpenTab(-1);
    PanelUi::OpenTab(PanelUi::TabCount);
    render(ui);
    Check(PanelUi::ActiveTab() == PanelUi::TabLoot, "Out-of-range tab index must be ignored");
    PanelUi::OpenTab(PanelUi::TabGeneral);
    PanelUi::SetTabSubTab(PanelUi::TabGeneral, 1); // Input is a sub-tab of General only
    PanelUi::OpenTab(PanelUi::TabOverlay);
    PanelUi::SetTabSubTab(PanelUi::TabOverlay, 3); // Battle Mode
    PanelUi::OpenTab(PanelUi::TabAimBot);
    PanelUi::SetTabSubTab(PanelUi::TabAimBot, 1); // MAKCU
    render(ui);
    render(ui);
    Check(PanelUi::ActiveTab() == PanelUi::TabAimBot && drawnTab == PanelUi::TabAimBot, "AimBot tab must stay active");
    Check(PanelUi::TabSubTab(PanelUi::TabGeneral) == 1 && PanelUi::TabSubTab(PanelUi::TabOverlay) == 3 &&
        PanelUi::TabSubTab(PanelUi::TabAimBot) == 1, "Page sub-tabs were not applied");
    ui.Destroy();

    MenuWindow restoredUi;
    Check(restoredUi.Create(instance, device, context, file.wstring(), L"missing-font.ttf"), "UI restore failed");
    Pump();
    Check(PanelUi::Language() == 1, "Russian language choice was not persisted across restart");
    Check(PanelUi::ActiveTab() == PanelUi::TabAimBot, "Active top tab was not persisted across restart");
    Check(PanelUi::TabSubTab(PanelUi::TabGeneral) == 1 && PanelUi::TabSubTab(PanelUi::TabOverlay) == 3 &&
        PanelUi::TabSubTab(PanelUi::TabAimBot) == 1, "Page sub-tabs were not persisted across restart");
    PanelUi::SetLanguage(0);
    render(restoredUi);
    Check(drawnTab == PanelUi::TabAimBot, "Restored tab must draw");
    restoredUi.Destroy();

    // Simulate a saved location on a disconnected display.
    WritePrivateProfileStringW(L"Menu", L"X", L"-30000", file.c_str());
    WritePrivateProfileStringW(L"Menu", L"Y", L"-30000", file.c_str());
    MenuWindow recovered;
    Check(recovered.Create(instance, device, context, file.wstring(), L"missing-font.ttf"), "Off-screen restore failed");
    Pump();
    RECT actual{};
    GetWindowRect(recovered.Handle(), &actual);
    MONITORINFO recoveredInfo{sizeof(recoveredInfo)};
    Check(GetMonitorInfoW(MonitorFromRect(&actual, MONITOR_DEFAULTTONULL), &recoveredInfo) != FALSE, "Window remained off-screen");
    Check(actual.left >= recoveredInfo.rcWork.left && actual.top >= recoveredInfo.rcWork.top &&
        actual.right <= recoveredInfo.rcWork.right && actual.bottom <= recoveredInfo.rcWork.bottom, "Recovered menu is not fully visible");
    recovered.Destroy();

    // Ctrl+click on a slider opens manual numeric input; Enter commits the typed value.
    {
        ImGuiContext* sliderContext = ImGui::CreateContext();
        ImGui::SetCurrentContext(sliderContext);
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = {800.f, 600.f};
        io.DeltaTime = 1.f / 60.f;
        io.BackendPlatformName = "test";
        io.BackendRendererName = "test";
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        io.Fonts->AddFontDefault();
        PanelUi::Theme();
        float value = 50.f;
        auto frame = [&]() {
            ImGui::NewFrame();
            ImGui::SetNextWindowPos({0.f, 0.f}, ImGuiCond_Always);
            ImGui::SetNextWindowSize({500.f, 200.f}, ImGuiCond_Always);
            ImGui::Begin("ctrl_click_test", nullptr,
                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar);
            PanelUi::SliderFloat("Offset", &value, 0.f, 1000.f, "%.0f %%");
            ImGui::End();
            ImGui::Render();
        };
        frame();
        io.AddMousePosEvent(300.f, 25.f);
        io.AddKeyEvent(ImGuiKey_LeftCtrl, true);
        io.AddKeyEvent(ImGuiMod_Ctrl, true);
        frame();
        io.AddMouseButtonEvent(0, true);
        frame();
        io.AddMouseButtonEvent(0, false);
        io.AddKeyEvent(ImGuiKey_LeftCtrl, false);
        io.AddKeyEvent(ImGuiMod_Ctrl, false);
        frame();
        io.AddInputCharacter('7');
        io.AddInputCharacter('5');
        frame();
        io.AddKeyEvent(ImGuiKey_Enter, true);
        frame();
        io.AddKeyEvent(ImGuiKey_Enter, false);
        frame();
        Check(std::fabs(value - 75.f) < 0.5f, "Ctrl+click manual slider input did not commit entered value");
        ImGui::DestroyContext(sliderContext);
        ImGui::SetCurrentContext(overlay);
    }

    ImGui::DestroyContext(overlay);
    context->Release();
    device->Release();
    std::filesystem::remove(file);
    std::cout << "Menu render, left tabs (select/sub-tabs/persist), hide/show, placement across "
              << monitors.size() << " monitor(s), size and disconnected-display recovery passed\n";
}
