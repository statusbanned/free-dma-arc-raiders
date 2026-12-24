# Free DMA Arc Raiders — внешний DMA-софт под ARC Raiders (UE5)

> **Free DMA Arc Raiders | от Rezo** (English: **Free DMA Arc Raiders | by Rezo**)
>
> Имя проекта и окна — **Free DMA Arc Raiders**; исполняемый файл — **`ArcDMA.exe`**.
> Внутренние имена классов окон, `panel.ini`, `custom_items.json`, логи `basepanel*.log` и
> папка проекта `arc\Base` сохранены для совместимости.
Каркас на C++20 / MSVC x64, выделенный из `stalzone` и переделанный под **ARC Raiders**
(`PioneerGame.exe`, Unreal Engine 5). В проекте нет логики STALZONE/Deadlock: игровая часть
вынесена в модуль `base::GameModule` (`src/arc/game_arc.cpp`), который читает память цели
только через DMA (read-only).

Возможности ESP для ARC Raiders:
- игроки: бокс, скелет, HP (текст / полоса / текст + полоса), имя, дистанция, снаплайны;
- ARC-боты (Wasp, Hornet, Bastion, Bombardier и др.): классификация по FName, имя, дистанция,
  опциональный бокс с настраиваемым цветом;
- разметка команд (свой / союзник / враг), Battle Mode, FOV-круг и существующий aim-выход
  через MAKCU (по умолчанию выключен).

## Что внутри

| Путь | Назначение |
| --- | --- |
| `src/main.cpp` | Оверлей (ImGui + D3D11, click-through, topmost), меню, хоткеи Insert/End, цикл сэмплинга и aim-выхода, режимы `--smoke`, `--smoke-connect`, `--connect` |
| `src/menu_window.*` | Отдельное окно меню и UI-тулкит `PanelUi` (тема, вкладки, плавающие окна, виджеты) |
| `src/dma_client.*`, `src/dma_api.h`, `src/dma_backend.cpp` | Асинхронное подключение к процессу, `Read`/`Write`/`ReadBatch` (scatter), `ModuleBase`, `Maintain`, чтение состояния клавиш через DMA |
| `src/dma_input.h`, `src/dma_key_bitmap.h`, `src/dma_key_state.inc` | Снимок клавиатуры/мыши целевой Windows-сессии |
| `src/game_api.h` | Интерфейс `GameModule`, структуры `Snapshot`, `Entity`, `Vec3`, `Mat4` |
| `src/game_probe.*` | Встроенный модуль-проба: читает PE-заголовок (`MZ`) по базе модуля и подтверждает, что DMA-чтение работает |
| `src/arc/game_arc.*`, `src/arc/decrypt.*`, `src/arc/pioneer_decrypt.*`, `src/arc/arc_math.h`, `src/arc/ArcNames.h`, `src/arc/offsets.h`, `src/arc/arc_dec8.h` | Модуль ARC Raiders: цепочка UWorld, игроки, камера, кости, здоровье, ARC-боты; перенесённая из `other/2Simple_ARC_DMA` расшифровка/оффсеты |
| `src/arc/MemoryController.*`, `src/arc/GameStructures.h`, `src/arc/Global.h` | Адаптер `mem.Read` поверх `DmaClient` и типы UE5 для перенесённого ARC-кода |
| `src/game_sampler.*` | Фоновый поток сэмплера с настраиваемой частотой и замером `work_ms`/`Hz` |
| `src/esp_math.h` | Проекция мира в экран (row-vector матрица), расстояние, градиент цвета |
| `src/esp_overlay.*` | Общая отрисовка ESP: рамки, имена, дистанция, здоровье, снаплайны, FOV-круг |
| `src/aim_math.h` | Выбор цели ближе к прицелу в радиусе FOV и сглаживание относительного движения |
| `src/aim_curves.h`, `src/ABCurves/`, `assets/abcurves_continuous.bin` | Кривые сглаживания аима: EMA / Linear / Bezier / ABCurves (планировщик Continuous Planner и 1 kHz GRU packet renderer, порт из `other/VeoxRobRun-master`) |
| `src/makcu_protocol.h`, `src/makcu_serial.*` | Формат команд MAKCU (`km.move`, `km.move_now`) и COM-транспорт |
| `src/diag_log.*`, `src/ini_settings.h`, `src/frame_pacer.h`, `src/performance.h` | Логи/краш-лог, сохранение настроек в `panel.ini`, таймер кадра |
| `third_party/` | Dear ImGui и DMALibrary (исходники) |
| `runtime/` | `vmm.lib`, `leechcore.lib` и runtime MemProcFS для `-Dma` сборки |
| `tests/` | Офлайн-тесты: меню/UI, ini, scatter-ридер, проекция/aim/MAKCU |

## Сборка и проверка

```powershell
.\scripts\build.ps1 -Dma -Test   # конфигурация + сборка + CTest
.\scripts\build.ps1 -Dma        # релиз: build\ArcDMA.exe + dma_backend.dll + runtime
```

Нужны Visual Studio (Desktop C++ + CMake) и x64 `vmm.lib`/`leechcore.lib` в
`runtime\lib`. Без `-Dma` собирается панель без DMA-бэкенда (кнопки меню и оверлей
работают, подключение недоступно).

## Запуск

- `build\ArcDMA.exe` — обычный запуск, подключение по кнопке `Connect` или
  `Auto connect at start`.
- `build\ArcDMA.exe --connect` — сразу подключиться к процессу из `[DMA] Process`.
- `build\ArcDMA.exe --smoke` — 90 кадров и штатный выход (offline-проверка окна/меню).
- `build\ArcDMA.exe --smoke-connect` — 600 кадров с попыткой подключения.

Два экземпляра одновременно не запускаются (мьютекс `Local\BasePanel_SingleInstance`).
Оверлей перекрывает основной монитор; `Insert` открывает/скрывает меню, `End` завершает
работу. Цели aim-выхода по умолчанию выключены (`[AIM] Enabled=0`).

После подключения панель сама отслеживает перезапуск игры: при смене/исчезновении PID
`PioneerGame.exe` она закрывает старую DMA-сессию, ждёт появления процесса и переподключается
без перезапуска панели, заново находя `GObjects`, `UWorld`, классы и скелеты. Кнопка
`Disconnect` отключает автопереподключение. Если per-launch входы `.data` для `GObjects` не
декодируются, модуль ARC находит `GObjects` scatter-сканом 64-КиБ страниц младших 4 ГБ по
смещению `+0x1D30` с проверкой заголовка `Objects/NumElements` и чанков.

## Настройки `panel.ini` (рядом с EXE)

- `[DMA]`: `Process` (имя процесса, по умолчанию `PioneerGame.exe`; модуль ARC всегда
  приводит значение к `PioneerGame.exe`, поэтому устаревшее имя из чужого профиля, например
  `deadlock.exe`, автоматически исправляется при старте и перед подключением), `Module`
  (пусто = основной модуль), `AutoConnect`, `UpdateRateHz` (5–300).
  `[LOOT]`: `Enabled`, `ActivationKey` (0 = None), `ActivationMode` (0 = Hold, 1 = Toggle), `HideOpenedContainers`.
- `[Display]`: `OverlayHud`, `RenderHz` (30–300).
- `[Input]`: `WatchedKey` (VK-код для отладки DMA-ввода).
- `[ESP]`: `Enabled`, `Boxes`, `Skeletons`, `Names`, `Distance`, `Health`, `Snaplines`,
  `ShowLocal`, `Bots`, `ShowClasses` (debug: сырое имя UClass у бота в строке ESP),
  `BotMaxDistance` (отдельная дальность ботов 10–2000 м), `DebugAllClasses` и
  `DebugClassesDistance` (debug: подписи классов пространственных не-бот акторов в радиусе,
  включая стриминговые уровни — предметы, ящики, куклы; шумовые классы геометрии
  `StaticMeshActor`/`DecalActor`/`BP_Decal_*`/`BP_Cmr_*` скрыты из подписей, но видны в
  списке `World classes`, который показывает все разрешённые классы мира, включая
  не-пространственные системные актёры без `RootComponent`),
  цвета `BotColorR/G/B` и `DeadBotColorR/G/B` (цвет мёртвых ботов-трупов),
  `KnockedColorR/G/B` (цвет скелета, ника и тега `[knocked]` у нокнутых) и `DeadPlayerColorR/G/B` (цвет мёртвых игроков),
  `DeadBots`/`DeadBotTag`/`DeadPlayers` (показывать мёртвых ботов, тег `[corpse]`, мёртвых игроков),
  `DeadBoxes`/`DeadSkeletons`/`DeadNames`/`DeadTag`/`DeadDistance` (что рисовать у мёртвых
  игроков; имя и тег раздельно; мёртвые боты используют глобальные `Names`/`Distance` и
  `DeadBots`/`DeadBotTag`/`DeadBotColor`),
  `KnockedTag` (показывать тег `[knocked]` у нокнутых), `Shields` (показывать щит),
  `VisibilityCheck` и цвета `VisibleBoxColorR/G/B`, `InvisibleBoxColorR/G/B`,
  `VisibleSkeletonColorR/G/B`, `InvisibleSkeletonColorR/G/B`,
  `VisibleNameColorR/G/B`, `InvisibleNameColorR/G/B`,
  `VisibleDistanceColorR/G/B`, `InvisibleDistanceColorR/G/B`,
  `VisibleSnaplineColorR/G/B`, `InvisibleSnaplineColorR/G/B` (цвета видимых/невидимых игроков),
  `DistanceColorByDistance`, `SnaplineColorByDistance`, `SnaplineOrigin` (0 = Bottom, 1 = Center, 2 = Top),
  `HealthBar*` и `ShieldBar*` (режим/толщина/длина/позиция/отступ в % от бокса, 0–1000%),
  `MaxDistance`, `NameSize`, `NameOffset`, `SkeletonThickness`, `BoxThickness`, `BoxStyle`,
  `ShieldMode`,  и `BattleMode*` (`BattleModeBoxes`, `Skeletons`, `Names`,
  `Distance`, `Health`, `Snaplines`, `Bots`, `DeadBots`, `DeadPlayers`, `Local`).
- `[LOOT]`: `Enabled`. Дистанция/цвет категорий и видимость элементов хранятся в самом
  `custom_items.json` (схема `arc_panel_loot_layout`) и редактируются в UI.
- `[AIM]`: `Enabled`, `DrawFov`, `FovRadius`, `MaxDistance`, `Speed`, `Smoothness`,
  `SmoothAlgorithm` (0 = EMA, 1 = Linear, 2 = Bezier, 3 = ABCurves), `CurveSpeed`,
  `BezierBend`, `ABCurvesScale`, `ABCurvesRenderer`, `ABCurvesSeed` (0 = random per target),
  `HoldKey` (клавиша активации для игроков), `BotHoldKey` (отдельная клавиша активации для ARC-ботов),
  `CheckVisibility` (пропускать невидимые цели), `MakcuAutoConnect`, `MakcuPort`,
  `MakcuBaud` (0 = 4000000, 1 = 115200), `MakcuCommand` (0 = `km.move`, 1 = `km.move_now`).
- `[Hotkeys]`: `MenuKey` (по умолчанию Insert), `ExitKey` (End), `ReconnectKey` (0 = None),
  `FuserModeKey` (0 = None) — глобальные горячие клавиши (RegisterHotKey, VK 0–255).
- `[RADAR]` (мини-радар на оверлее): `Enabled`, `Rings`, `ShowBots`, `ShowDeadBots`, `ShowPlayerNames`, `ShowDeadPlayerNames`, `ShowBotNames`, `Range` (10–500 м), `Size` (80–360 px), `PosX`, `PosY` (0–8000 px), цвета `VisibleColor*`, `InvisibleColor*`, `KnockedColor*`, `DeadColor*`, `BotColor*`, `DeadBotColor*`. Старый ключ `ShowNames` читается только как fallback для трёх новых `Show*Names` (если новых ключей ещё нет).
- `[Menu]`: `Language` (0 = English, 1 = Русский), `ActiveTab` (0 General, 1 Overlay,
  2 AimBot, 3 Loot), `SubTab0..3` (внутренняя подвкладка каждой вкладки), `TabLayout` (5 —
  текущая раскладка; старые значения ActiveTab/SubTab автоматически переносятся) и
  геометрия окна меню `X/Y/Width/Height`; старые ключи `[UiWindows]` и `[RADAR_MAP]` больше не читаются.

## Меню и выбор монитора

В правом верхнем углу верхней панели, слева от кнопок «свернуть» и «закрыть», находится
переключатель языка `EN / RU`: он мгновенно меняет подписи, подсказки, вкладки и названия
групп между английским и русским и сохраняет выбор в `[Menu] Language` файла `panel.ini`.

Меню — один экран с горизонтальными вкладками в верхней панели (на месте прежнего
заголовка приложения): `General`, `Overlay`, `AimBot`, `Loot`, шрифт 14 px,
активная вкладка подчёркнута синей полосой; отдельные плавающие окна настроек не
открываются. Справа в верхней панели — переключатель `EN / RU`, свернуть/закрыть.
Статус (`Waiting for Game...` / `Connected...` / `In Game`) перенесён в нижнюю строку
рядом с подсказкой клавиш; справа — `Saved | FPS`.

- `General` — внутренние подвкладки `General / Input / Diagnostics` (подвкладка `Input`
  есть только здесь): `Keybinds` (Menu Key, Exit Key, Reconnect, Fuser mode), `Display`
  (монитор, частота экрана, FPS limit, Refresh rate, `Fuser mode (black background)`),
  `Overlay HUD` (перенесён из Overlay), `DMA connection`; `Input` — DMA-ввод, основные и
  нажатые клавиши; `Diagnostics` — диагностика и цель ARC.
- `Overlay` — внутренние подвкладки `Players` (в русском UI «Игроки»), `Arc`, `Radar`, `Battle Mode`:
  - `Players`: группы расположены в 2 колонки — `Overlay` | `Names`, `Skeletons` | `Boxes`,
    `Health & shields` | `Dead entities`, `Distance` | `Lines (snaplines)`;
  - `Arc`: `ARC bots`;
  - `Radar`: настройки мини-радара на оверлее (`Mini radar`);
  - `Battle Mode`: настройки боевого режима.
- Компактные элементы: селекты `Hold / Toggle` (`Activation mode`) шириной по тексту
  (+padding), кнопки `Activation key` и биндов в `Keybinds` — по тексту (+28 px), а не на
  всю ширину; уменьшены отступы страницы и групп.
- `AimBot` — внутренние подвкладки `General / MAKCU`. В `General` две отдельные кнопки
  активации: `Activation key (players)` (`[AIM] HoldKey`) и `Activation key (ARC bots)`
  (`[AIM] BotHoldKey`, по умолчанию обе — правая кнопка мыши). При удержании клавиши
  игроков выбираются только `EntityKind::Player`, при удержании клавиши ботов — только
  `EntityKind::NPC`; при обеих — оба типа. `Check visibility` (`[AIM] CheckVisibility`,
  включено по умолчанию) пропускает цели с `EntityVisibility::Invisible`; `Unknown`
  (нет валидных timestamp) не блокируется. Для игроков видимость считается по
  `LastRenderTime`/`LastRenderTimeOnScreen` меша, для ARC-ботов читается та же пара с
  `RootComponent` (`SkeletalMeshStyleComponent`, `+0x470/+0x474`); если корневой компонент
  не отдаёт timestamps, бот остаётся `Unknown`.
- `Loot` — сверху группа `Item search` (общий поиск по всем предметам: имя, класс,
  категория/подкатегория; результаты показывают путь «категория / подкатегория» и включают
  предмет по клику), затем горизонтальная полоса подвкладок категорий (`Main`, `Containers`,
  `Loot Items`, `World Objects`, пользовательские; ширина кнопок — `Category Button Width`).
  Содержимое вкладки категории раскладывается в 2 колонки по подкатегориям. В `Main` сверху
  группа `Loot` (`Enabled`, `Activation key`,
  `Activation mode`, `Hide opened containers`), затем редактор `custom_items.json`, внизу —
  `Class display (debug)` (перенесена из `General -> Diagnostics`).
- Выбор вкладок и подвкладок сохраняется в `panel.ini` (`[Menu] ActiveTab`, `SubTab0..4`;
  для `Overlay` — `SubTab2`: 0 Players, 1 Arc, 2 Battle Mode).

## Keybinds (глобальные горячие клавиши)

- `General -> Keybinds`: `Menu Key` (по умолчанию Insert — показать/скрыть меню),
  `Exit Key` (End — выход из панели), `Reconnect` (переподключение DMA: Disconnect +
  Connect) и `Fuser mode` (включить/выключить Fuser mode).
- Клик по кнопке бинда перехватывает следующую нажатую клавишу клавиатуры (мышь и
  модификаторы не принимаются); повторный клик отменяет захват, правый клик очищает бинд
  (None). На время захвата старые горячие клавиши снимаются.
- Все четыре бинда регистрируются через `RegisterHotKey` (`MOD_NOREPEAT`), поэтому
  работают системно, даже когда в фокусе игра; при занятой/дублирующейся клавише выводится
  предупреждение, а в лог пишется `global hotkey unavailable`. Клавиши aim/battle/loot
  (`Activation key`) по-прежнему читаются через DMA-снимок и настраиваются в своих вкладках.

В `General -> Display` доступны:
- `Monitor` — выбор монитора для оверлея (перечисление через `EnumDisplayMonitors`,
  сохранение `[Display] Monitor` в `panel.ini`; при смене окно оверлея переносится
  на выбранный монитор и swapchain пересоздаётся под его размер);
- `Display refresh rate` — применение частоты выбранного монитора через
  `ChangeDisplaySettingsExW`;
- `FPS limit` (RenderHz, 30-300) и `Refresh rate` (частота сэмплера, 30-300 Гц);
- строка состояния «Overlay W x H at N Hz | render ... | DMA ...».

При `WM_DISPLAYCHANGE` список мониторов перечитывается, выбранный монитор
сохраняется по идентификатору устройства (`\\.\DISPLAYn`). При старте в лог
пишется строка `monitors=N selected=I monitor=...`.

## Модуль ARC Raiders (UE5, `PioneerGame.exe`)

`src/arc/game_arc.*` реализует `base::GameModule` и подключён в `main.cpp` как
`create_arc_game()`. Через DMA (read-only) он:
- находит активный `UWorld` обратным сканом живого массива GObjects (UEDumper-схема
  CL-1479628: `GObjects.Address` из статических входов, `Objects`/`NumElements` с XOR/bswap,
  vtable `UWorld=0x14CB60520`, проверка `LevelCollections+0x320 → PersistentLevel+0x20 →
  Actors+0x110/+0x118`); `Base/src/arc/arc_dec8.h` содержит блок обновляемых констант;
- находит `PlayerController` по имени класса `BP_PioneerPlayerController_C`, берёт `Pawn`
  из `PC+0x428`, `PlayerState` из `PC+0x408`, `PlayerCameraManager` из списка актёров и
  читает POV (`+0x500` location, `+0x528` rotation, `+0x550` FOV) одним DMA-чтением;
- читает UObject-заголовок (4 XOR-слота `+0x20..+0x80`) и FName-пул для динамических имён
  классов: `BP_PioneerCharacter_C` → игроки, `C_*` из `ArcNames.h` → ARC-боты;
- для игроков пакетно (`DmaClient::ReadBatch`) читает позицию mesh, HP/максимум HP из
  `UHealthComponent` (`+0x490`/`+0x360`), статус (`PS+0x510`), команду (`+0x812`), имя из
  `FObfuscatedString` (`PS+0x470`, UTF-8 с поддержкой кириллицы) и скелет из
  `USkeletalMeshComponent+0xB08` (97 local bone-space transforms) + `USkeleton+0xC8`
  (`RefBoneInfo`) + `ComponentToWorld+0x300`; для ботов — `RootComponent+0x258`,
  позицию `+0x300` и `bIsDestroyed+0x1240`.

Статус снапшота пишется в `basepanel.log`: `ARC: players=N bots=M actors=K`,
`ARC: waiting for world (...)`, `ARC: camera not ready`. Проверенные смещения,
формулы расшифровки и evidence — в `../../docs/arc/arc-raiders.md`.

**Текущая сборка:** живая проверка 2026-12-22 на `PioneerGame.exe` PID 13984
(`pioneer_2.10.x-CL-1479628`, FileVersion 5.7.4.0, образ `0x12AEC000`, база
`0x140000000`) подтверждена; `--smoke-connect` завершается exit 0 с
`ARC: players=1 bots=0 actors=~77`, `work≈0.7..5 мс` после прогрева, `bones=24`,
`hp=100/100`. Для другого размера образа модуль по-прежнему явно пишет
`ARC: offsets need update (PioneerGame image 0x...)`.

## Как добавить новую игру

1. Реализовать `base::GameModule` (пример — `game_probe.cpp`): в `sample()` читать
   через `DmaClient` адреса цели, камеру/матрицу, список сущностей и заполнять
   `Snapshot` (`view_projection`, `entities` с `feet/head`, `name`, `distance`,
   `health/max_health`, `color`).
2. Подключить модуль в `main.cpp` вместо `create_probe_game()` и добавить его
   `GameModule*` в `sampler.start(...)`.
3. Подтверждённые RVA/смещения и структуры хранить отдельно с указанием сборки
   (PID, база модуля, версия/хэш) и не смешивать с общим кодом.

Соглашение о матрице: `view_projection` — row-vector (DirectX), трансляция в
`m[12..14]`, проекция — `project_point()` из `esp_math.h`.

## Скелеты, стиль и шрифт

- Скелеты: `src/arc/game_arc.cpp` рисует минимальный 2D-скелет из 12 линий по 13 точкам:
  шея (`BONE_NECK_01=5`) → левое/правое плечо (`BONE_UPPERARM_L/R=9/43`), шея → грудь
  (`BONE_SPINE_03=4`) → таз (`BONE_PELVIS=1`), плечо → локоть (`LOWERARM=10/44`) → кисть
  (`HAND=11/45`), таз → колено (`CALF=66/70`) → стопа (`FOOT=67/71`). `BONE_HEAD=7`
  дочитывается только как верхняя точка бокса/aim. CL-1479628:
  `CachedBoneSpaceTransforms` (`0xB08`) как local-to-parent + иерархия из
  `USkeleton::RefBoneInfo` (`0xC8`, `USkeleton` через `SkeletalMesh+0x188`) и
  `USceneComponent::ComponentToWorld` (`0x300`). Видимые игроки (в конусе до 1000 м, запас
  под aspect до 21:9) обновляют позу в том же сэмпле, что и позицию: `ComponentToWorld`
  читается в общем scatter-батче игроков, затем массивы `CachedBoneSpaceTransforms` всех
  видимых игроков читаются одним `DmaClient::ReadRawBatch` (scatter без слияния диапазонов).
  Локальной интерполяции/задержки нет. Иерархия, список нужных индексов и указатель TArray
  кэшируются на 30–59 с со сдвигом по адресу mesh (чтобы несколько игроков не перечитывались
  в одном сэмпле) и перечитываются при сбое; для невидимых/внеэкранных игроков и разового
  сбоя чтения используется последняя валидная поза, сдвинутая по смещению mesh. Для ботов
  кости не читаются: их бокс строится по эвристической половине высоты типа.
- Оверлей `src/esp_overlay.*` повторяет визуальный стиль stalzone: тени линий/текста, скелет
  линиями с тенью, белый бокс с тенью, health bar слева с тёмным фоном, строка
  `имя HP дистанция` над боксом (дистанция с градиентом red→green), снаплайн с тенью.
  ARC-боты рисуются отдельным цветом (`BotColor`, по умолчанию оранжевый), без HP-бара,
  скелета и квадратов (боксы для ботов отключены полностью); мёртвые боты используют
  `Dead color`, тег `[corpse]` включается отдельно (`DeadBotTag`), а имя и дистанция следуют
  глобальным `Names`/`Distance` (не зависят от `DeadNames`/`DeadDistance` мёртвых игроков).
  Игроки разделяются по состоянию (`PlayerStatus`): живые получают цвета
  видимости/невидимости для бокса, скелета, ника, дистанции и линий; нокнутые (DBNO/Crabbed)
  рисуют скелет и ник цветом `Knocked color` (независимо от видимости и тега) и могут
  иметь подпись `[knocked]`; мёртвые (`Dead`/`Defeated` или HP <= 0) — цвет
  `Dead player color` и подпись `[dead]`. HP-бар и число HP не рисуются при
  `health <= 0` (и для мёртвых).
  В `Overlay Settings -> Игроки`: `Overlay -> Check visibility` включает проверку
  видимости (видимым считается игрок, чей меш отрисован на экране в текущем кадре: оба
  render timestamp меша равны текущему on-screen timestamp локального игрока). Если
  проверка выключена, все живые и нокнутые игроки используют цвета `Invisible color`.
  Цвета настраиваются отдельно в группах `Names`, `Skeletons`, `Boxes`, `Distance`,
  `Lines (snaplines)` (`Visible color` / `Invisible color`); `Color by distance`
  перекрывает цвета дистанции/линий градиентом. Мёртвые игроки сохраняют
  `Dead player color`, боты и теги `[knocked]`/`[dead]`/`[corpse]` не перекрашиваются;
  подписи `[visible]`/`[invisible]` не рисуются. `Lines -> Origin` задаёт начало
  снаплайнов: `Bottom` (низ экрана), `Center` (центр), `Top` (верх).
  В группе `Names` находятся `Knocked color` (цвет скелета и ника нокнутого) и
  `Show [knocked] tag` (показ тега `[knocked]`). Группа `Dead entities` содержит `Show dead players` и `Dead player color`,
  а также `Show boxes`, `Show skeletons`, `Show names`, `Show state tag`,
  `Show distance` — что именно рисовать у мёртвых игроков (имя и тег раздельно).
  Мёртвые боты управляются только группой `Arc`: `Show dead`, `Show [corpse] tag`,
  `Dead color` и глобальными `Names`/`Distance`.
  `Health / Shield -> Offset` задаётся в
  процентах от размера бокса сущности (0–1000%), поэтому отступ баров от бокса одинаковый
  относительно на любом расстоянии.
- Щиты (`Shields` в `Overlay Settings -> Игроки`): читаются `UHealthComponent::Armor`
  (`+0x1B0`) и `ArmorMax` (`+0x1B8`, ёмкость). У щита свои независимые настройки
  `Mode` (Text/Bar/Text + bar), `Position` (Left/Right/Top/Bottom), `Length`, `Width`,
  `Offset` (0–1000% от бокса), как у `Health`; цвет по типу щита: зелёный — стандартный
  (ёмкость 40), синий — средний (70), фиолетовый — большой (90). Если health-бар и щит
  находятся на одной стороне, задайте разные `Offset`, чтобы полосы не перекрывались.
- Любой ползунок в меню поддерживает ручной ввод: зажмите `Ctrl` и кликните по нему —
  появится поле ввода, введите число и нажмите `Enter` (значение ограничивается
  диапазоном ползунка). Классы ботов сопоставляются
  по таблице `ArcNames.h` (Hornet, Firefly, Laser Rocketeer, Bastion, Matriarch,
  Turbine (`C_Monolith_C`) и т.д.); любой незнакомый класс с префиксом `C_` всё равно
  показывается как ARC-бот под своим коротким именем класса, а каждый новый класс один раз
  логируется строкой `ARC class seen`. Мёртвые боты
  (`APioneerConstructablePawn::bIsDestroyed` `+0x1240` = 1, проверено live на
  Wasp/Hornet/RollBot) рисуются как живые, но под названием добавляется строка `[corpse]`,
  и для них используется цвет `Dead color` (`DeadBotColorR/G/B`). Отладка классов находится в
  `Loot -> Main -> Class display (debug)`: `ShowClasses` (сырое имя
  UClass у бота в строке ESP), `All actor classes (debug)` и ползунок `Class distance`
  (10–500 м) подписывают остальных читаемых акторов. У лежащих предметов
  (`BP_PickupBase_C`) читается `ItemDataAsset` (`actor+0x4E8`) и показывается читаемое имя
  из имени ассета (`DA_Item_Salvage_OldBook` → `Old Book`, `DA_Item_LightAmmo` →
  `Light Ammo`), а не общий класс; каждый новый ассет один раз логируется строкой
  `ARC pickup item`. Там же таблица «класс — дистанция»:
  левый клик по строке рисует линию от центра экрана до объекта и подсвечивает его имя
  жёлтым (повторный клик или `Clear selection` снимает выбор). Дальность ботов
  регулируется отдельным ползунком `Bot max distance` (10–2000 м) в
  `Overlay Settings -> Arc`, не зависящим от общей `Max distance` игроков.
  Акторы читаются из `PersistentLevel` (`UWorld::LevelCollections -> PersistentLevel ->
  ULevel::Actors`); имена классов кэшируются по указателю UClass, а FName-записи
  декодируются без проверки выравнивания (они упакованы и не обязательно 8-байтные).
- Шрифт `assets/font.ttf` (копия `stalzone/BasePanel/build/font.ttf`) устанавливается в
  `build` правилом CMake и используется меню и оверлеем.

## MAKCU: выбор COM-порта и бинд кнопок

- `AimBot -> MAKCU`: список COM-портов строится через `base::list_com_ports()`
  (HKLM\HARDWARE\DEVICEMAP\SERIALCOMM, сортировка по номеру) и обновляется каждые 2 с;
  выпадающий список `COM port`, кнопка `Refresh ports`, счётчик `N port(s) detected`,
  выбор `Baud rate` / `Movement command`, `Connect` / `Disconnect`, статус и число
  отправленных команд. `Auto-connect` перебирает выбранный порт и остальные, принимает
  только порт, ответивший на `km.version()` идентификатором MAKCU, отклонённые порты
  пропускаются до смены списка/настроек; ручной `Disconnect` приостанавливает авто-коннект.
- Бинд кнопок как в stalzone: `draw_key_capture` / `poll_key_capture` читают нажатие
  любой кнопки/клавиши (VK 1..255) через DMA-снимок клавиатуры по rising edge. Кнопка
  `Activation key` есть в `AimBot -> General` (клавиша удержания аима) и в
  `Overlay -> Battle Mode` (клавиша Battle Mode). Повторный клик по кнопке отменяет
  захват.

## Overlay / Loot (вид как в stalzone)

- `Overlay` имеет подвкладки `Players` («Игроки»), `Arc`, `Radar`, `Battle Mode`. `Players`:
  настройки игроков (`Overlay`, `Names`, `Skeletons`, `Boxes`, `Health & shields`,
  `Distance`, `Lines`, `Dead entities`) в 2 колонки; `Arc`: `ARC bots`; `Radar`: группа
  `Mini radar`; `Battle Mode`: боевой режим.
  `Overlay HUD` находится в `General` (между `Display` и `DMA connection`).
- `Loot` (вкладка `Loot`): вверху общий поиск `Item search` по всем предметам (совпадение без
  учёта регистра по `show_name`, `object_name`, категории и подкатегории; строка результата
  показывает `категория / подкатегория`, тумблер меняет `is_draw` и сохраняет `custom_items.json`;
  показывается до 250 строк). Подвкладки категорий — обычная горизонтальная полоса
  (`PanelUi::SubTabs`); содержимое вкладки категории (группы подкатегорий с `Draw distance`,
  `Draw color` и списком предметов) выводится в 2 колонки через `BeginRow(2)`.
- `Loot → Main`: `Enabled` и раскладка из `custom_items.json` рядом с EXE (установлен из
  `assets/custom_items.json`), собственная схема `arc_panel_loot_layout`: `groups ->
  categories -> entries`. Подвкладки: `Main` (редактор) + по подвкладке на каждую группу
  (`Containers`, `Loot Items`, `World Objects` и созданные пользователем).
  `Main`: `Category` (`Category Button Width` 60–400 px, `Category Name`, `add`/`del`),
  `Sub Category` (`Category List`, `Sub Category Name`, `add`/`del`), `Add ESP Item`
  (`Category List`, `SubCategoryList`, `ObjectClassName`, `DrawNameInGame`, `Match Type`
  `Full`/`Contains`, `add`/`save`, `CurrentItemList`, `del`). Изменения сразу сохраняются в
  `custom_items.json` и применяются к Loot ESP без перезапуска; удаление категории/
  подкатегории удаляет вложенные элементы. В подвкладках групп для каждой категории —
  `Draw distance` (10–2000 м), `Draw color` и тумблеры элементов.
  Мэппинг: `target=class` — по имени UClass (точное или подстрока; допускается отсутствие
  суффикса `_C`), `target=item` — по имени `ItemDataAsset`/`display` предмета на полу
  (`BP_PickupBase_C`), с алиасами (`DA_Item_Salvage_OldBook` → `Torn Book`). Для
  включённых элементов в мире рисуется цветная точка-маркер и подпись
  `label  <дистанция>` цветом категории.
- На `Overlay -> Players`: `Overlay` (Enabled, Show local player, Check visibility, Max distance);
  `Names` (Enabled, Invisible color, Visible color, Size, Offset);
  `Skeletons` (Enabled, Invisible color, Visible color, Width 1–2 px);
  `Boxes` (Enabled, Invisible color, Visible color, Style Square/Container, Thickness (1–5 px); минимальный размер бокса 6x9 px, пропорциональное масштабирование углов);
  `Health & shields` (в одном окне раздельно: Health/Shield enabled, mode Text/Bar/Text + bar,
  position Left/Right/Top/Bottom, length/width/offset 0–1000%);
  `Distance` (Enabled, Invisible color, Visible color, Color by distance);
  `Lines (snaplines)` (Enabled, Invisible color, Visible color, Color by distance,
  Origin Bottom/Center/Top); `Dead entities` (Show dead players, Dead player color,
  Show boxes/skeletons/names/state tag/distance — имя и тег раздельно). В `Names` также `Knocked color`
  (скелет и ник нокнутого) и `Show [knocked] tag`; отдельной группы `Player states` нет.
  `Ctrl+click` по любому ползунку — ручной ввод значения.
- На `Overlay -> Arc`: `ARC bots` — Enabled, Show dead, Show `[corpse]` tag, Bot max distance,
  Color, Dead color; квадраты (боксы) для ботов не рисуются.
- `Overlay -> Battle Mode`: Enabled, Activation key (захват через DMA), Activation mode Hold/Toggle,
  и переключатели `Hide boxes / skeletons / names / distance / health / shields / snaplines /
  ARC bots / dead ARC bots / dead players / local player / loot` — пока режим активен,
  отмеченные элементы скрываются.

## Loot status

- Opened containers (storage group in custom_items.json; container family with marker +0xC08 == 1: SocketContainer/SalvageContainer/BuriedDetectableItem) get the [opened] suffix. Opened state is the double LastOpenedTime at +0xC00: -1.0 closed, positive match/server time opened.

## Мини-радар (Overlay → Radar)

- Настройки: группа `Mini radar` во вкладке `Overlay → Radar` — `Enabled` (по умолчанию включён),
  `Range rings`, `Show bots` (по умолчанию выкл.), `Show dead bots` (по умолчанию вкл.),
  `Show player names`, `Show dead player names`, `Show bot names` (раздельно для живых/нокнутых
  игроков, мёртвых игроков и ботов), `Range` 10–500 м, `Size` 80–360 px, `Position X/Y`
  (пиксели экрана; по умолчанию 16/64 px, чтобы не перекрывать HUD), цвета точек и имён:
  `Visible color` (игрок видим), `Invisible color` (игрок невидим или `Check visibility`
  выключен), `Dead player color` (мёртвый игрок — точка с кольцом), `Knocked color` (нокнутый
  игрок), `Bot color` (боты ARC), `Dead bot color` (мёртвые боты ARC — точка с кольцом).
- Отрисовка на оверлее: круговой радар в мировых координатах, всегда вращается по камере
  (`camera_forward` / `camera_right`); центр — локальный игрок (ноги локальной сущности).
  На радаре раздельно отображаются: живые игроки — по видимости (`Visible color` /
  `Invisible color`, как в ESP), нокнутые — `Knocked color`, мёртвые игроки — `Dead player
  color` с кольцом, боты ARC — `Bot color` (при `Show bots`), мёртвые боты — `Dead bot color`
  с кольцом (при `Show bots` и `Show dead bots`). Имена окрашиваются цветом категории и
  включаются отдельно: `Show player names`, `Show dead player names`, `Show bot names`.
  Радиус соответствует `Range` (100 см = 1 м); позиция ограничивается дисплеем с отступом
  16 px; в левом верхнем углу — подпись дальности.
- Сохранение: `[RADAR] Enabled/Rings/ShowBots/ShowDeadBots/ShowPlayerNames/ShowDeadPlayerNames/
  ShowBotNames/Range/Size/PosX/PosY` и цвета `VisibleColorR/G/B`, `InvisibleColorR/G/B`,
  `KnockedColorR/G/B`, `DeadColorR/G/B`, `BotColorR/G/B`, `DeadBotColorR/G/B` в `panel.ini`.
  Старый `ShowNames` используется только как начальное значение для трёх новых `Show*Names`.
- Карты и полноэкранная калибровка удалены; верхней вкладки `Radar` нет.

## Локализация (EN / RU)

- Все статические строки интерфейса, подсказки, кнопки, статусы DMA/MAKCU/ввода и подсказки мини-радара переведены в таблице `kTranslations` (`src/menu_window.cpp`); переключатель `EN / RU` в верхней панели применяет перевод сразу.
- Названия предметов лута и контейнеров/категорий переводятся при отображении через `src/arc/loot_names.cpp` (`loot_localized`): 393 метки предметов + 17 названий групп/категорий (Контейнеры, Предметы лута, Объекты мира, Обычные/Редкие контейнеры, Ящики ARC, тиры, Чертежи, Растения и фрукты, Оружие, Взрывчатка, Полезные объекты, Эвакуация). Сам `custom_items.json` не изменяется; пользовательские категории без перевода показываются как есть.
- Перевод применяется в редакторе Loot (вкладки, группы, списки, тумблеры), в результатах `Item search` (поиск понимает и английские, и русские названия), в `Loot ESP` на оверлее (`EspOptions::russian`) и в подписях мини-радара (единица дальности `м`).
- Статус открытого контейнера в `Loot ESP` переводится: `[opened]` → `[открыт]` при русском языке (подсказки в UI тоже используют `[открыт]`). Кнопки редактора — `Add / Remove / Save` (`Добавить / Удалить / Сохранить`).
- Имена ботов ARC отображаются в ESP и на мини-радаре в официальной русской локализации через `LocalizedArcBotName` (`src/arc/ArcNames.h`, сверено с ARC Tracker RU и ARC Scrappy RU): `Wasp → Оса`, `Hornet → Шершень`, `Firefly → Светлячок`, `Fireball → Огнешар`, `Pop → Взрывобот`, `Bombardier → Бомбардир`, `Rocketeer → Ракетчик`, `Vaporizer / Laser Rocketeer → Испепелитель`, `Tick → Клещ`, `Turret → Турель`, `Bastion → Бастион`, `Leaper → Прыгун`, `Spotter → Наводчик`, `Snitch → Стукач`, `Shredder → Измельчитель`, `The Queen / Queen → Королева`, `Sentinel → Часовой`, `Matriarch → Матриарх`, `Comet / Rollbot Boom → Комета`, `Surveyor / ARC Surveyor → Наблюдатель`, `Turbine / ARC Turbine → Турбина`, `Bully → Задира`, `Hydra → Гидра`, `Skulker → Проныра`, `Assessor / ARC Assessor → Оценщик`; в английском режиме остаются официальные английские имена (`Laser Rocketeer` заменён на `Vaporizer`, `Rollbot Boom` — на `Comet`), классификация по-прежнему по actor FName.

## Fuser mode

- Бывший Focus mode: переименован в Fuser mode в меню, подсказках и подписи бинда;
  внутренний ключ `[Display] FocusMode` в panel.ini сохранён для совместимости.
- Toggle in General -> Display next to monitor/refresh-rate settings; saved as [Display] FocusMode in panel.ini.
- Global hotkey: General -> Keybinds -> Fuser mode (`[Hotkeys] FuserModeKey`, по умолчанию None); переключает режим на лету.
- When enabled the overlay clears to opaque black behind ESP and moves from topmost to the bottom of the normal Z-order (above the desktop, below every normal application window), while the taskbar windows (`Shell_TrayWnd` / `Shell_SecondaryTrayWnd`) are hidden. Only the desktop and taskbar are hidden: open applications and the BasePanel menu stay visible above the black background. Input stays click-through.
- Taskbar visibility is restored and the overlay returns to topmost when Fuser mode is disabled or the panel exits. Restore enumerates all current `Shell_TrayWnd` / `Shell_SecondaryTrayWnd` windows and shows them via `ShowWindowAsync(SW_SHOWNOACTIVATE)`, even if the taskbar was already hidden before startup or Explorer restarted while Fuser mode was active; it also runs on `WM_CLOSE` of the overlay, `WM_QUIT`, `WM_QUERYENDSESSION` and `WM_ENDSESSION`. This fixes the taskbar staying hidden after closing the panel.

## Кривые сглаживания аима (ABCurves)

- Перенесено из `other/VeoxRobRun-master` (`VeoxDMA/Input/ABCurves` + `tools/abcurves_continuous.bin`):
  `src/ABCurves/ABCurvesPlanner.*` (Continuous Planner B2-23), `ABCurvesRenderer.*` (1 kHz fixed-point GRU
  packet renderer), `ABCurvesRendererData.*`, C-часть `c/include` + `c/src`, лицензия MIT в
  `src/ABCurves/LICENSE.txt` (устанавливается как `licenses/ABCurves.txt`).
- В `AimBot -> General` добавлен выбор `Smoothing curve`: `EMA` (прежнее поведение), `Linear`,
  `Bezier`, `ABCurves`. Для EMA работают `Speed` и `Smoothness`; для кривых — `Curve speed`
  (0.25–3.0), `Smoothness` как время отклика, `Bezier bend` для Bezier и `ABCurves scale`
  (0.25–4.0) для ABCurves.
- `ABCurves packet renderer` включает 1 kHz GRU-рендерер целочисленных отчётов (лимит ±127;
  применяется к MAKCU-выводу). Без рендерера дробный остаток шага накапливается в
  `AimCurveState::residual_x/y`.
- Веса `assets/abcurves_continuous.bin` копируются рядом с `ArcDMA.exe` при конфигурации и
  установке; если файл отсутствует, режим ABCurves автоматически откатывается на Bezier
  (в UI показывается предупреждение).
- Тест `tests/aim_curves_tests.cpp` проверяет загрузку модели, совпадение EMA с прежним
  `compute_aim_move`, движение к цели для Linear / Bezier / ABCurves (включая откат и сброс при
  смене цели) и лимит отчётов packet renderer; в `CTest` это тест `aim_curves`.

