// C++20, Windows x64, BasePanel tests: IniSettings persistence and validation.
#include "ini_settings.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

void Check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }

int main() {
    const auto work = std::filesystem::absolute("work");
    std::filesystem::create_directories(work);
    const auto file = work / (L"settings-" + std::to_wstring(GetCurrentProcessId()) + L".ini");
    // An existing Unicode INI also verifies that unknown sections survive saves.
    {
        std::ofstream output(file, std::ios::binary);
        const std::wstring initial = L"\xFEFF[Existing]\r\nKeep=42\r\n";
        output.write(reinterpret_cast<const char*>(initial.data()), std::streamsize(initial.size() * sizeof(wchar_t)));
    }
    const auto path = file.wstring();
    {
        bool enabled = false; float distance = 150.f; char filter[80] = "";
        unsigned mask = 0, key = 0;
        IniSettings settings(path);
        settings.Bind(L"Panel", L"Enabled", enabled);
        settings.Bind(L"Panel", L"Distance", distance, 10.f, 500.f);
        settings.Bind(L"Input", L"Mask", mask, 0u, 511u);
        settings.Bind(L"Input", L"Key", key, 0u, 25u);
        settings.BindText(L"Inspector", L"Filter", filter, sizeof(filter));
        Check(!enabled && distance == 150.f && mask == 0u && key == 0u, "Missing values changed defaults");
        enabled = true; distance = 275.5f; mask = 0x1a5u; key = 9u;
        const std::string text = "\xD0\xB2\xD0\xB5\xD0\xBB\xD0\xB8\xD0\xBA";
        std::copy(text.begin(), text.end(), filter); filter[text.size()] = 0;
        Check(settings.SaveChanged(), "Autosave failed");
        // Runtime shutdown must not erase the user's enabled checkbox from disk.
        enabled = false; settings.AcceptCurrent();
        Check(settings.SaveChanged(), "Ignoring shutdown changes failed");
    }
    {
        bool enabled = false; float distance = 10.f; char filter[80] = "";
        unsigned mask = 0, key = 0;
        IniSettings settings(path);
        settings.Bind(L"Panel", L"Enabled", enabled);
        settings.Bind(L"Panel", L"Distance", distance, 10.f, 500.f);
        settings.Bind(L"Input", L"Mask", mask, 0u, 511u);
        settings.Bind(L"Input", L"Key", key, 0u, 25u);
        settings.BindText(L"Inspector", L"Filter", filter, sizeof(filter));
        Check(enabled && distance == 275.5f, "Enabled state or fractional distance did not survive restart");
        Check(mask == 0x1a5u && key == 9u, "Unsigned settings did not survive restart");
        Check(std::string(filter) == "\xD0\xB2\xD0\xB5\xD0\xBB\xD0\xB8\xD0\xBA", "UTF-8 filter did not survive restart");
        enabled = false; Check(settings.SaveChanged(), "Disable was not saved");
        Check(GetPrivateProfileIntW(L"Panel", L"Enabled", 1, path.c_str()) == 0, "Disabled checkbox did not persist");
        Check(GetPrivateProfileIntW(L"Existing", L"Keep", 0, path.c_str()) == 42, "Unknown settings were erased");
    }
    WritePrivateProfileStringW(L"Panel", L"Distance", L"nan", path.c_str());
    {
        float distance = 150.f;
        IniSettings settings(path); settings.Bind(L"Panel", L"Distance", distance, 10.f, 500.f);
        Check(distance == 150.f, "Non-finite setting was accepted");
    }
    WritePrivateProfileStringW(L"Panel", L"Distance", L"9000", path.c_str());
    {
        float distance = 150.f;
        IniSettings settings(path); settings.Bind(L"Panel", L"Distance", distance, 10.f, 500.f);
        Check(distance == 500.f, "Setting was not clamped to its UI range");
    }
    WritePrivateProfileStringW(L"Input", L"Mask", L"9000", path.c_str());
    WritePrivateProfileStringW(L"Input", L"Key", L"not-a-number", path.c_str());
    {
        unsigned mask = 0, key = 7;
        IniSettings settings(path);
        settings.Bind(L"Input", L"Mask", mask, 0u, 511u);
        settings.Bind(L"Input", L"Key", key, 0u, 25u);
        Check(mask == 511u, "Unsigned setting was not clamped to its UI range");
        Check(key == 7u, "Invalid unsigned setting replaced the default");
    }
    const auto missing = work / (L"settings-retry-" + std::to_wstring(GetCurrentProcessId()));
    {
        bool enabled = false;
        IniSettings settings((missing / L"panel.ini").wstring());
        settings.Bind(L"Panel", L"Enabled", enabled); enabled = true;
        Check(!settings.SaveChanged(), "Write failure was reported as success");
        std::filesystem::create_directory(missing);
        Check(settings.SaveChanged(), "Failed save was not retried");
        Check(GetPrivateProfileIntW(L"Panel", L"Enabled", 0, (missing / L"panel.ini").c_str()) == 1, "Retry did not persist the setting");
    }
    // Missing panel.ini must be generated with all bound defaults at startup.
    const auto generated = work / (L"generated-defaults-" + std::to_wstring(GetCurrentProcessId()) + L".ini");
    std::filesystem::remove(generated);
    {
        bool enabled = true;
        float distance = 150.f;
        char process[32] = "PioneerGame.exe";
        IniSettings settings(generated.wstring());
        settings.Bind(L"Panel", L"Enabled", enabled);
        settings.Bind(L"Panel", L"Distance", distance, 10.f, 500.f);
        settings.BindText(L"DMA", L"Process", process, sizeof(process));
        Check(!std::filesystem::exists(generated), "Missing config was created before defaults were requested");
        Check(settings.WriteDefaultsIfMissing(), "Default config generation failed");
        Check(std::filesystem::exists(generated), "Default config file was not created");
        Check(GetPrivateProfileIntW(L"Panel", L"Enabled", 0, generated.c_str()) == 1, "Default bool was not written");
        Check(GetPrivateProfileIntW(L"Panel", L"Distance", 0, generated.c_str()) == 150, "Default float was not written");
        wchar_t proc[64]{};
        GetPrivateProfileStringW(L"DMA", L"Process", L"", proc, 64, generated.c_str());
        Check(std::wstring(proc) == L"PioneerGame.exe", "Default text was not written");
    }
    {
        bool enabled = false;
        float distance = 10.f;
        char process[32] = "";
        IniSettings settings(generated.wstring());
        settings.Bind(L"Panel", L"Enabled", enabled);
        settings.Bind(L"Panel", L"Distance", distance, 10.f, 500.f);
        settings.BindText(L"DMA", L"Process", process, sizeof(process));
        Check(enabled && distance == 150.f && std::string(process) == "PioneerGame.exe", "Generated defaults did not load back");
        Check(settings.WriteDefaultsIfMissing(), "Existing config must not be rewritten as defaults");
        enabled = false; distance = 275.f;
        Check(settings.SaveChanged(), "Saving changed values after generation failed");
    }
    {
        bool enabled = true;
        float distance = 10.f;
        IniSettings settings(generated.wstring());
        settings.Bind(L"Panel", L"Enabled", enabled);
        settings.Bind(L"Panel", L"Distance", distance, 10.f, 500.f);
        Check(!enabled && distance == 275.f, "Existing config was overwritten by defaults");
    }
    std::filesystem::remove(generated);
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, path.c_str());
    std::filesystem::remove(file);
    std::filesystem::remove(missing / L"panel.ini");
    std::filesystem::remove(missing);
    std::cout << "Settings persistence, restart, validation and retry checks passed\n";
}
