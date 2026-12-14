# Изменения в установленной игре

Что автор менял в своей копии Gothic 3 во время разработки модов (ноябрь–декабрь 2026), кроме установки
самих модов из этого репозитория. Подробности, причины и проверки — в [DEVLOG_RU.md](DEVLOG_RU.md) (по дате).
Перед каждой правкой файл копировался в отдельную папку бэкапов; ничего не удалялось.

`<игра>` — папка установленной игры, `Documents\gothic3` — папка сохранений и `UserOptions.ini`.

## Исходная сборка (до начала работы)

- Union+ v1.8.2 (UnionStarter), набор Zliden Mod Pack с TotalRebalance, Community Patch 1.75,
  Parallel Universe Patch (`paru.ini`), DXVK 3.1.1 (`d3d9.dll`).
- Шанс кражи 100 %: `scripts\Script_Game.dll` (скрипт CP), смещение файла `0x3DF38`: `7E` → `EB`
  (условный переход стал безусловным). Формула шанса без патча: успех, если `rand(0..99) <= 85 + THF/2 − min(LevelMax, 50)`.
- `ge3.ini`: дальности прорисовки были подняты выше значений CP 1.75 (неизвестно кем, до 28.11).

## Список изменений

| Дата | Что | Зачем | Статус |
|---|---|---|---|
| 2026-11-28 | Union+ `US.ini`: снова включён `LTM_NPC` (LivelyTownsMod NPC) | после переустановки сборки NPC городов стали невидимыми; ни один мод не помечает LTM_NPC как обязательный | действует |
| 2026-11-29 | `scripts\Script_Game.dll.bak` и `.patched` вынесены из `scripts\` в бэкап | загрузчик скриптов Game.dll грузит **любой** файл с `Script_` и `.dll` в имени: скрипт CP запускался трижды, один раз без патча кражи | действует |
| 2026-12-04 → 12-05 | `Script_LagoSlavesFix.dll` установлен, квест сдан, мод убран | квест «Рабы для Лаго» не сдавался ([unreleased/LagoSlavesFix](../unreleased/LagoSlavesFix)) | снят |
| 2026-12-07 | `Script_LearningThresholdTweaks.dll` из Union+; `Ini\LearningThresholdTweaks.ini`: `Mode=Hardcore`, `STR=0`, `DEX=250`, `INT=250`, остальные пороги 0 | сила дорожала до 10 LP за +5, оружие 550–1000 силы было недостижимо | действует |
| 2026-12-07 | `Data\Templates.m34` **и** `Data\Templates.n19`: перки TotalRebalance `TR_Characteristic_Skills_Perk_STR2_01A/01B` LearnPoints 2 → 1, `STR2_02A/02B` 10 → 5 (запись перепакована zlib-9, длина в каталоге обновлена, остальные 7036 записей не тронуты) | у учителя сила 2-й ступени стоит LP из шаблонов, LTT на неё не влияет. Слой `.nod/.n##` грузится после `.m##` и перекрывает его, поэтому правка только `.m34` не действовала | действует, проверено в игре |
| 2026-12-07 | `Ini\ge3.ini`: `Render.MeshLoDQuality`, `Render.ImageLoDQuality` UltraHigh → High; `UserOptions.ini`: `ObjectDetails` 4 → 3, `VegetationViewRange` 4 → 3 | вылеты из-за нехватки 32-битного адресного пространства (23 из 32 краш-логов) | действует |
| 2026-12-07 | Ярлык игры с `VK_LOADER_DRIVERS_DISABLE=*amd-vulkan*` | убрать второй драйвер Vulkan (~89 МБ) из процесса | **откачено**: при выключенном UAC загрузчик Vulkan игнорирует `VK_LOADER_*` |
| 2026-12-07 | `Ini\ge3.ini`: дальности (`fFarClippingPlane`, `LowPolyMesh`, растительность и т. п.) возвращены к значениям CP 1.75 (`ge3_cp_1_75_backup.ini`) | понижения LoD не хватило, вылет по памяти через 16 минут | действует |
| 2026-12-08 | Правленая копия сохранения (1 байт: `PoliticalAlignment` рыцаря 10 → 2) | рыцарь из ARP дрался с огром Гробоком | **не сработало**: игра не показала копию в меню. Заменено модом [KnightFactionFix](../unreleased/KnightFactionFix) |
| 2026-12-08 | `Script_KnightFactionFix.dll` установлен, проверен, убран | то же | снят |
| 2026-12-09 | `Script_MemReserve.dll` | аварийный резерв 96 МБ адресов: освобождается, если не хватает памяти при загрузке сохранения ([unreleased/MemReserve](../unreleased/MemReserve)) | действует |
| 2026-12-10 | `Ini\logo.ini` опустошён (было `G3_Logo.bik`) | без заставки при старте — быстрее тестировать моды | действует |
| 2026-12-12 | `Ini\QuestMarkers.find.txt`: добавлена строка `It_Sword_RawOre` | личный список вещей для поиска на карте квестов | действует |

## Установленные моды (на 2026-12-14)

Из этого репозитория: AutoLoad, AutoSteal, CompanionGuard, DialogHotkeys, EscEndDialog, ItemMapCPFix, QuestMarkers
(с папкой `scripts\QuestMarkersDev` для горячей перезагрузки ядра), QuickSleep, ResistanceHUD, StaleEntityGuard.
Плюс неопубликованные MemReserve и диагностические [ItemMapDiag и QuestMarkersDiag](../diagnostics) (только пишут лог).

## Что важно знать про эту игру

- **Нельзя принудительно закрывать Gothic3.exe.** При старте движок переименовывает `UserOptions.ini` в
  `__UserOptions.ini` и возвращает имя, только когда открывается главное меню. Если процесс убить, при следующем
  запуске настройки сбросятся (сложность Medium, клавиши по умолчанию).
- Краш-лог игры — `Documents\gothic3\ge3logN.log` (смотреть первым), WER-дампы появляются редко.
- Переустановка сборки через UnionStarter откатит правки `Templates.m34/.n19` и может снова выключить `LTM_NPC`.
