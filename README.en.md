<p align="center">
  <b>English</b> · <a href="README.md">Русский</a>
</p>

<p align="center">
  <img src="docs/banner-en.svg" alt="Free DMA Arc Raiders" width="100%">
</p>

<p align="center">
  <a href="https://github.com/statusbanned/free-dma-arc-raiders/releases/latest"><img src="https://img.shields.io/github/v/release/statusbanned/free-dma-arc-raiders?style=for-the-badge&label=release&color=3b82f6" alt="Release"></a>
  <img src="https://img.shields.io/badge/ARC%20Raiders-Steam%20only-1b2838?style=for-the-badge&logo=steam&logoColor=white" alt="Steam only">
  <img src="https://img.shields.io/badge/platform-Windows%2010%2F11%20x64-0ea5e9?style=for-the-badge&logo=windows&logoColor=white" alt="Windows x64">
  <img src="https://img.shields.io/badge/C%2B%2B-20-00599C?style=for-the-badge&logo=cplusplus&logoColor=white" alt="C++20">
  <img src="https://img.shields.io/badge/DMA-read--only-22c55e?style=for-the-badge" alt="Read-only DMA">
  <a href="https://www.virustotal.com/gui/file/b648983e950751ba6ecc12bc7e0a9736ec4bee90e2cf8d81bb01ac4f342c1682?nocache=1"><img src="https://img.shields.io/badge/VirusTotal-ArcDMA.exe%20report-394EFF?style=for-the-badge&logo=virustotal&logoColor=white" alt="VirusTotal report"></a>
</p>

> [!IMPORTANT]
> **Only the Steam version of ARC Raiders is supported** (`PioneerGame.exe`).
> Versions from other launchers and third-party builds are not supported.

**Free DMA Arc Raiders** is an external DMA panel for **ARC Raiders** (Unreal Engine 5) by **Rezo**.
It reads game memory via DMA in **read-only** mode and draws ESP, a mini radar and loot highlights
over the game window. Built with **C++20**, **Dear ImGui**, **D3D11** and the **MemProcFS** runtime.

---

## ✨ Features

| Module | What it does |
| --- | --- |
| **Player ESP** | Boxes (full or corner brackets), skeletons, HP (text / bar / text + bar), shields, names, distance, snaplines. Separate colors for visible and invisible targets, knocked and dead players. |
| **ARC bots** | Bot classification by class (Wasp, Hornet, Bastion, Bombardier, etc.), names, distance, color and a separate max distance. Dead bots with the `[corpse]` tag. |
| **Mini radar** | Circular world-space radar that always rotates with the camera. Players, bots, dead and knocked targets, configurable names, range, size, position and colors. |
| **Loot ESP** | Containers, loot items and world objects. Search by name, class or category, flexible categories and subcategories, per-type distance and color, hide opened containers. |
| **AimBot (MAKCU)** | Separate activation keys for players and ARC bots, FOV radius, max distance, visibility check, EMA / Linear / Bezier / ABCurves smoothing and MAKCU output (`km.move` / `km.move_now`). Disabled by default. |
| **Interface** | Modern menu in Russian and English (`EN / RU`), status HUD, Fuser mode (black background), monitor selection, 30–300 Hz render and sampling rates, global hotkeys. |
| **Reliability** | Automatic reconnect after game restart, re-discovery of `GObjects` and structures, single-instance guard, settings stored in `panel.ini`. |

---

## 📸 Screenshots

| Player ESP | Mini radar |
| :---: | :---: |
| ![Player ESP settings](docs/screenshots/overlay-players-en.png) | ![Mini radar settings](docs/screenshots/overlay-radar-en.png) |
| **AimBot** | **Loot ESP** |
| ![AimBot settings](docs/screenshots/aimbot-en.png) | ![Loot ESP settings](docs/screenshots/loot-en.png) |
| **ARC bots** | **General settings** |
| ![ARC bots settings](docs/screenshots/overlay-arc-en.png) | ![General settings](docs/screenshots/general-en.png) |

---

## 🚀 Quick Start

1. Download **`Free-DMA-Arc-Raiders-v1.0.0.zip`** from the [Releases](https://github.com/statusbanned/free-dma-arc-raiders/releases/latest) page.
2. Extract the archive into a separate folder (do not run `ArcDMA.exe` directly from the archive).
3. Run **`ArcDMA.exe`**.
4. Press **`Insert`** to show or hide the menu and **`End`** to exit.
5. Open **General → DMA connection** and click **Connect**, or enable **Auto connect at start**.

> [!NOTE]
> The panel always targets the `PioneerGame.exe` process (Steam version of ARC Raiders).
> AimBot is disabled by default — enable it manually on the **AimBot** tab.

---

## 🧩 Requirements

- **OS:** Windows 10 / 11 x64
- **Game:** Steam version of ARC Raiders only (`PioneerGame.exe`)
- **DMA:** MemProcFS-compatible device; the required runtime files (`vmm.dll`, `leechcore.dll`, `FTD3XX.dll`, `FTD3XXWU.dll`, `dma_backend.dll`, `info.db`) are included in the release
- **MAKCU** *(optional)*: COM device for AimBot output (4,000,000 or 115,200 baud)
- **Building from source:** Visual Studio with "Desktop development with C++" and CMake

---

## 🛡 VirusTotal Check

Report for the **`ArcDMA.exe`** executable:

- **SHA-256:** `b648983e950751ba6ecc12bc7e0a9736ec4bee90e2cf8d81bb01ac4f342c1682`
- **VirusTotal:** [open the ArcDMA.exe report](https://www.virustotal.com/gui/file/b648983e950751ba6ecc12bc7e0a9736ec4bee90e2cf8d81bb01ac4f342c1682?nocache=1)

> [!WARNING]
> A VirusTotal report does not guarantee that a file is completely safe. Review the source code or build the project yourself before running it.

---

## 🎮 Controls

| Action | Default | Where to change |
| --- | --- | --- |
| Show / hide menu | `Insert` | General → Keybinds → Menu Key |
| Exit the panel | `End` | General → Keybinds → Exit Key |
| Reconnect DMA | not bound | General → Keybinds → Reconnect |
| Fuser mode (black background) | not bound | General → Keybinds → Fuser mode |
| AimBot activation (players / ARC bots) | configurable | AimBot → General |
| Loot ESP activation (Hold / Toggle) | configurable | Loot → Main |

All settings are saved automatically next to the executable:

- `panel.ini` — main settings, hotkeys, ESP, radar, AimBot and window geometry;
- `custom_items.json` — Loot ESP categories, distances, colors and item visibility;
- `basepanel.log` — panel operation log (created on launch).

To reset settings, close the panel and delete `panel.ini` (and `custom_items.json` if needed) — the files will be recreated with default values.

---

## 🛠 Building from Source

```powershell
cd Base

# Build the DMA version and run offline tests (CTest)
.\scripts\build.ps1 -Dma -Test

# Release build: Base\build\ArcDMA.exe + dma_backend.dll + runtime
.\scripts\build.ps1 -Dma
```

The x64 `vmm.lib` and `leechcore.lib` libraries are already included in `Base/runtime/lib`.
Without the `-Dma` flag, the panel builds without the DMA backend — the menu and offline part
work, but connecting to the game is unavailable.

---

## 📁 Project Structure

| Path | Purpose |
| --- | --- |
| `Base/src/` | Panel source code: menu, ESP, radar, DMA client, ARC Raiders module, AimBot and MAKCU |
| `Base/src/arc/` | ARC Raiders game logic: `UWorld`, players, camera, bones, HP, bots, offsets |
| `Base/third_party/` | Dear ImGui and DMALibrary |
| `Base/runtime/` | MemProcFS runtime and `vmm.lib` / `leechcore.lib` |
| `Base/assets/` | Font, ABCurves data and the `custom_items.json` item database |
| `Base/scripts/` | Build script `build.ps1` |
| `Base/tests/` | Offline tests (menu, ini, ESP, radar, AimBot, ARC, DMA) |
| `docs/screenshots/` | Interface screenshots (RU and EN) |

A detailed technical description of the architecture, `panel.ini` format and ARC Raiders module
internals (in Russian) is available in [`Base/README.md`](Base/README.md).

---

## ❓ FAQ

**The panel does not connect to the game.**
Make sure the Steam version of ARC Raiders is running (process `PioneerGame.exe`), all files from
the release are next to `ArcDMA.exe`, and the DMA device is visible to the system. Details are
written to `basepanel.log`.

**AimBot does not move the mouse.**
It is disabled by default. Enable it on the **AimBot** tab, check the MAKCU connection and hold
the assigned activation key.

**Does the panel work with Epic Games or other versions?**
No. Only the **Steam version** of ARC Raiders is supported.

**Do I need to restart the panel after restarting the game?**
No. Once connected, the panel tracks the `PioneerGame.exe` process and reconnects automatically.

---

## ⚠️ Disclaimer

This project was created for research and educational purposes and is not affiliated with Embark
Studios. Using third-party software may violate the game's rules and lead to an account ban — use
it at your own risk. The author is not responsible for any consequences.

<p align="center"><sub>Made by <b>Rezo</b> · Free DMA Arc Raiders</sub></p>