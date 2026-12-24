// C++20, Windows x64, BasePanel: menu host window and the redesigned ImGui UI toolkit.
#include <filesystem>
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "menu_window.h"
#include <windowsx.h>
#include <dwmapi.h>
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include "imgui_internal.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

namespace {
constexpr wchar_t ClassName[] = L"BasePanelMenuWindow";
constexpr int MinWidth = 940, MinHeight = 620;
constexpr int kTabCount = PanelUi::TabCount;
constexpr const char* kTopTabLabels[kTabCount] = {"General", "Overlay", "AimBot", "Loot"};
constexpr float kTopBarHeight = 40.f;
constexpr float kFooterHeight = 30.f;
constexpr float kTopTabFontSize = 14.f;
constexpr float kTopTabPadX = 12.f;
constexpr ImU32 kAccent = IM_COL32(31, 122, 232, 255);
constexpr ImU32 kAccentBright = IM_COL32(72, 158, 255, 255);
constexpr ImU32 kTextColor = IM_COL32(230, 233, 240, 255);
constexpr ImU32 kMutedColor = IM_COL32(136, 142, 156, 255);
inline ImVec4 Rgb(int r, int g, int b, int a = 255) {
    return ImVec4(static_cast<float>(r) / 255.f, static_cast<float>(g) / 255.f,
        static_cast<float>(b) / 255.f, static_cast<float>(a) / 255.f);
}
constexpr ImU32 Col(int r, int g, int b, int a = 255) {
    return IM_COL32(r, g, b, a);
}

int ReadIniIntFallback(const std::wstring& path, const wchar_t* key, int fallback) {
    wchar_t text[64]{};
    const auto def = std::to_wstring(fallback);
    GetPrivateProfileStringW(L"Menu", key, def.c_str(), text, 64, path.c_str());
    wchar_t* end{};
    const auto value = wcstol(text, &end, 10);
    return end != text && *end == 0 ? static_cast<int>(value) : fallback;
}
struct GroupState {
    std::string title;
    bool open;
};
struct ChipFlow {
    ImGuiWindow* window{};
    int frame{-1};
};
struct UiState {
    std::wstring settingsPath;
    int language{}; // 0 = English, 1 = Russian
    bool pathSet{};
    bool shellOpen{};
    int activeTab{}; // top-bar tab: 0 General, 1 Overlay, 2 AimBot, 3 Loot
    int subTabs[kTabCount]{}; // inner sub-tab saved per top-level tab
    bool resetScroll{true};
    std::string statusText;
    ImU32 statusColor{};
    std::string menuKeyLabel{"Insert"};
    std::string exitKeyLabel{"End"};
    ImVec2 pageMin{}, pageMax{};
    ImVec2 bodyMin{}, bodyMax{};
    std::vector<GroupState> groups;
    int rowCounter{};
    unsigned char rowOpen[8]{}; // stack of nested BeginRow tables (1 = active)
    int rowDepth{};
    ChipFlow chipFlow;
    HWND titleWindow{};
};
UiState g;
void ApplyWindowTitle() {
    if (!g.titleWindow) return;
    SetWindowTextW(g.titleWindow, g.language == 1
        ? L"Free DMA Arc Raiders | от Rezo"
        : L"Free DMA Arc Raiders | by Rezo");
}


// English source string -> Russian translation. Widget labels, group/tab titles,
// hints and combo items are looked up here every frame so switching language
// relabels the whole interface immediately without changing ImGui IDs.
struct Translation { const char* en; const char* ru; };
constexpr Translation kTranslations[]{
    {"General", "Основные"},
    {"Overlay", "Оверлей"},
    {"Aimbot", "Аимбот"},
    {"AimBot", "АимБот"},
    {"Input", "Ввод"},
    {"Keybinds", "Бинды"},
    {"Menu Key", "Клавиша меню"},
    {"Exit Key", "Клавиша выхода"},
    {"Reconnect", "Реконнект"},
    {"Fuser mode", "Fuser-режим"},
    {"press a key...", "нажмите клавишу..."},
    {"Global hotkeys work system-wide, even when the game is focused. Click a bind and press the desired key; right-click a bind to clear it.",
     "Глобальные горячие клавиши работают в системе, даже когда игра в фокусе. Кликните по бинду и нажмите нужную клавишу; правый клик очищает бинд."},
{"Click the bind and press the desired keyboard key; right-click the bind to clear it.", "Кликните по бинду и нажмите нужную клавишу клавиатуры; правый клик по бинду очищает его."},
    {"Overlay HUD shows Free DMA Arc Raiders status in the corner. Settings are stored in panel.ini.", "HUD оверлея показывает статус Free DMA Arc Raiders в углу. Настройки хранятся в panel.ini."},
    {"Item search", "Поиск предметов"},
    {"Search", "Поиск"},
    {"Search all loot items by name, class, category or subcategory. Results show the category / subcategory path; click a row to toggle the item on or off.", "Поиск по всем предметам лута: имя, класс, категория или подкатегория. В результатах указан путь категория / подкатегория; клик по строке включает или выключает предмет."},
    {"No items matched the search.", "По запросу ничего не найдено."},
    {"Showing first %zu of %zu items.", "Показано первых %zu из %zu предметов."},    {"Waiting for Game...", "Ожидание игры..."},
    {"In Game", "В игре"},
    {"Connected...", "Подключение..."},
    {"Saved", "Сохранено"},
    {"Save failed", "Ошибка сохранения"},
    {"Click to type a value", "Кликните, чтобы ввести значение"},
    {"Switch language (English/Russian)", "Сменить язык (English/Русский)"},

    {"DMA input", "Ввод DMA"},
    {"Watched key", "Отслеживаемая клавиша"},
    {"State", "Состояние"},
    {"DOWN", "НАЖАТА"},
    {"UP", "ОТПУЩЕНА"},
    {"UP  ", "ОТПУЩЕНА"},
    {"NO DATA", "НЕТ ДАННЫХ"},
    {"Snapshot", "Снимок"},
    {"Age", "Возраст"},
    {"Status", "Статус"},
    {"fresh", "свежий"},
    {"stale", "устаревший"},
    {"invalid", "невалидный"},
    {"initializing...", "инициализация..."},
    {"DMA disconnected", "DMA отключён"},
    {"Aim hold key", "Клавиша удержания аима"},
    {"The input worker polls the target async key-state bitmap through DMA at about 125 Hz. New modules read the same snapshot via DmaClient::Input().KeyDown(vk).",
     "Воркер ввода опрашивает асинхронную битмапу клавиш цели через DMA примерно на 125 Гц. Новые модули читают тот же снимок через DmaClient::Input().KeyDown(vk)."},
    {"Common keys", "Основные клавиши"},
    {"Connect to a target process in General -> DMA connection.", "Подключитесь к целевому процессу в разделе «Основные -> Подключение DMA»."},
    {"Pressed keys", "Нажатые клавиши"},
    {"Held (bitmap)", "Удерживается (битмапа)"},
    {"The DMA bitmap covers virtual keys 0x01..0xFF: mouse buttons, keyboard keys and modifiers.",
     "Битмапа DMA покрывает виртуальные клавиши 0x01..0xFF: кнопки мыши, клавиатуру и модификаторы."},
    {"No key-state snapshot yet.", "Снимок состояния клавиш ещё не получен."},

    {"Overlay & diagnostics", "Оверлей и диагностика"},
    {"Render", "Рендер"},
    {"Monitor", "Монитор"},
    {"DMA", "DMA"},
    {"Entities", "Сущности"},
    {"Sampler", "Сэмплер"},
    {"Game module", "Игровой модуль"},
    {"Window position and size are saved automatically in panel.ini, including monitors to the left of the primary display.",
     "Позиция и размер окна сохраняются автоматически в panel.ini, включая мониторы левее основного."},
    {"DMA diagnostics", "Диагностика DMA"},
    {"Reads: %llu   physical: %llu   shared: %llu", "Чтения: %llu   физические: %llu   общие: %llu"},
    {"Batch requests: %llu   physical: %llu", "Пакетные запросы: %llu   физические: %llu"},
    {"Module", "Модуль"},
    {"Resolve module base", "Найти базу модуля"},
    {"Module base: %s (0x%llX)", "База модуля: %s (0x%llX)"},
    {"found", "найдена"},
    {"not found", "не найдена"},
    {"Module base: not queried", "База модуля: запрос не выполнялся"},
    {"Logs: basepanel.log, basepanel-crash.log", "Логи: basepanel.log, basepanel-crash.log"},
    {"ARC Raiders target", "Цель ARC Raiders"},
    {"Camera position", "Позиция камеры"},
    {"ARC module reads PioneerGame.exe through DMA: UWorld, players, health, skeletons and ARC bots. Candidate RVAs/offsets are listed in docs/arc-raiders.md.",
     "Модуль ARC читает PioneerGame.exe через DMA: UWorld, игроков, здоровье, скелеты и ботов ARC. Кандидаты RVA/смещений перечислены в docs/arc-raiders.md."},
    {"Class display (debug)", "Отображение классов (отладка)"},
    {"Show class names (debug)", "Показывать имена классов (отладка)"},
    {"All actor classes (debug)", "Все классы акторов (отладка)"},
    {"Class distance", "Дистанция классов"},
    {"Lists classified bots and actors with a world position within Class distance. Left-click a row to draw a line from the screen center to that object and highlight its name; click it again or Clear selection to remove. World classes (below) lists every resolved actor class in the current world, including non-spatial system actors.",
     "Показывает классифицированных ботов и акторов с мировой позицией в пределах дистанции классов. Левый клик по строке рисует линию от центра экрана к объекту и подсвечивает его имя; повторный клик или «Снять выделение» убирает выбор. «Классы мира» (ниже) перечисляют все распознанные классы акторов в текущем мире, включая не-пространственные системные акторы."},
    {"Rows", "Строки"},
    {"No classified bots or readable actors in range.", "В радиусе нет классифицированных ботов или читаемых акторов."},
    {"Copied: %s", "Скопировано: %s"},
    {"Clear selection", "Снять выделение"},
    {"World classes", "Классы мира"},
    {"%-44s x%u (%u in range)", "%-44s x%u (%u в радиусе)"},

    {"Players", "Игроки"},
    {"Elements", "Элементы"},
    {"Colors", "Цвета"},
    {"MAKCU", "MAKCU"},
    {"General Settings", "Основные настройки"},
    {"Display", "Дисплей"},
    {"Display refresh rate", "Частота обновления экрана"},
    {"FPS limit", "Лимит FPS"},
    {"Refresh rate", "Частота обновления"},
    {"Fuser mode (black background)", "Fuser-режим (чёрный фон)"},
    {"Fuser mode fills the selected monitor with an opaque black background behind ESP: the desktop and taskbar are hidden, while open applications and the panel menu stay above it. Input stays click-through. FPS limit paces the overlay render loop (30-300). Refresh rate sets the ESP sampler update rate (30-300 Hz). Display refresh rate is applied to the selected Windows monitor.",
     "Fuser-режим заливает выбранный монитор чёрным фоном позади ESP: рабочий стол и панель задач скрываются, открытые программы и меню панели остаются поверх. Ввод остаётся сквозным. Лимит FPS задаёт частоту рендера оверлея (30-300). Частота обновления задаёт частоту сэмплера ESP (30-300 Гц). Частота обновления экрана применяется к выбранному монитору Windows."},
    {"Overlay %ld x %ld at %u Hz  |  render %.0f Hz  |  %s", "Оверлей %ld x %ld при %u Гц  |  рендер %.0f Гц  |  %s"},
    {"DMA connected", "DMA подключён"},
    {"DMA offline", "DMA отключён"},
    {"Overlay HUD", "HUD оверлея"},
    {"A global hotkey is unavailable (already in use or duplicate).", "Глобальная горячая клавиша недоступна (уже занята или дублируется)."},
    {"Menu Key toggles the menu, Exit Key exits the panel. Settings are stored in panel.ini.", "Клавиша меню открывает/скрывает меню, клавиша выхода завершает работу панели. Настройки хранятся в panel.ini."},
    {"DMA connection", "Подключение DMA"},
    {"Process", "Процесс"},
    {"Connect", "Подключить"},
    {"Disconnect", "Отключить"},
    {"Status: %s", "Статус: %s"},
    {"PID %u   base 0x%llX   module size 0x%llX", "PID %u   база 0x%llX   размер модуля 0x%llX"},
    {"Auto connect at start", "Автоподключение при старте"},
    {"Connect loads dma_backend.dll from the executable folder; the process name is stored in [DMA] Process inside panel.ini. This ARC module always targets PioneerGame.exe; stale process names are corrected automatically.",
     "Подключение загружает dma_backend.dll из папки с EXE; имя процесса хранится в [DMA] Process в panel.ini. Этот модуль ARC всегда нацелен на PioneerGame.exe; устаревшее имя процесса исправляется автоматически."},
    {"connected", "подключено"},
    {"offline", "офлайн"},
    {"valid", "валиден"},
    {"unavailable", "недоступен"},

    {"Arc", "Arc"},
    {"Loot", "Лут"},
    {"Battle Mode", "Боевой режим"},
    {"Square", "Квадрат"},
    {"Container", "Уголки"},
    {"Text", "Текст"},
    {"Bar", "Полоса"},
    {"Text + bar", "Текст + полоса"},
    {"Left", "Слева"},
    {"Right", "Справа"},
    {"Top", "Сверху"},
    {"Bottom", "Снизу"},
    {"Center", "Центр"},
    {"Hold", "Удержание"},
    {"Toggle", "Переключатель"},
    {"Overlay Settings", "Настройки оверлея"},
    {"Enabled", "Включено"},
    {"Show local player", "Показывать локального игрока"},
    {"Check visibility", "Проверять видимость"},
    {"Max distance", "Макс. дистанция"},
    {"Master switch and player visibility check. When Check visibility is off, alive and knocked players use the Invisible colors for box, distance and snaplines; knocked players' skeleton and nickname always use Knocked color. Max distance limits players; ARC bots use their own range.",
     "Главный переключатель и проверка видимости игроков. Если проверка видимости выключена, живые и нокнутые игроки используют невидимые цвета для бокса, дистанции и линий; у нокнутых скелет и ник всегда цвета «Цвет нокнутого». Макс. дистанция ограничивает игроков; у ботов ARC своя дальность."},
    {"Names", "Имена"},
    {"Invisible color", "Невидимый цвет"},
    {"Visible color", "Видимый цвет"},
    {"Size", "Размер"},
    {"Offset", "Смещение"},
    {"Knocked color", "Цвет нокнутого"},
    {"Show [knocked] tag", "Показывать тег [knocked]"},
    {"Name colors for alive and knocked players follow visibility, except knocked players: their nickname is drawn in Knocked color. Offset is the gap between the name row and the entity box. Show [knocked] tag adds the knocked label under the name.",
     "Цвета имён живых и нокнутых игроков зависят от видимости, кроме нокнутых: их ник рисуется цветом «Цвет нокнутого». Смещение — зазор между строкой имени и боксом сущности. «Показывать тег [knocked]» добавляет метку нокнутого под именем."},
    {"Skeletons", "Скелеты"},
    {"Width", "Толщина"},
    {"Skeleton colors for alive and knocked players follow visibility, except knocked players: their skeleton is drawn in Knocked color.", "Цвета скелетов живых и нокнутых игроков зависят от видимости, кроме нокнутых: их скелет рисуется цветом «Цвет нокнутого»."},
    {"Boxes", "Боксы"},
    {"Style", "Стиль"},
    {"Thickness", "Толщина"},
    {"Square draws a full rectangular box; Container draws framing corner brackets. Minimum box size is 6x7 px; the box encloses the skeleton with a small margin and corners/borders scale proportionally at distance. Box colors for alive and knocked players follow visibility; ARC bots draw no boxes.",
     "Square рисует полный прямоугольный бокс; Container рисует угловые скобки. Минимальный размер бокса 6x7 px; бокс охватывает скелет с небольшим отступом, углы/стороны пропорционально масштабируются на дистанции. Цвета боксов живых и нокнутых игроков зависят от видимости; ботам ARC боксы не рисуются."},
    {"Health & shields", "Здоровье и щиты"},
    {"Health enabled", "Здоровье включено"},
    {"Health mode", "Режим здоровья"},
    {"Health position", "Позиция здоровья"},
    {"Health length", "Длина здоровья"},
    {"Health width", "Ширина здоровья"},
    {"Shield enabled", "Щит включён"},
    {"Shield mode", "Режим щита"},
    {"Shield position", "Позиция щита"},
    {"Shield length", "Длина щита"},
    {"Shield width", "Ширина щита"},
    {"Bars sit next to the entity box with a proportional gap (16% of box width/height, min 1 px). On the same side health stays closer to the box and shield is stacked outside it with a gap; the name row keeps clear of top bars. Mode: Text, Bar, Text + bar. Length 0 = automatic (box size). Ctrl+click a slider to type a value.",
     "Полосы расположены рядом с боксом с пропорциональным зазором (16% ширины/высоты бокса, минимум 1 px). На одной стороне здоровье ближе к боксу, а щит вынесен наружу с зазором; строка имени не пересекает верхние полосы. Режим: Текст, Полоса, Текст + полоса. Длина 0 = автоматически (по размеру бокса). Ctrl+клик по ползунку — ручной ввод значения."},
    {"Distance", "Дистанция"},
    {"Color by distance", "Цвет по дистанции"},
    {"Distance colors for alive and knocked players follow visibility; Color by distance overrides them with the red-to-green gradient.",
     "Цвета дистанции живых и нокнутых игроков зависят от видимости; «Цвет по дистанции» перекрывает их градиентом от красного к зелёному."},
    {"Lines (snaplines)", "Линии (снаплайны)"},
    {"Origin", "Начало"},
    {"Snaplines start at the bottom, screen center or top. Line colors for alive and knocked players follow visibility unless Color by distance is on.",
     "Снаплайны начинаются снизу, от центра экрана или сверху. Цвета линий живых и нокнутых игроков зависят от видимости, если не включён «Цвет по дистанции»."},
    {"Dead entities", "Мёртвые сущности"},
    {"Show dead players", "Показывать мёртвых игроков"},
    {"Dead player color", "Цвет мёртвого игрока"},
    {"Show boxes", "Показывать боксы"},
    {"Show skeletons", "Показывать скелеты"},
    {"Show names", "Показывать имена"},
    {"Show state tag", "Показывать тег состояния"},
    {"Show distance", "Показывать дистанцию"},
    {"Show dead players toggles dead players; Dead player color applies to them. Show boxes, skeletons, names/classes, state tag and distance control dead players only. Dead ARC bots use Arc -> Show dead, Show [corpse] tag, Dead color, plus the global Names/Distance toggles. HP is always hidden for dead entities.",
     "«Показывать мёртвых игроков» включает мёртвых игроков; «Цвет мёртвого игрока» применяется к ним. «Показывать боксы», «скелеты», «имена/классы», «тег состояния» и «дистанцию» управляют только мёртвыми игроками. Мёртвые боты ARC используют Arc -> «Показывать мёртвых», «Показывать тег [corpse]», «Цвет мёртвых» и глобальные «Показывать имена»/«Показывать дистанцию». HP у мёртвых сущностей всегда скрыт."},
    {"ARC bots", "Боты ARC"},
    {"Show dead", "Показывать мёртвых"},
    {"Show [corpse] tag", "Показывать тег [corpse]"},
    {"Bot max distance", "Макс. дистанция ботов"},
    {"Color", "Цвет"},
    {"Dead color", "Цвет мёртвых"},
    {"Shows all ARC enemy actors (C_* classes) with name and distance; bots draw no boxes. Dead bots use Dead color; Show dead and Show [corpse] tag control them independently from dead players; names/distance follow the global Names/Distance toggles. Bot max distance is separate from the player range. Class debug controls are in Loot -> Main.",
     "Показывает всех врагов ARC (классы C_*) с именем и дистанцией; ботам боксы не рисуются. Мёртвые боты используют «Цвет мёртвых»; «Показывать мёртвых» и «Показывать тег [corpse]» управляют ими независимо от мёртвых игроков; имена и дистанция следуют глобальным «Показывать имена»/«Показывать дистанцию». Макс. дистанция ботов не зависит от дальности игроков. Отладка классов — во вкладке Лут -> Главная."},
    {"Activation key", "Клавиша активации"},
    {"Activation key (players)", "Клавиша активации (игроки)"},
    {"Activation key (ARC bots)", "Клавиша активации (ARC-боты)"},
    {"Activation mode", "Режим активации"},
    {"Hide opened containers", "Скрывать открытые контейнеры"},
    {"Loot ESP reads custom_items.json (own schema arc_panel_loot_layout). Main tab creates and edits categories, sub categories and ESP items; category tabs edit draw distance, draw color and item visibility. Changes are saved to custom_items.json automatically. Activation key: Hold shows loot while the key is held; Toggle switches loot on/off on each press; None means loot follows Enabled only. Hide opened containers skips containers marked [opened].",
     "Loot ESP читает custom_items.json (схема arc_panel_loot_layout). Вкладка Главная создаёт и редактирует категории, подкатегории и элементы ESP; вкладки категорий редактируют дистанцию отрисовки, цвет и видимость элементов. Изменения сохраняются в custom_items.json автоматически. Клавиша активации: Удержание — лут виден, пока клавиша зажата; Переключатель — каждый нажим включает/выключает; None — лут следует только Enabled. «Скрывать открытые контейнеры» пропускает контейнеры с меткой [открыт]."},
    {"Main", "Главная"},
    {"Category", "Категория"},
    {"Category Button Width", "Ширина кнопки категории"},
    {"Category Name", "Имя категории"},
    {"add", "добавить"},
    {"del", "удалить"},
    {"save", "сохранить"},
    {"Category added", "Категория добавлена"},
    {"Category name is empty or already exists", "Имя категории пустое или уже существует"},
    {"Category deleted", "Категория удалена"},
    {"Type a category name or select one in Category List to delete", "Введите имя категории или выберите её в списке категорий для удаления"},
    {"Sub Category", "Подкатегория"},
    {"Category List", "Список категорий"},
    {"Add a category first.", "Сначала добавьте категорию."},
    {"Sub Category Name", "Имя подкатегории"},
    {"Sub category added", "Подкатегория добавлена"},
    {"Sub category name is empty or already exists", "Имя подкатегории пустое или уже существует"},
    {"Sub category deleted", "Подкатегория удалена"},
    {"Type a sub category name or select one in SubCategoryList to delete", "Введите имя подкатегории или выберите её в «Списке подкатегорий» для удаления"},
    {"Category List selects the parent category; Remove deletes the typed name or the selected SubCategoryList entry.",
     "«Список категорий» выбирает родительскую категорию; «Удалить» удаляет введённое имя или выбранную запись «Списка подкатегорий»."},
    {"Add Esp Item", "Добавить элемент ESP"},
    {"Add a sub category first.", "Сначала добавьте подкатегорию."},
    {"Full", "Полное"},
    {"Contains", "Содержит"},
    {"Match Type", "Тип совпадения"},
    {"ESP item added", "Элемент ESP добавлен"},
    {"Fill ObjectClassName and select a category/subcategory", "Заполните «Класс объекта» и выберите категорию/подкатегорию"},
    {"ObjectClassName is empty", "Поле «Класс объекта» пусто"},
    {"ESP item saved", "Элемент ESP сохранён"},
    {"Select an item in CurrentItemList first", "Сначала выберите элемент в «Списке элементов»"},
    {"Select Esp Item", "Выберите элемент ESP"},
    {"ESP item deleted", "Элемент ESP удалён"},
    {"Select an item in CurrentItemList to delete", "Выберите элемент в «Списке элементов» для удаления"},
    {"Draw distance", "Дистанция отрисовки"},
    {"Draw color", "Цвет отрисовки"},
    {"No mappings in this category. Add them in Main.", "В этой категории нет привязок. Добавьте их на вкладке Главная."},
    {"No categories in this group. Add them in Main.", "В этой группе нет категорий. Добавьте их на вкладке Главная."},
    {"When Battle mode is active, the checked visual elements are hidden. Hold: active while the activation button is held. Toggle: each press of the activation button switches it on/off.",
     "Когда боевой режим активен, отмеченные элементы скрываются. Удержание: активно, пока зажата клавиша активации. Переключатель: каждое нажатие включает/выключает режим."},
    {"Hide boxes", "Скрывать боксы"},
    {"Hide skeletons", "Скрывать скелеты"},
    {"Hide names / nicknames", "Скрывать имена / ники"},
    {"Hide health / shields", "Скрывать здоровье / щиты"},
    {"Hide snaplines", "Скрывать снаплайны"},
    {"Hide ARC bots", "Скрывать ботов ARC"},
    {"Hide dead ARC bots", "Скрывать мёртвых ботов ARC"},
    {"Hide dead players", "Скрывать мёртвых игроков"},
    {"Hide local player", "Скрывать локального игрока"},
    {"Hide loot", "Скрывать лут"},

    {"Diagnostics", "Диагностика"},
    {"Hide distance", "Скрывать дистанцию"},
    {"Aimbot Settings", "Настройки аимбота"},
    {"Show FOV circle", "Показывать круг FOV"},
    {"FOV radius", "Радиус FOV"},
    {"Speed", "Скорость"},
    {"Smoothness", "Плавность"},
    {"Smoothing curve", "Кривая сглаживания"},
    {"Curve speed", "Скорость кривой"},
    {"Bezier bend", "Изгиб Безье"},
    {"ABCurves scale", "Масштаб ABCurves"},
    {"ABCurves packet renderer", "Пакетный рендерер ABCurves"},
    {"ABCurves model loaded: abcurves_continuous.bin", "Модель ABCurves загружена: abcurves_continuous.bin"},
    {"ABCurves model missing: abcurves_continuous.bin (Bezier fallback)", "Модель ABCurves не найдена: abcurves_continuous.bin (откат на Безье)"},
    {"EMA", "EMA"},
    {"Linear", "Линейная"},
    {"Bezier", "Безье"},
    {"ABCurves", "ABCurves"},
    {"Hold the activation key to aim at the target closest to the crosshair in the FOV radius. Separate activation keys control players and ARC bots; output is active only while a matching key is down, MAKCU is connected and the DMA snapshot is valid. Check visibility skips targets confirmed invisible (missing visibility data stays allowed). EMA uses Speed and Smoothness; Linear, Bezier and ABCurves use Curve speed, Smoothness as response time, and the optional packet renderer.",
     "Удерживайте клавишу активации, чтобы целиться в цель, ближайшую к прицелу в радиусе FOV. Отдельные клавиши активации управляют игроками и ARC-ботами; вывод активен только пока соответствующая клавиша зажата, MAKCU подключён и снимок DMA валиден. «Проверять видимость» пропускает цели, подтверждённые как невидимые (при отсутствии данных видимость считается неизвестной и цель разрешена). EMA использует «Скорость» и «Плавность»; «Линейная», «Безье» и ABCurves используют «Скорость кривой», «Плавность» как время отклика и опциональный пакетный рендерер."},
    {"MAKCU connection", "Подключение MAKCU"},
    {"Auto-connect", "Автоподключение"},
    {"Refresh ports", "Обновить порты"},
    {"%zu port(s) detected", "Обнаружено портов: %zu"},
    {"COM port", "COM-порт"},
    {"COM port: %s", "COM-порт: %s"},
    {"(no COM port)", "(нет COM-порта)"},
    {"Baud rate", "Скорость порта"},
    {"Movement command", "Команда движения"},
    {"Commands sent", "Команд отправлено"},
    {"MAKCU USB2 serial: 8N1, no flow control, commands end with CRLF. Auto-connect probes the selected COM port first, then other detected ports, and accepts only a port that answers km.version() with a MAKCU identity. Manual Disconnect pauses auto-connect until Auto-connect is toggled or Connect is pressed.",
     "MAKCU USB2 serial: 8N1, без управления потоком, команды заканчиваются CRLF. Автоподключение сначала пробует выбранный COM-порт, затем остальные найденные порты, и принимает только порт, ответивший на km.version() идентификатором MAKCU. Ручное «Отключить» приостанавливает автоподключение до переключения Auto-connect или нажатия Connect."},
    {"Input Settings", "Настройки ввода"},
    {"Preview", "Предпросмотр"},
    {"Reserved floating window slot for game-specific previews.", "Зарезервированный плавающий слот для игровых предпросмотров."},

    {"Left mouse button", "Левая кнопка мыши"},
    {"Right mouse button", "Правая кнопка мыши"},
    {"Middle mouse button", "Средняя кнопка мыши"},
    {"Mouse 4", "Мышь 4"},
    {"Mouse 5", "Мышь 5"},
    {"Shift", "Shift"},
    {"Ctrl", "Ctrl"},
    {"Alt", "Alt"},
    {"Space", "Пробел"},
    {"Caps Lock", "Caps Lock"},
    {"Tab", "Tab"},
    {"Enter", "Enter"},
    {"Esc", "Esc"},
    {"None", "Нет"},
    {"Backspace", "Backspace"},
    {"Pause", "Pause"},
    {"Page Up", "Page Up"},
    {"Page Down", "Page Down"},
    {"End", "End"},
    {"Home", "Home"},
    {"Left", "Слева"},
    {"Right", "Справа"},
    {"Up", "Вверх"},
    {"Down", "Вниз"},
    {"Insert", "Insert"},
    {"Delete", "Delete"},
    {"Left Windows", "Левая Windows"},
    {"Right Windows", "Правая Windows"},
    {"Menu", "Меню"},
    {"Num Lock", "Num Lock"},
    {"Scroll Lock", "Scroll Lock"},
    {"Left Shift", "Левый Shift"},
    {"Right Shift", "Правый Shift"},
    {"Left Ctrl", "Левый Ctrl"},
    {"Right Ctrl", "Правый Ctrl"},
    {"Left Alt", "Левый Alt"},
    {"Right Alt", "Правый Alt"},
    {"Disconnected", "Отключено"},
    {"Connecting...", "Подключение..."},
    {"Refresh rate unavailable", "Частота обновления недоступна"},
    {"Cannot query the current display mode", "Не удалось получить текущий режим дисплея"},
    {"Refresh rate already active", "Частота обновления уже активна"},
    {"Refresh rate set to %u Hz", "Частота обновления установлена: %u Гц"},
    {"Display rejected %u Hz (code %ld)", "Дисплей отклонил %u Гц (код %ld)"},
    {"Failed to save custom_items.json", "Не удалось сохранить custom_items.json"},
    {"Press the desired mouse button or key on the target; the key is read through DMA input. Click the box again to cancel.",
     "Нажмите нужную кнопку мыши или клавишу на цели; клавиша читается через DMA-ввод. Кликните по кнопке снова, чтобы отменить."},
    {"press a button...", "нажмите кнопку..."},
    {"Remove", "Удалить"},
    {"Add", "Добавить"},
    {"Save", "Сохранить"},
    {"SubCategoryList", "Список подкатегорий"},
    {"ObjectClassName", "Класс объекта"},
    {"DrawNameInGame", "Название в игре"},
    {"CurrentItemList", "Список элементов"},
    {"Process name is empty", "Имя процесса не задано"},
    {"Backend API mismatch", "Несовместимый API бэкенда"},
    {"Connected", "Подключено"},
    {"COM port is not selected", "COM-порт не выбран"},
    {"port open failed", "не удалось открыть порт"},
    {"Radar", "Радар"},
    {"Mini radar", "Мини-радар"},
    {"Range rings", "Кольца дальности"},
    {"Show bots", "Показывать ботов"},
    {"Show dead bots", "Показывать мёртвых ботов"},
    {"Show player names", "Показывать имена игроков"},
    {"Show dead player names", "Показывать имена мёртвых игроков"},
    {"Show bot names", "Показывать имена ботов"},
    {"Show names", "Показывать имена"},
    {"Bot color", "Цвет ботов"},
    {"Dead bot color", "Цвет мёртвых ботов"},
    {"Range", "Дальность"},
    {"Position X", "Позиция X"},
    {"Position Y", "Позиция Y"},
    {"World-space circular radar that always rotates with the camera. Center is the local player. Colors: Visible/Invisible for players, Knocked for knocked players, Dead player for dead players (ring), Bot and Dead bot for ARC bots. Show dead bots hides dead bots only; names have separate toggles for players, dead players and bots. Position X/Y are screen pixels clamped to the display; range is in meters.",
     "Круговой радар в мировых координатах, всегда повёрнут по камере. В центре — локальный игрок. Цвета: Visible/Invisible для игроков, Knocked для нокнутых, Dead player для мёртвых игроков (с кольцом), Bot и Dead bot для ARC-ботов. «Показывать мёртвых ботов» скрывает только мёртвых ботов; имена настраиваются отдельно для игроков, мёртвых игроков и ботов. Позиция X/Y — пиксели экрана с ограничением по дисплею; дальность — в метрах."},
};

int ReadIniInt(const wchar_t* section, const wchar_t* key, int fallback) {
    if (!g.pathSet) return fallback;
    wchar_t buffer[64]{};
    GetPrivateProfileStringW(section, key, L"", buffer, 64, g.settingsPath.c_str());
    if (!buffer[0]) return fallback;
    wchar_t* end{};
    const long value = wcstol(buffer, &end, 10);
    return end != buffer && *end == 0 ? static_cast<int>(value) : fallback;
}
float ReadIniFloat(const wchar_t* section, const wchar_t* key, float fallback) {
    if (!g.pathSet) return fallback;
    wchar_t buffer[64]{};
    GetPrivateProfileStringW(section, key, L"", buffer, 64, g.settingsPath.c_str());
    if (!buffer[0]) return fallback;
    wchar_t* end{};
    const float value = wcstof(buffer, &end);
    return end != buffer && *end == 0 && std::isfinite(value) ? value : fallback;
}
void WriteIni(const wchar_t* section, const wchar_t* key, const std::wstring& value) {
    if (!g.pathSet) return;
    WritePrivateProfileStringW(section, key, value.c_str(), g.settingsPath.c_str());
}
void WriteIniInt(const wchar_t* section, const wchar_t* key, int value) {
    WriteIni(section, key, std::to_wstring(value));
}
void WriteIniFloat(const wchar_t* section, const wchar_t* key, float value) {
    if (!g.pathSet) return;
    wchar_t buffer[48]{};
    std::swprintf(buffer, 48, L"%.1f", value);
    WriteIni(section, key, buffer);
}
void SaveTabState() {
    if (!g.pathSet) return;
    WriteIniInt(L"Menu", L"TabLayout", 5);
    WriteIniInt(L"Menu", L"ActiveTab", g.activeTab);
    for (int i = 0; i < kTabCount; ++i) {
        const std::wstring key = L"SubTab" + std::to_wstring(i);
        WriteIniInt(L"Menu", key.c_str(), g.subTabs[i]);
    }
}

bool& GroupOpen(const char* title, bool defaultOpen) {
    for (auto& entry : g.groups) {
        if (entry.title == title) return entry.open;
    }
    g.groups.push_back({title, defaultOpen});
    return g.groups.back().open;
}

struct RowLayout {
    ImVec2 origin;
    float width;
    float labelW;
    float fieldX;
    float fieldW;
    float height;
};
RowLayout RowLayoutFor(float height = 26.f) {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float width = std::max(60.f, ImGui::GetContentRegionAvail().x);
    float labelW = std::clamp(width * 0.42f, 96.f, 260.f);
    if (width < 300.f) labelW = std::max(70.f, width * 0.4f);
    labelW = std::min(labelW, std::max(40.f, width - 96.f));
    return {p, width, labelW, p.x + labelW + 10.f, width - labelW - 10.f, height};
}
void DrawRowLabel(const RowLayout& r, const char* label, ImU32 color = kTextColor) {
    const char* shown = PanelUi::Localize(label);
    const char* end = ImGui::FindRenderedTextEnd(shown);
    const float fontSize = ImGui::GetFontSize();
    const float y = r.origin.y + (r.height - fontSize) * 0.5f;
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::RenderTextEllipsis(ImGui::GetWindowDrawList(), {r.origin.x, y}, {r.origin.x + r.labelW, y + fontSize},
        r.origin.x + r.labelW, shown, end, nullptr);
    ImGui::PopStyleColor();
}

// Keep Dear ImGui's slider input and navigation behavior; draw the rail, knob and value text.
bool RailSlider(const char* label, ImGuiDataType type, void* value, const void* low, const void* high,
    const char* format, ImGuiSliderFlags flags) {
    auto* window = ImGui::GetCurrentWindow();
    if (window->SkipItems) return false;
    auto& context = *ImGui::GetCurrentContext();
    const RowLayout r = RowLayoutFor(26.f);
    const ImRect row(r.origin, {r.origin.x + r.width, r.origin.y + r.height});
    ImGui::PushID(label);
    const ImGuiID id = window->GetID("##rail");
    char text[96]{};
    ImGui::DataTypeFormatString(text, IM_ARRAYSIZE(text), type, value, format);
    const ImVec2 valueSize = ImGui::CalcTextSize(text);
    const float valueW = std::max(valueSize.x, 30.f);
    const float railL = r.origin.x + r.labelW + 12.f;
    const float railR = r.origin.x + r.width - valueW - 10.f;
    const ImRect rail({railL, r.origin.y + 4.f}, {std::max(railL + 36.f, railR), r.origin.y + r.height - 4.f});
    const bool inputAllowed = (flags & ImGuiSliderFlags_NoInput) == 0;
    ImGui::ItemSize(row);
    if (!ImGui::ItemAdd(row, id, &rail, inputAllowed ? ImGuiItemFlags_Inputable : 0)) {
        ImGui::PopID();
        return false;
    }
    const bool hovered = ImGui::ItemHoverable(rail, id, context.LastItemData.ItemFlags);
    bool input = inputAllowed && ImGui::TempInputIsActive(id);
    if (!input) {
        const bool clicked = hovered && ImGui::IsMouseClicked(0, ImGuiInputFlags_None, id);
        const bool activate = clicked || context.NavActivateId == id;
        if (clicked) ImGui::SetKeyOwner(ImGuiKey_MouseLeft, id);
        if (activate && inputAllowed && ((clicked && context.IO.KeyCtrl) ||
            (context.NavActivateId == id && (context.NavActivateFlags & ImGuiActivateFlags_PreferInput)))) input = true;
        if (activate) std::memcpy(&context.ActiveIdValueOnActivation, value, ImGui::DataTypeGetInfo(type)->Size);
        if (activate && !input) {
            ImGui::SetActiveID(id, window);
            ImGui::SetFocusID(id, window);
            ImGui::FocusWindow(window);
            context.ActiveIdUsingNavDirMask |= (1 << ImGuiDir_Left) | (1 << ImGuiDir_Right);
        }
    }
    bool changed = false;
    ImRect grab;
    auto* draw = window->DrawList;
    if (input) {
        // TempInputText derives its active id from the label passed here; it must
        // match the rail id ("##rail" under PushID(label)), not the visible label.
        changed = ImGui::TempInputScalar(rail, id, "##rail", type, value, format, low, high);
    } else {
        changed = ImGui::SliderBehavior(rail, id, type, value, low, high, format, flags, &grab);
        if (changed) ImGui::MarkItemEdited(id);
        const float cy = r.origin.y + r.height * 0.5f;
        const float left = rail.Min.x + 5.f;
        const float right = rail.Max.x - 5.f;
        const float cx = std::clamp((grab.Min.x + grab.Max.x) * 0.5f, left, right);
        const bool active = context.ActiveId == id;
        draw->AddRectFilled({left, cy - 2.f}, {right, cy + 2.f}, Col(49, 52, 61), 2.f);
        if (cx > left + 0.5f)
            draw->AddRectFilled({left, cy - 2.f}, {cx, cy + 2.f}, active || hovered ? kAccentBright : kAccent, 2.f);
        draw->AddCircleFilled({cx, cy}, 6.f, Col(244, 246, 251), 20);
        draw->AddCircle({cx, cy}, 6.f, kAccent, 20, 1.8f);
        ImGui::RenderNavCursor(rail, id);
    }
    draw->AddText({r.origin.x + r.width - valueSize.x, r.origin.y + (r.height - valueSize.y) * 0.5f}, kTextColor, text);
    DrawRowLabel(r, label);
    const char* shown = PanelUi::Localize(label);
    const char* end = ImGui::FindRenderedTextEnd(shown);
    if (hovered && inputAllowed && !input && context.IO.KeyCtrl)
        ImGui::SetTooltip("%s", PanelUi::Tr("Click to type a value", "Кликните, чтобы ввести значение"));
    else if (hovered && ImGui::CalcTextSize(shown, end).x > r.labelW)
        ImGui::SetTooltip("%.*s", static_cast<int>(end - shown), shown);
    ImGui::PopID();
    return changed;
}
}

int PanelUi::Language() { return g.language; }
void PanelUi::SetLanguage(int language) {
    const int next = language == 1 ? 1 : 0;
    if (g.language == next) return;
    g.language = next;
    WriteIniInt(L"Menu", L"Language", g.language);
    ApplyWindowTitle();
}
void PanelUi::ToggleLanguage() { SetLanguage(g.language == 1 ? 0 : 1); }
const char* PanelUi::Tr(const char* english, const char* russian) {
    if (g.language == 1 && russian) return russian;
    return english ? english : "";
}
const char* PanelUi::Localize(const char* text) {
    if (!text || g.language == 0) return text ? text : "";
    for (const auto& entry : kTranslations)
        if (std::strcmp(entry.en, text) == 0) return entry.ru;
    return text;
}

bool MenuWindow::CreateTarget() {
    ID3D11Texture2D* buffer{};
    if (FAILED(swap_->GetBuffer(0, IID_PPV_ARGS(&buffer)))) return false;
    const auto result = device_->CreateRenderTargetView(buffer, nullptr, &target_);
    buffer->Release();
    return SUCCEEDED(result);
}
bool MenuWindow::Create(HINSTANCE instance, ID3D11Device* device, ID3D11DeviceContext* context,
    const std::wstring& settings, const std::filesystem::path& font) {
    instance_ = instance; device_ = device; context_ = context; settings_ = settings;
    WNDCLASSEXW wc{sizeof(wc), CS_HREDRAW | CS_VREDRAW, Procedure, 0, 0, instance, nullptr,
        LoadCursorW(nullptr, IDC_ARROW), nullptr, nullptr, ClassName, nullptr};
    RegisterClassExW(&wc);
    POINT origin{}; MONITORINFO monitor{sizeof(monitor)};
    GetMonitorInfoW(MonitorFromPoint(origin, MONITOR_DEFAULTTOPRIMARY), &monitor);
    const auto work = monitor.rcWork;
    const int width = std::clamp(ReadIniIntFallback(settings, L"Width", std::min<int>(1320, work.right - work.left)), MinWidth, 32768);
    const int height = std::clamp(ReadIniIntFallback(settings, L"Height", std::min<int>(840, work.bottom - work.top)), MinHeight, 32768);
    const int x = ReadIniIntFallback(settings, L"X", work.left + (work.right - work.left - width) / 2);
    const int y = ReadIniIntFallback(settings, L"Y", work.top + (work.bottom - work.top - height) / 2);
    window_ = CreateWindowExW(WS_EX_APPWINDOW, ClassName, L"Free DMA Arc Raiders", WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX,
        x, y, width, height, nullptr, nullptr, instance, this);
    if (!window_) return false;
    RecoverPlacement();
    const BOOL dark = TRUE; DwmSetWindowAttribute(window_, 20, &dark, sizeof(dark));
    const DWORD rounding = 2; DwmSetWindowAttribute(window_, 33, &rounding, sizeof(rounding));
    DXGI_SWAP_CHAIN_DESC desc{}; desc.BufferCount = 2; desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; desc.OutputWindow = window_; desc.SampleDesc.Count = 1;
    desc.Windowed = TRUE; desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    IDXGIDevice* dxgi{}; IDXGIAdapter* adapter{}; IDXGIFactory* factory{};
    HRESULT result = device_->QueryInterface(IID_PPV_ARGS(&dxgi));
    if (SUCCEEDED(result)) result = dxgi->GetAdapter(&adapter);
    if (SUCCEEDED(result)) result = adapter->GetParent(IID_PPV_ARGS(&factory));
    if (SUCCEEDED(result)) result = factory->CreateSwapChain(device_, &desc, &swap_);
    if (factory) { factory->MakeWindowAssociation(window_, DXGI_MWA_NO_ALT_ENTER); factory->Release(); }
    if (adapter) adapter->Release();
    if (dxgi) dxgi->Release();
    if (FAILED(result) || !CreateTarget()) { Destroy(); return false; }
    auto* previous = ImGui::GetCurrentContext();
    gui_ = ImGui::CreateContext();
    ImGui::SetCurrentContext(gui_);
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    auto fontPath = font;
    if (!std::filesystem::is_regular_file(fontPath)) {
        wchar_t windows[MAX_PATH]{}; GetWindowsDirectoryW(windows, MAX_PATH);
        fontPath = std::filesystem::path(windows) / L"Fonts" / L"segoeui.ttf";
    }
    ImFontConfig fc; fc.Flags |= ImFontFlags_NoLoadError;
    const auto utf8 = fontPath.u8string();
    io.FontDefault = io.Fonts->AddFontFromFileTTF(reinterpret_cast<const char*>(utf8.c_str()), 14.f, &fc,
        io.Fonts->GetGlyphRangesCyrillic());
    if (!io.FontDefault) io.FontDefault = io.Fonts->AddFontDefault();
    PanelUi::Theme();
    PanelUi::SetSettingsPath(settings);
    g.titleWindow = window_;
    ApplyWindowTitle();
    ImGui::SetColorEditOptions(ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoOptions);
    ImGui_ImplWin32_Init(window_);
    ImGui_ImplDX11_Init(device_, context_);
    ImGui::SetCurrentContext(previous);
    ShowWindow(window_, SW_SHOW);
    return true;
}
void MenuWindow::RecoverPlacement() {
    RECT rect{}; GetWindowRect(window_, &rect);
    MONITORINFO info{sizeof(info)}; GetMonitorInfoW(MonitorFromRect(&rect, MONITOR_DEFAULTTONEAREST), &info);
    const auto work = info.rcWork;
    const int width = std::min(rect.right - rect.left, work.right - work.left);
    const int height = std::min(rect.bottom - rect.top, work.bottom - work.top);
    const int x = std::clamp(rect.left, work.left, work.right - width);
    const int y = std::clamp(rect.top, work.top, work.bottom - height);
    SetWindowPos(window_, nullptr, x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
}
bool MenuWindow::SavePlacement() {
    if (!dirty_ || moving_ || IsIconic(window_)) return true;
    RECT r{}; if (!GetWindowRect(window_, &r)) return false;
    const wchar_t* keys[]{L"X", L"Y", L"Width", L"Height"};
    const int values[]{r.left, r.top, r.right - r.left, r.bottom - r.top};
    bool ok = true;
    for (int i = 0; i < 4; ++i) {
        const auto text = std::to_wstring(values[i]);
        ok = WritePrivateProfileStringW(L"Menu", keys[i], text.c_str(), settings_.c_str()) && ok;
    }
    if (ok) dirty_ = false;
    return ok;
}
void MenuWindow::Show(bool visible) {
    visible_ = visible;
    ShowWindow(window_, visible ? SW_RESTORE : SW_HIDE);
    if (visible) SetForegroundWindow(window_);
}
bool MenuWindow::BeginFrame() {
    ImGui::SetCurrentContext(gui_);
    if (dirty_ && !moving_ && GetTickCount64() - changedAt_ > 400) SavePlacement();
    if (!visible_ || IsIconic(window_)) return false;
    if (width_ && height_) {
        if (target_) { target_->Release(); target_ = nullptr; }
        if (FAILED(swap_->ResizeBuffers(0, width_, height_, DXGI_FORMAT_UNKNOWN, 0)) || !CreateTarget()) { closed_ = true; return false; }
        width_ = height_ = 0;
    }
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    return true;
}
bool MenuWindow::Present() {
    auto* previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(gui_);
    ImGui::Render();
    const float clear[]{19.f / 255.f, 20.f / 255.f, 24.f / 255.f, 1.f};
    context_->OMSetRenderTargets(1, &target_, nullptr);
    context_->ClearRenderTargetView(target_, clear);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    const auto presented = SUCCEEDED(swap_->Present(0, 0));
    ImGui::SetCurrentContext(previous);
    return presented;
}
void MenuWindow::Destroy() {
    SavePlacement();
    auto* previous = ImGui::GetCurrentContext();
    if (gui_) {
        ImGui::SetCurrentContext(gui_);
        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext(gui_);
        if (previous == gui_) previous = nullptr;
        gui_ = nullptr;
    }
    ImGui::SetCurrentContext(previous);
    if (target_) { target_->Release(); target_ = nullptr; }
    if (swap_) { swap_->Release(); swap_ = nullptr; }
    if (window_) { if (g.titleWindow == window_) g.titleWindow = nullptr; DestroyWindow(window_); window_ = nullptr; }
    UnregisterClassW(ClassName, instance_);
}
LRESULT CALLBACK MenuWindow::Procedure(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    auto* self = reinterpret_cast<MenuWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        self = static_cast<MenuWindow*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (!self) return DefWindowProcW(window, message, wp, lp);
    auto* previous = ImGui::GetCurrentContext();
    if (self->gui_) {
        ImGui::SetCurrentContext(self->gui_);
        const auto handled = ImGui_ImplWin32_WndProcHandler(window, message, wp, lp);
        ImGui::SetCurrentContext(previous);
        if (handled) return TRUE;
    }
    switch (message) {
    case WM_NCCALCSIZE: if (wp) return 0; break;
    case WM_NCHITTEST: {
        RECT r{}; GetWindowRect(window, &r);
        const int x = GET_X_LPARAM(lp) - r.left, y = GET_Y_LPARAM(lp) - r.top;
        const bool left = x < 6, right = x >= r.right - r.left - 6, top = y < 6, bottom = y >= r.bottom - r.top - 6;
        if (top && left) return HTTOPLEFT;
        if (top && right) return HTTOPRIGHT;
        if (bottom && left) return HTBOTTOMLEFT;
        if (bottom && right) return HTBOTTOMRIGHT;
        if (left) return HTLEFT;
        if (right) return HTRIGHT;
        if (top) return HTTOP;
        if (bottom) return HTBOTTOM;
        return HTCLIENT;
    }
    case WM_GETMINMAXINFO: {
        auto* info = reinterpret_cast<MINMAXINFO*>(lp);
        info->ptMinTrackSize = {MinWidth, MinHeight};
        return 0;
    }
    case WM_ENTERSIZEMOVE: self->moving_ = true; return 0;
    case WM_EXITSIZEMOVE: self->moving_ = false; self->dirty_ = true; self->SavePlacement(); return 0;
    case WM_DPICHANGED: {
        const auto* r = reinterpret_cast<RECT*>(lp);
        SetWindowPos(window, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_MOVE: self->dirty_ = true; self->changedAt_ = GetTickCount64(); return 0;
    case WM_SIZE:
        if (wp != SIZE_MINIMIZED) {
            self->width_ = LOWORD(lp); self->height_ = HIWORD(lp);
            self->dirty_ = true; self->changedAt_ = GetTickCount64();
        }
        return 0;
    case WM_DISPLAYCHANGE: self->RecoverPlacement(); return 0;
    case WM_CLOSE: self->closed_ = true; return 0;
    case WM_ERASEBKGND: return 1;
    case WM_SYSCOMMAND: if ((wp & 0xfff0) == SC_KEYMENU) return 0; break;
    }
    return DefWindowProcW(window, message, wp, lp);
}

void PanelUi::Theme() {
    ImGui::StyleColorsDark();
    auto& s = ImGui::GetStyle();
    s.WindowPadding = {14, 12};
    s.FramePadding = {10, 5};
    s.ItemSpacing = {10, 8};
    s.ItemInnerSpacing = {6, 5};
    s.CellPadding = {6, 4};
    s.WindowRounding = 8.f; s.ChildRounding = 6.f; s.FrameRounding = 5.f;
    s.PopupRounding = 6.f; s.ScrollbarRounding = 6.f; s.GrabRounding = 4.f;
    s.WindowBorderSize = 1.f; s.ChildBorderSize = 1.f; s.FrameBorderSize = 1.f; s.PopupBorderSize = 1.f;
    s.ScrollbarSize = 8.f; s.GrabMinSize = 10.f;
    s.DisabledAlpha = 0.45f;
    auto* c = s.Colors;
    c[ImGuiCol_Text] = Rgb(232, 234, 240);
    c[ImGuiCol_TextDisabled] = Rgb(138, 143, 155);
    c[ImGuiCol_WindowBg] = Rgb(19, 20, 23);
    c[ImGuiCol_ChildBg] = Rgb(25, 26, 30);
    c[ImGuiCol_PopupBg] = Rgb(31, 33, 38, 250);
    c[ImGuiCol_Border] = Rgb(56, 58, 67);
    c[ImGuiCol_BorderShadow] = Rgb(0, 0, 0, 0);
    c[ImGuiCol_FrameBg] = Rgb(35, 37, 43);
    c[ImGuiCol_FrameBgHovered] = Rgb(43, 46, 54);
    c[ImGuiCol_FrameBgActive] = Rgb(33, 61, 99);
    c[ImGuiCol_Button] = Rgb(36, 38, 45);
    c[ImGuiCol_ButtonHovered] = Rgb(46, 50, 60);
    c[ImGuiCol_ButtonActive] = Rgb(30, 84, 150);
    c[ImGuiCol_Header] = Rgb(24, 58, 100);
    c[ImGuiCol_HeaderHovered] = Rgb(30, 76, 130);
    c[ImGuiCol_HeaderActive] = Rgb(28, 88, 155);
    c[ImGuiCol_CheckMark] = Rgb(245, 247, 252);
    c[ImGuiCol_SliderGrab] = Rgb(31, 122, 232);
    c[ImGuiCol_SliderGrabActive] = Rgb(72, 158, 255);
    c[ImGuiCol_ScrollbarBg] = Rgb(0, 0, 0, 0);
    c[ImGuiCol_ScrollbarGrab] = Rgb(58, 61, 71);
    c[ImGuiCol_ScrollbarGrabHovered] = Rgb(76, 80, 93);
    c[ImGuiCol_ScrollbarGrabActive] = Rgb(44, 114, 205);
    c[ImGuiCol_Separator] = Rgb(50, 52, 61);
    c[ImGuiCol_NavCursor] = Rgb(64, 150, 255);
    c[ImGuiCol_TextSelectedBg] = Rgb(31, 122, 232, 110);
}

void PanelUi::SetSettingsPath(const std::wstring& path) {
    g = UiState{};
    g.settingsPath = path;
    g.pathSet = !path.empty();
    if (!g.pathSet) return;
    g.language = ReadIniInt(L"Menu", L"Language", 0) == 1 ? 1 : 0;
    int savedSubTabs[5]{};
    for (int i = 0; i < 5; ++i) {
        const std::wstring key = L"SubTab" + std::to_wstring(i);
        savedSubTabs[i] = std::max(0, ReadIniInt(L"Menu", key.c_str(), 0));
    }
    int savedTab = ReadIniInt(L"Menu", L"ActiveTab", 0);
    const int layout = ReadIniInt(L"Menu", L"TabLayout", 0);
    if (layout < 4) {
        // Old layout: 0 General, 1 Radar, 2 Overlay, 3 AimBot, 4 Loot; Radar tab removed in layout 4.
        if (savedTab <= 1) savedTab = 0;
        else --savedTab;
        g.subTabs[0] = savedSubTabs[0];
        g.subTabs[1] = savedSubTabs[2];
        g.subTabs[2] = savedSubTabs[3];
        g.subTabs[3] = savedSubTabs[4];
    } else {
        for (int i = 0; i < kTabCount; ++i) g.subTabs[i] = savedSubTabs[i];
    }
    if (layout < 5 && g.subTabs[1] >= 2) ++g.subTabs[1]; // Overlay sub-tab 2 was Battle Mode before the Radar sub-tab was inserted
    g.activeTab = std::clamp(savedTab, 0, kTabCount - 1);
}
void PanelUi::OpenTab(int tab) {
    if (tab < 0 || tab >= kTabCount || g.activeTab == tab) return;
    g.activeTab = tab;
    g.resetScroll = true;
    SaveTabState();
}
int PanelUi::ActiveTab() { return g.activeTab; }
int PanelUi::TabSubTab(int tab) { return tab >= 0 && tab < kTabCount ? g.subTabs[tab] : 0; }
void PanelUi::SetTabSubTab(int tab, int subtab) {
    if (tab < 0 || tab >= kTabCount || subtab < 0) return;
    g.subTabs[tab] = subtab;
    g.resetScroll = true;
    SaveTabState();
}
void PanelUi::SetHotkeyLabels(const char* menuKey, const char* exitKey) {
    if (menuKey) g.menuKeyLabel = menuKey;
    if (exitKey) g.exitKeyLabel = exitKey;
}
ImVec2 PanelUi::BodyMin() { return g.bodyMin; }
ImVec2 PanelUi::BodyMax() { return g.bodyMax; }

int PanelUi::Begin(HWND window, bool connected, const Status& status) {
    auto& io = ImGui::GetIO();
    const ImVec2 size = io.DisplaySize;
    g.rowCounter = 0;
    g.rowDepth = 0;
    for (auto& open : g.rowOpen) open = 0;
    g.chipFlow = {};
    g.statusText = Localize(!connected ? "Waiting for Game..." : (status.snapshotValid ? "In Game" : "Connected..."));
    g.statusColor = !connected ? Col(150, 155, 170) : (status.snapshotValid ? Col(104, 208, 142) : Col(230, 190, 96));
    g.activeTab = std::clamp(g.activeTab, 0, kTabCount - 1);
    const float footerTop = std::max(kTopBarHeight + 100.f, size.y - kFooterHeight);
    g.bodyMin = {0.f, kTopBarHeight};
    g.bodyMax = {size.x, footerTop};
    g.pageMin = {0.f, kTopBarHeight};
    g.pageMax = {size.x, footerTop};
    ImGui::SetNextWindowPos({0.f, 0.f});
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0.f, 0.f});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, Rgb(19, 20, 24));
    ImGui::PushStyleColor(ImGuiCol_Border, Rgb(19, 20, 24));
    ImGui::Begin("##MenuShell", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar();
    g.shellOpen = true;
    auto* d = ImGui::GetWindowDrawList();
    d->AddRectFilled({0.f, 0.f}, size, Col(19, 20, 24));
    d->AddRectFilled({0.f, 0.f}, {size.x, kTopBarHeight}, Col(27, 28, 33));
    d->AddLine({0.f, kTopBarHeight}, {size.x, kTopBarHeight}, Col(46, 48, 57), 1.f);
    // Top-bar tabs (General, Overlay, AimBot, Loot) replace the title.
    ImFont* font = ImGui::GetFont();
    float tabX = 12.f;
    for (int i = 0; i < kTabCount; ++i) {
        const char* label = Localize(kTopTabLabels[i]);
        const ImVec2 ts = font->CalcTextSizeA(kTopTabFontSize, 1.0e9f, 0.f, label);
        const float tw = ts.x + kTopTabPadX * 2.f;
        ImGui::SetCursorScreenPos({tabX, 0.f});
        ImGui::PushID(1000 + i);
        const bool pressed = ImGui::InvisibleButton("##top_tab", {tw, kTopBarHeight});
        const bool hovered = ImGui::IsItemHovered();
        if (pressed) OpenTab(i);
        const bool active = g.activeTab == i;
        if (active) d->AddRectFilled({tabX, 0.f}, {tabX + tw, kTopBarHeight}, Col(33, 36, 45));
        else if (hovered) d->AddRectFilled({tabX, 0.f}, {tabX + tw, kTopBarHeight}, Col(32, 34, 41));
        const ImU32 col = active ? Col(247, 249, 253) : (hovered ? Col(222, 226, 235) : Col(158, 164, 178));
        d->AddText(font, kTopTabFontSize, {tabX + kTopTabPadX, (kTopBarHeight - ts.y) * 0.5f}, col, label);
        if (active) d->AddRectFilled({tabX, kTopBarHeight - 3.f}, {tabX + tw, kTopBarHeight}, kAccent);
        ImGui::PopID();
        tabX += tw + 4.f;
    }
    const float btnW = 42.f;
    const float langW = 78.f;
    const float langX = size.x - btnW * 2.f - langW;
    ImGui::SetCursorScreenPos({langX, 0.f});
    ImGui::PushID("lang");
    const bool langPressed = ImGui::InvisibleButton("##win_lang", {langW, kTopBarHeight});
    const bool langHovered = ImGui::IsItemHovered();
    if (langHovered) d->AddRectFilled({langX, 0.f}, {langX + langW, kTopBarHeight}, Col(42, 44, 52));
    if (langHovered) ImGui::SetTooltip("%s", Tr("Switch language (English/Russian)", "Сменить язык (English/Русский)"));
    {
        const char* en = "EN";
        const char* sep = " / ";
        const char* ru = "RU";
        const bool russian = Language() == 1;
        const ImVec2 enSize = ImGui::CalcTextSize(en);
        const ImVec2 sepSize = ImGui::CalcTextSize(sep);
        const ImVec2 ruSize = ImGui::CalcTextSize(ru);
        const float total = enSize.x + sepSize.x + ruSize.x;
        const float startX = langX + (langW - total) * 0.5f;
        const float ty = (kTopBarHeight - enSize.y) * 0.5f;
        float tx = startX;
        d->AddText({tx, ty}, russian ? Col(128, 132, 146) : Col(235, 240, 250), en);
        tx += enSize.x;
        d->AddText({tx, ty}, Col(128, 132, 146), sep);
        tx += sepSize.x;
        d->AddText({tx, ty}, russian ? Col(235, 240, 250) : Col(128, 132, 146), ru);
        const float activeX = russian ? tx : startX;
        const float activeW = russian ? ruSize.x : enSize.x;
        d->AddRectFilled({activeX, kTopBarHeight - 3.f}, {activeX + activeW, kTopBarHeight}, kAccent);
    }
    if (langPressed) ToggleLanguage();
    ImGui::PopID();
    ImGui::SetCursorScreenPos({size.x - btnW, 0.f});
    const bool closePressed = ImGui::InvisibleButton("##win_close", {btnW, kTopBarHeight});
    const bool closeHovered = ImGui::IsItemHovered();
    if (closeHovered) d->AddRectFilled({size.x - btnW, 0.f}, {size.x, kTopBarHeight}, Col(150, 42, 52));
    {
        const ImVec2 c{size.x - btnW * 0.5f, kTopBarHeight * 0.5f};
        const ImU32 ink = closeHovered ? Col(255, 255, 255) : Col(205, 209, 220);
        d->AddLine({c.x - 5.f, c.y - 5.f}, {c.x + 5.f, c.y + 5.f}, ink, 1.6f);
        d->AddLine({c.x - 5.f, c.y + 5.f}, {c.x + 5.f, c.y - 5.f}, ink, 1.6f);
    }
    if (closePressed) PostMessageW(window, WM_CLOSE, 0, 0);
    ImGui::SetCursorScreenPos({size.x - btnW * 2.f, 0.f});
    const bool minPressed = ImGui::InvisibleButton("##win_min", {btnW, kTopBarHeight});
    const bool minHovered = ImGui::IsItemHovered();
    if (minHovered) d->AddRectFilled({size.x - btnW * 2.f, 0.f}, {size.x - btnW, kTopBarHeight}, Col(42, 44, 52));
    {
        const ImVec2 c{size.x - btnW * 1.5f, kTopBarHeight * 0.5f};
        d->AddLine({c.x - 6.f, c.y}, {c.x + 6.f, c.y}, minHovered ? Col(255, 255, 255) : Col(205, 209, 220), 1.6f);
    }
    if (minPressed) ShowWindow(window, SW_MINIMIZE);
    const bool overControls = io.MousePos.x >= langX && io.MousePos.y >= 0.f && io.MousePos.y < kTopBarHeight;
    const bool inTopBar = io.MousePos.x >= 0.f && io.MousePos.x < langX &&
        io.MousePos.y >= 0.f && io.MousePos.y < kTopBarHeight;
    if (window && inTopBar && !overControls && ImGui::IsMouseClicked(0) && !ImGui::IsAnyItemHovered() && !ImGui::IsAnyItemActive()) {
        ReleaseCapture();
        SendMessageW(window, WM_NCLBUTTONDOWN, HTCAPTION, 0);
    }
    // Scrollable page area under the top tab bar.
    ImGui::SetCursorScreenPos(g.pageMin);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {14.f, 10.f});
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Col(19, 20, 24));
    ImGui::BeginChild("##page", {g.pageMax.x - g.pageMin.x, g.pageMax.y - g.pageMin.y},
        ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoBackground);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
    if (g.resetScroll) {
        ImGui::SetScrollY(0.f);
        g.resetScroll = false;
    }
    return g.activeTab;
}

void PanelUi::End(bool saved, float fps) {
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    ImGui::EndChild();
    auto* d = ImGui::GetWindowDrawList();
    const float y = size.y - kFooterHeight;
    d->AddRectFilled({0.f, y}, {size.x, size.y}, Col(24, 25, 30));
    d->AddLine({0.f, y}, {size.x, y}, Col(43, 45, 54), 1.f);
    const float textY = y + (kFooterHeight - ImGui::GetFontSize()) * 0.5f;
    float x = 14.f;
    // Status label lives in the footer next to the key hints.
    d->AddCircleFilled({x + 4.f, y + kFooterHeight * 0.5f}, 3.5f, g.statusColor);
    x += 14.f;
    const ImVec2 ss = ImGui::CalcTextSize(g.statusText.c_str());
    d->AddText({x, textY}, g.statusColor, g.statusText.c_str());
    x += ss.x + 12.f;
    d->AddLine({x, y + 7.f}, {x, y + kFooterHeight - 7.f}, Col(52, 54, 64), 1.f);
    x += 12.f;
    char hints[320]{};
    std::snprintf(hints, sizeof(hints), Tr("%s - menu    %s - exit    Drag title bar to move",
        "%s - меню    %s - выход    Перетаскивайте заголовок для перемещения"),
        g.menuKeyLabel.c_str(), g.exitKeyLabel.c_str());
    d->AddText({x, textY}, Col(132, 137, 150), hints);
    char right[96]{};
    std::snprintf(right, sizeof(right), "%s  |  %.0f FPS", saved ? Localize("Saved") : Localize("Save failed"), fps);
    const ImVec2 rs = ImGui::CalcTextSize(right);
    d->AddText({size.x - 14.f - rs.x, y + (kFooterHeight - rs.y) * 0.5f},
        saved ? Col(132, 137, 150) : Col(230, 120, 110), right);
    ImGui::End();
    g.shellOpen = false;
}

bool PanelUi::SubTabs(const char* id, const char* const* tabs, int count, int* current, float fixedWidth) {
    if (!tabs || count <= 0 || !current) return false;
    ImGui::PushID(id);
    if (*current < 0 || *current >= count) *current = 0;
    constexpr float height = 34.f;
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float width = std::max(60.f, ImGui::GetContentRegionAvail().x);
    auto* draw = ImGui::GetWindowDrawList();
    draw->AddLine({start.x, start.y + height}, {start.x + width, start.y + height}, Col(50, 52, 61), 1.f);
    bool changed = false;
    float tx = start.x;
    for (int i = 0; i < count; ++i) {
        const char* label = PanelUi::Localize(tabs[i]);
        const ImVec2 ts = ImGui::CalcTextSize(label);
        const float tw = fixedWidth > 0.f ? (std::max)(fixedWidth, ts.x + 24.f) : ts.x + 24.f;
        ImGui::SetCursorScreenPos({tx, start.y});
        ImGui::PushID(i);
        const bool pressed = ImGui::InvisibleButton("##inner_tab", {tw, height});
        const bool hovered = ImGui::IsItemHovered();
        if (pressed && i != *current) {
            *current = i;
            changed = true;
        }
        const bool active = *current == i;
        const ImU32 col = active ? Col(245, 247, 252) : (hovered ? Col(216, 220, 230) : Col(150, 155, 168));
        draw->AddText({tx + 12.f, start.y + (height - ts.y) * 0.5f}, col, label);
        if (active) draw->AddRectFilled({tx + 8.f, start.y + height - 2.5f}, {tx + tw - 8.f, start.y + height}, kAccent);
        else if (hovered) draw->AddRectFilled({tx + 8.f, start.y + height - 1.5f}, {tx + tw - 8.f, start.y + height}, Col(74, 78, 92));
        ImGui::PopID();
        tx += tw + 2.f;
    }
    ImGui::SetCursorScreenPos({start.x, start.y + height + 6.f});
    ImGui::PopID();
    return changed;
}

bool PanelUi::BeginGroup(const char* title, bool defaultOpen) {
    ImGui::PushID(title);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {10.f, 7.f});
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.f);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.f);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Col(25, 26, 31));
    ImGui::PushStyleColor(ImGuiCol_Border, Col(54, 57, 67));
    ImGui::BeginChild("##group", {0.f, 0.f},
        ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    bool& open = GroupOpen(title, defaultOpen);
    const float width = ImGui::GetContentRegionAvail().x;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    constexpr float headerH = 20.f;
    const bool pressed = ImGui::InvisibleButton("##group_header", {width, headerH});
    const bool hovered = ImGui::IsItemHovered();
    if (pressed) open = !open;
    auto* d = ImGui::GetWindowDrawList();
    const ImU32 titleCol = hovered ? Col(108, 184, 255) : Col(62, 150, 246);
    d->AddText({p.x, p.y + (headerH - ImGui::GetFontSize()) * 0.5f}, titleCol, PanelUi::Localize(title));
    const float ax = p.x + width - 8.f, ay = p.y + headerH * 0.5f;
    if (open) d->AddTriangleFilled({ax - 4.f, ay - 2.f}, {ax + 4.f, ay - 2.f}, {ax, ay + 3.f}, titleCol);
    else d->AddTriangleFilled({ax - 2.f, ay - 4.f}, {ax - 2.f, ay + 4.f}, {ax + 3.f, ay}, titleCol);
    if (open) ImGui::Dummy({0.f, 2.f});
    return open;
}
void PanelUi::EndGroup() {
    ImGui::EndChild();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(3);
    ImGui::PopID();
}
void PanelUi::BeginRow(int columns) {
    if (columns < 1) columns = 1;
    ImGui::PushID(g.rowCounter++);
    // BeginTable() pushes the table instance ID on the ID stack and returns false while
    // the current window is clipped/skipped for this frame. Rows can nest (a group with its
    // own BeginRow inside an outer two-column row), so the open state is a small stack.
    const bool open = ImGui::BeginTable("##row", columns, ImGuiTableFlags_SizingStretchSame);
    if (g.rowDepth < 8) {
        g.rowOpen[g.rowDepth] = open ? 1 : 0;
        ++g.rowDepth;
    }
    if (!open) {
        ImGui::PopID();
        return;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, {8.f, 4.f});
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
}
void PanelUi::NextCell() {
    const int slot = g.rowDepth - 1;
    if (slot >= 0 && slot < 8 && g.rowOpen[slot]) ImGui::TableNextColumn();
}
void PanelUi::EndRow() {
    if (g.rowDepth <= 0) return;
    --g.rowDepth;
    if (g.rowDepth >= 8) return;
    if (!g.rowOpen[g.rowDepth]) return;
    g.rowOpen[g.rowDepth] = 0;
    ImGui::PopStyleVar();
    ImGui::EndTable();
    ImGui::PopID();
}
bool PanelUi::Toggle(const char* label, bool* value) {
    const char* shown = PanelUi::Localize(label);
    ImGui::PushID(label);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float width = std::max(40.f, ImGui::GetContentRegionAvail().x);
    const float height = 26.f;
    const bool pressed = ImGui::InvisibleButton("##toggle", {width, height}, ImGuiButtonFlags_EnableNav);
    const bool hovered = ImGui::IsItemHovered();
    if (pressed) *value = !*value;
    auto* d = ImGui::GetWindowDrawList();
    const ImRect box({p.x, p.y + 5.f}, {p.x + 16.f, p.y + 21.f});
    if (*value) {
        d->AddRectFilled(box.Min, box.Max, hovered ? Col(48, 138, 246) : kAccent, 3.f);
        d->AddRect(box.Min, box.Max, Col(82, 164, 255), 3.f, 0, 1.f);
        const ImVec2 pts[] = {{box.Min.x + 3.8f, box.Min.y + 8.2f}, {box.Min.x + 6.8f, box.Min.y + 11.3f},
            {box.Min.x + 12.4f, box.Min.y + 4.8f}};
        d->AddPolyline(pts, 3, Col(255, 255, 255), 0, 1.8f);
    } else {
        d->AddRectFilled(box.Min, box.Max, hovered ? Col(44, 47, 55) : Col(36, 38, 45), 3.f);
        d->AddRect(box.Min, box.Max, hovered ? Col(104, 110, 126) : Col(84, 89, 103), 3.f, 0, 1.f);
    }
    const char* end = ImGui::FindRenderedTextEnd(shown);
    const float textY = p.y + (height - ImGui::GetFontSize()) * 0.5f;
    const float maxTextW = width - 24.f;
    ImGui::PushStyleColor(ImGuiCol_Text, kTextColor);
    ImGui::RenderTextEllipsis(d, {p.x + 24.f, textY}, {p.x + 24.f + maxTextW, textY + ImGui::GetFontSize()},
        p.x + 24.f + maxTextW, shown, end, nullptr);
    ImGui::PopStyleColor();
    if (ImGui::IsItemFocused()) d->AddRect({p.x - 2.f, p.y}, {p.x + width, p.y + height}, ImGui::GetColorU32(ImGuiCol_NavCursor), 4.f);
    ImGui::PopID();
    return pressed;
}
bool PanelUi::ChipToggle(const char* label, bool* value) {
    const char* shown = PanelUi::Localize(label);
    ImGui::PushID(label);
    const ImVec2 ts = ImGui::CalcTextSize(shown);
    const float h = 24.f;
    const float w = ts.x + (*value ? 40.f : 22.f);
    auto* win = ImGui::GetCurrentWindow();
    if (g.chipFlow.window == win && g.chipFlow.frame == ImGui::GetFrameCount()) {
        const ImVec2 cursor = ImGui::GetCursorScreenPos();
        const float right = win->Pos.x + win->Size.x - 14.f;
        if (cursor.x + w <= right) ImGui::SameLine(0.f, 8.f);
    }
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const bool pressed = ImGui::InvisibleButton("##chip", {w, h});
    const bool hovered = ImGui::IsItemHovered();
    if (pressed) *value = !*value;
    auto* d = ImGui::GetWindowDrawList();
    if (*value) {
        d->AddRectFilled(p, {p.x + w, p.y + h}, hovered ? Col(27, 67, 114) : Col(22, 55, 96), 4.f);
        d->AddRect(p, {p.x + w, p.y + h}, Col(52, 120, 196), 4.f, 0, 1.f);
    } else {
        d->AddRectFilled(p, {p.x + w, p.y + h}, hovered ? Col(40, 43, 51) : Col(32, 34, 40), 4.f);
        d->AddRect(p, {p.x + w, p.y + h}, hovered ? Col(82, 88, 104) : Col(58, 62, 73), 4.f, 0, 1.f);
    }
    d->AddText({p.x + 10.f, p.y + (h - ts.y) * 0.5f}, *value ? Col(236, 242, 252) : Col(158, 164, 178), shown);
    if (*value) {
        const float x = p.x + w - 16.f, y = p.y + h * 0.5f;
        d->AddLine({x - 3.f, y - 3.f}, {x + 3.f, y + 3.f}, Col(196, 212, 236), 1.3f);
        d->AddLine({x - 3.f, y + 3.f}, {x + 3.f, y - 3.f}, Col(196, 212, 236), 1.3f);
    }
    g.chipFlow = {win, ImGui::GetFrameCount()};
    ImGui::PopID();
    return pressed;
}
bool PanelUi::SliderFloat(const char* label, float* value, float low, float high, const char* format, ImGuiSliderFlags flags) {
    return RailSlider(label, ImGuiDataType_Float, value, &low, &high, format, flags);
}
bool PanelUi::SliderInt(const char* label, int* value, int low, int high, const char* format, ImGuiSliderFlags flags) {
    return RailSlider(label, ImGuiDataType_S32, value, &low, &high, format, flags);
}
bool PanelUi::Combo(const char* label, int* current, const char* const* items, int count, float width) {
    if (count <= 0 || !items) return false;
    const RowLayout r = RowLayoutFor(26.f);
    ImGui::PushID(label);
    DrawRowLabel(r, label);
    ImGui::SetCursorScreenPos({r.fieldX, r.origin.y + 1.f});
    ImGui::SetNextItemWidth(width > 0.f ? std::min(width, r.width) : r.fieldW);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {9.f, 4.f});
    std::vector<const char*> shown;
    shown.reserve(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) shown.push_back(PanelUi::Localize(items[i]));
    const bool changed = ImGui::Combo("##combo", current, shown.data(), count);
    ImGui::PopStyleVar();
    ImGui::PopID();
    return changed;
}
bool PanelUi::InputText(const char* label, char* buffer, size_t capacity) {
    const RowLayout r = RowLayoutFor(26.f);
    ImGui::PushID(label);
    DrawRowLabel(r, label);
    ImGui::SetCursorScreenPos({r.fieldX, r.origin.y + 1.f});
    ImGui::SetNextItemWidth(r.fieldW);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {8.f, 4.f});
    const bool changed = ImGui::InputText("##input", buffer, capacity);
    ImGui::PopStyleVar();
    ImGui::PopID();
    return changed;
}
bool PanelUi::ColorEdit3(const char* label, float* color, ImGuiColorEditFlags flags) {
    const RowLayout r = RowLayoutFor(26.f);
    ImGui::PushID(label);
    DrawRowLabel(r, label);
    ImGui::SetCursorScreenPos({r.origin.x + r.width - 24.f, r.origin.y + 4.f});
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {2.f, 2.f});
    const bool changed = ImGui::ColorEdit3("##swatch", color, flags | ImGuiColorEditFlags_NoInputs |
        ImGuiColorEditFlags_NoLabel | ImGuiColorEditFlags_NoOptions);
    ImGui::PopStyleVar();
    ImGui::PopID();
    return changed;
}
bool PanelUi::Button(const char* label, float width) {
    const char* shown = PanelUi::Localize(label);
    ImGui::PushID(label);
    const ImVec2 ts = ImGui::CalcTextSize(shown, nullptr, true);
    const float w = width > 0.f ? width : ts.x + 28.f;
    const float h = 28.f;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const bool pressed = ImGui::InvisibleButton("##btn", {w, h}, ImGuiButtonFlags_EnableNav);
    const bool hovered = ImGui::IsItemHovered(), active = ImGui::IsItemActive();
    auto* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p, {p.x + w, p.y + h}, active ? Col(30, 86, 152) : (hovered ? Col(46, 50, 61) : Col(36, 38, 45)), 5.f);
    d->AddRect(p, {p.x + w, p.y + h}, active ? Col(74, 156, 246) : (hovered ? Col(88, 94, 110) : Col(63, 67, 79)), 5.f, 0, 1.f);
    d->AddText({p.x + (w - ts.x) * 0.5f, p.y + (h - ts.y) * 0.5f}, Col(236, 239, 246), shown);
    if (ImGui::IsItemFocused()) ImGui::RenderNavCursor({p.x, p.y, p.x + w, p.y + h}, ImGui::GetItemID());
    ImGui::PopID();
    return pressed;
}
void PanelUi::Hint(const char* text) {
    ImGui::PushStyleColor(ImGuiCol_Text, Col(134, 140, 154));
    ImGui::PushTextWrapPos(0.f);
    ImGui::TextUnformatted(PanelUi::Localize(text));
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}
void PanelUi::Text(const char* fmt, ...) {
    char buffer[1024]{};
    const char* shownFmt = PanelUi::Localize(fmt);
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buffer, sizeof(buffer), shownFmt, args);
    va_end(args);
    ImGui::PushStyleColor(ImGuiCol_Text, Col(220, 224, 234));
    ImGui::TextUnformatted(buffer);
    ImGui::PopStyleColor();
}
void PanelUi::LabelValue(const char* label, const char* fmt, ...) {
    char buffer[768]{};
    const char* shownFmt = PanelUi::Localize(fmt);
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buffer, sizeof(buffer), shownFmt, args);
    va_end(args);
    ImGui::PushStyleColor(ImGuiCol_Text, Col(140, 146, 160));
    ImGui::TextUnformatted(PanelUi::Localize(label));
    ImGui::PopStyleColor();
    ImGui::SameLine(0.f, 0.f);
    ImGui::PushStyleColor(ImGuiCol_Text, Col(226, 229, 238));
    ImGui::Text(": %s", buffer);
    ImGui::PopStyleColor();
}
