<p align="center">
  <b>Русский</b> · <a href="README.en.md">English</a>
</p>

<p align="center">
  <img src="docs/banner.svg" alt="Free DMA Arc Raiders" width="100%">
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
> **Поддерживается только Steam-версия ARC Raiders** (`PioneerGame.exe`).
> Версии из других лаунчеров и сторонние сборки не поддерживаются.

**Free DMA Arc Raiders** — внешняя DMA-панель для **ARC Raiders** (Unreal Engine 5) от **Rezo**.
Читает память игры через DMA в режиме **read-only** и рисует ESP, мини-радар и loot-подсветку
поверх окна игры. Написана на **C++20** с использованием **Dear ImGui**, **D3D11** и runtime
**MemProcFS**.

---

## ✨ Возможности

| Модуль | Что умеет |
| --- | --- |
| **ESP игроков** | Боксы (обычные или угловые), скелеты, HP (текст / полоса / текст + полоса), щиты, имена, дистанция, снаплайны. Отдельные цвета для видимых и невидимых целей, нокнутых и мёртвых игроков. |
| **ARC-боты** | Классификация ботов по классам (Wasp, Hornet, Bastion, Bombardier и др.), имена, дистанция, цвет и отдельная максимальная дальность. Мёртвые боты с тегом `[corpse]`. |
| **Мини-радар** | Круговой радар в мировых координатах, всегда повёрнут по камере. Игроки, боты, мёртвые и нокнутые цели, настраиваемые имена, дальность, размер, позиция и цвета. |
| **Loot ESP** | Контейнеры, предметы лута и объекты мира. Поиск по названию, классу или категории, гибкие категории и подкатегории, дистанция и цвет каждого типа, скрытие открытых контейнеров. |
| **AimBot (MAKCU)** | Отдельные клавиши активации для игроков и ARC-ботов, FOV-радиус, максимальная дистанция, проверка видимости, сглаживание EMA / Linear / Bezier / ABCurves и вывод через MAKCU (`km.move` / `km.move_now`). По умолчанию выключен. |
| **Интерфейс** | Современное меню на русском и английском (`EN / RU`), HUD статуса, Fuser-режим (чёрный фон), выбор монитора, частота рендера и сэмплинга 30–300 Гц, глобальные горячие клавиши. |
| **Устойчивость** | Автоматическое переподключение после перезапуска игры, поиск `GObjects` и структур заново, защита от запуска двух копий, настройки в `panel.ini`. |

---

## 📸 Скриншоты

| ESP игроков | Мини-радар |
| :---: | :---: |
| ![Настройки ESP игроков](docs/screenshots/overlay-players.png) | ![Настройки мини-радара](docs/screenshots/overlay-radar.png) |
| **AimBot** | **Loot ESP** |
| ![Настройки AimBot](docs/screenshots/aimbot.png) | ![Настройки Loot ESP](docs/screenshots/loot.png) |
| **ARC-боты** | **Основные настройки** |
| ![Настройки ARC-ботов](docs/screenshots/overlay-arc.png) | ![Основные настройки](docs/screenshots/general.png) |

---

## 🚀 Быстрый старт

1. Скачайте архив **`Free-DMA-Arc-Raiders-v1.0.0.zip`** со страницы [Releases](https://github.com/statusbanned/free-dma-arc-raiders/releases/latest).
2. Распакуйте архив в отдельную папку (не запускайте `ArcDMA.exe` прямо из архива).
3. Запустите **`ArcDMA.exe`**.
4. Нажмите **`Insert`**, чтобы открыть или скрыть меню, **`End`** — чтобы выйти.
5. Откройте **Основные → Подключение DMA** и нажмите **«Подключить»** либо включите **«Автоподключение при старте»**.

> [!NOTE]
> Панель всегда нацелена на процесс `PioneerGame.exe` (Steam-версия ARC Raiders).
> AimBot по умолчанию выключен — включите его вручную во вкладке **АимБот**.

---

## 🧩 Требования

- **ОС:** Windows 10 / 11 x64
- **Игра:** только **Steam-версия ARC Raiders** (`PioneerGame.exe`)
- **DMA:** устройство, совместимое с MemProcFS; необходимые runtime-файлы (`vmm.dll`, `leechcore.dll`, `FTD3XX.dll`, `FTD3XXWU.dll`, `dma_backend.dll`, `info.db`) уже входят в релиз
- **MAKCU** *(опционально)*: COM-устройство для вывода движений AimBot (скорость 4 000 000 или 115 200 бод)
- **Для сборки из исходников:** Visual Studio с компонентом «Разработка классических приложений на C++» и CMake

---

## 🛡 Проверка на VirusTotal

Отчёт о проверке исполняемого файла **`ArcDMA.exe`**:

- **SHA-256:** `b648983e950751ba6ecc12bc7e0a9736ec4bee90e2cf8d81bb01ac4f342c1682`
- **VirusTotal:** [открыть отчёт ArcDMA.exe](https://www.virustotal.com/gui/file/b648983e950751ba6ecc12bc7e0a9736ec4bee90e2cf8d81bb01ac4f342c1682?nocache=1)

> [!WARNING]
> Отчёт VirusTotal не гарантирует полную безопасность файла. Перед запуском проверяйте исходный код и при необходимости собирайте проект самостоятельно.

---

## 🎮 Управление

| Действие | По умолчанию | Где изменить |
| --- | --- | --- |
| Открыть / скрыть меню | `Insert` | Основные → Бинды → Клавиша меню |
| Завершить работу панели | `End` | Основные → Бинды → Клавиша выхода |
| Переподключение DMA | не назначено | Основные → Бинды → Реконнект |
| Fuser-режим (чёрный фон) | не назначено | Основные → Бинды → Fuser-режим |
| Активация AimBot (игроки / ARC-боты) | настраивается | АимБот → Основные |
| Активация Loot ESP (Hold / Toggle) | настраивается | Лут → Главная |

Все настройки автоматически сохраняются рядом с исполняемым файлом:

- `panel.ini` — основные настройки, горячие клавиши, ESP, радар, AimBot и геометрия окна;
- `custom_items.json` — категории, дистанции, цвета и видимость предметов Loot ESP;
- `basepanel.log` — журнал работы панели (создаётся при запуске).

Чтобы сбросить настройки, закройте панель и удалите `panel.ini` (и при необходимости `custom_items.json`) — файлы будут созданы заново со значениями по умолчанию.

---

## 🛠 Сборка из исходников

```powershell
cd Base

# Сборка DMA-версии и запуск офлайн-тестов (CTest)
.\scripts\build.ps1 -Dma -Test

# Релизная сборка: Base\build\ArcDMA.exe + dma_backend.dll + runtime
.\scripts\build.ps1 -Dma
```

Библиотеки `vmm.lib` и `leechcore.lib` для x64 уже лежат в `Base/runtime/lib`.
Без флага `-Dma` собирается версия без DMA-бэкенда — меню и офлайн-часть работают,
подключение к игре недоступно.

---

## 📁 Структура проекта

| Путь | Назначение |
| --- | --- |
| `Base/src/` | Исходный код панели: меню, ESP, радар, DMA-клиент, модуль ARC Raiders, AimBot и MAKCU |
| `Base/src/arc/` | Игровая логика ARC Raiders: `UWorld`, игроки, камера, кости, HP, боты, оффсеты |
| `Base/third_party/` | Dear ImGui и DMALibrary |
| `Base/runtime/` | Runtime MemProcFS и `vmm.lib` / `leechcore.lib` |
| `Base/assets/` | Шрифт, кривые ABCurves и база предметов `custom_items.json` |
| `Base/scripts/` | Скрипт сборки `build.ps1` |
| `Base/tests/` | Офлайн-тесты (меню, ini, ESP, радар, AimBot, ARC, DMA) |
| `docs/screenshots/` | Скриншоты интерфейса |

Подробное техническое описание архитектуры, формата `panel.ini` и внутренностей модуля ARC
Raiders — в [`Base/README.md`](Base/README.md).

---

## ❓ Частые вопросы

**Панель не подключается к игре.**
Убедитесь, что запущена именно Steam-версия ARC Raiders (процесс `PioneerGame.exe`), рядом с
`ArcDMA.exe` лежат все файлы из релиза, а DMA-устройство видно системе. Подробности пишутся в
`basepanel.log`.

**AimBot не двигает мышь.**
Он выключен по умолчанию. Включите его во вкладке **АимБот**, проверьте подключение MAKCU и
удерживайте назначенную клавишу активации.

**Работает ли панель с Epic Games или другими версиями?**
Нет. Поддерживается только **Steam-версия** ARC Raiders.

**Игра перезапустилась — нужно перезапускать панель?**
Нет. После подключения панель сама отслеживает процесс `PioneerGame.exe` и переподключается.

---

## ⚠️ Дисклеймер

Проект создан в исследовательских и образовательных целях и не связан с Embark Studios.
Использование стороннего ПО может нарушать правила игры и привести к блокировке аккаунта —
используйте на свой страх и риск. Автор не несёт ответственности за любые последствия.

<p align="center"><sub>Сделано <b>Rezo</b> · Free DMA Arc Raiders</sub></p>