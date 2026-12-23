# Скриптовые моды для Gothic 3 от ferrum.dev

*English version: [README.md](README.md).*

Одиннадцать модов с открытым исходным кодом для **Gothic 3** (Community Patch 1.75), сделанных на
[Gothic 3 SDK](https://github.com/georgeto/gothic3sdk). Каждый мод — плагин `scripts\Script_*.dll`: новая игра не нужна,
в сохранения ничего не пишется. В каждом релизе есть пакет для **Union+ / UnionStarter** (установка проверена автором, см. ниже)
и файлы для ручной установки.

**Разработано с помощью Claude Opus 5.5** (ИИ-модель Anthropic; финальная проверка — Opus 5.6): исследование кода игры, программы, тесты и тексты
сделаны в сессиях с ИИ. **Каждый мод лично проверен автором в декабре 2026 года на сборке Zliden Mod Pack**
(Union+ 1.8.2: Community Patch 1.75.14, TotalRebalance, около 40 скриптовых модов).

> **Без гарантий.** Автор проверял моды только в своей игре. Возможны баги, работа у других людей не проверена.
> Установка через Union+ 1.8.2 (UnionStarter) проверена автором 19 декабря 2026 года на сборке Zliden Mod Pack,
> все одиннадцать модов сразу.
> Перед установкой сделайте сохранение.
>
> **Без поддержки.** Автор сделал моды для себя и не будет их поддерживать и обновлять.
> Если они вам пригодятся, пользуйтесь как хотите.

## Моды

### Удобство

| Мод | Что делает | Версия |
|-----|------------|--------|
| [QuestMarkers](QuestMarkers/package/README_RU.md) | **Карта квестов (J) и метки в мире**: кому сдать выполненный квест прямо сейчас, цели квестов, квесты, которые можно взять, где найти нужные вещи. Работает и с квестами других модов. | 1.13.57 |
| [EscEndDialog](EscEndDialog/package/README_RU.md) | **ESC завершает разговор** (в подменю — «Назад»), так же как щелчок мышью. Можно назначить ещё одну клавишу выхода. | 1.3.0 |
| [DialogHotkeys](DialogHotkeys/package/README_RU.md) | **Клавиши 1–9 выбирают реплики** (и NUM 1–9), без случайного выбора. | 1.0.0 |
| [QuickSleep](QuickSleep/package/README_RU.md) | **Один щелчок по кровати — сон до утра**; с Shift — обычное меню. | 1.2.0 |
| [AutoLoad](AutoLoad/package/README_RU.md) | **Сразу в игру**: самое новое сохранение загружается, как только появилось главное меню; с Shift остаётесь в меню. | 1.1.1 |
| [ResistanceHUD](ResistanceHUD/package/README_RU.md) | **Сопротивления врага под полоской здоровья** («Огонь ×1.5  Лёд: иммун»), прямо из функции урона NewBalance. Нужен NewBalance. | 1.2.0 |

### Геймплей

| Мод | Что делает | Версия |
|-----|------------|--------|
| [CompanionGuard](CompanionGuard/package/README_RU.md) | **Напарники получают меньше урона, наносят больше и не умирают** (вместо смерти — оглушение). Множителям урона нужен NewBalance. | 1.2.2 |
| [AutoSteal](AutoSteal/package/README_RU.md) | **Автолут QuickLoot обворовывает спящих** («Мастер-вор», герой крадётся). Нужен QuickLoot. | 1.0.2 |
| [AlwaysSteal](AlwaysSteal/package/README_RU.md) | **Карманная кража всегда удаётся** (100%, только в памяти). | 1.0.1 |

### Исправления

| Мод | Что делает | Версия |
|-----|------------|--------|
| [StaleEntityGuard](StaleEntityGuard/package/README_RU.md) | **Меньше вылетов «ACCESS_VIOLATION»**: пять защит не дают движку и другим модам обращаться к уже удалённым сущностям (призраки, стрелы в исчезнувшую цель, фокус на мёртвом существе). | 1.4.1 |
| [ItemMapCPFix](ItemMapCPFix/package/README_RU.md) | **Карта ItemMap (U) больше не выключается сама** с Community Patch 1.75. Нужен ItemMap. | 1.0.1 |

Все моды находят нужный им код игры по байтам или экспортам. Если версия игры или другого мода не та, мод
**отключается и пишет причину в свой лог** (`<Мод>.log` в папке игры), а не роняет игру.

## Скачать и установить

Готовые архивы — на странице [Releases](../../releases):

- `<Мод>-<версия>.zip` — всё сразу: пакет Union+ (содержимое `Union+\` копируется в папку UnionStarter: `Mods\Script_<Мод>`, вкладка настроек `Scripts\<Мод>.ini` по желанию), ручная установка (`Manual\`), описания на русском и английском, полный исходный код;
- `<Мод>-<версия>-manual.zip` — только файлы игры (`scripts\`, `Ini\`, `Data\`), распаковать прямо в папку Gothic 3 (подходит и для Vortex).

В README каждого мода описаны настройки и строки лога.

## Разрешения

**Пользуйтесь модами как угодно, не спрашивая:** включайте в сборки (в том числе Union+), выкладывайте на другие сайты,
переводите, изменяйте, берите код в свои моды, делайте форки. Упоминание автора приветствуется, но не обязательно.
Единственное условие идёт от лицензии GPL у Gothic 3 SDK, встроенного в DLL: если выкладываете **изменённую DLL**,
выложите и её исходный код (GPL-3.0-or-later).

## Сборка

Нужны: Visual Studio 2022 Build Tools (MSVC, x86), CMake 3.16+, Git, PowerShell 5.1.

```powershell
powershell -ExecutionPolicy Bypass -File tools\get-sdk.ps1          # Gothic 3 SDK на проверенном коммите
cmake -S QuestMarkers\mod -B QuestMarkers\mod\build -A Win32         # так же для каждого <Мод>\mod
cmake --build QuestMarkers\mod\build --config Release
cmake -S StaleEntityGuard -B StaleEntityGuard\build -A Win32         # «плоские» моды: StaleEntityGuard, AlwaysSteal, ItemMapCPFix
cmake --build StaleEntityGuard\build --config Release
```

Тесты: `ctest --test-dir <build> -C Release` (где мод их регистрирует), `<Мод>\tests\Test-<Мод>.ps1` (статические
проверки по папке игры) и `tools\Test-Release.ps1` (проверка собранного релиза). Папки и архивы релиза —
`<Мод>\package\build-release.ps1`. Заметки разработчика — в `<Мод>\package\DEVELOPMENT_RU.md` (у старых модов) и в
комментариях в начале каждого `Script_<Мод>.cpp`.

## Устройство репозитория

```
<Мод>\mod\        исходники DLL (EscEndDialog\mod\ScriptsMenuApi.h общий: интерфейс меню скриптов F10)
<Мод>\diag\       диагностическая DLL для исследований (только лог; у некоторых модов)
<Мод>\tests\      автотесты, статические проверки, список проверок в игре
<Мод>\package\    описания, ini, файлы Union+, build-release.ps1
StaleEntityGuard\, AlwaysSteal\, ItemMapCPFix\   «плоские»: исходники сверху, tests\, package\
tools\            get-sdk.ps1, Build-ModRelease.ps1, Test-Release.ps1
diagnostics\      диагностические DLL ItemMapDiag и QuestMarkersDiag (только лог, без релизов)
unreleased\       разовые исправления для игры автора: MemReserve, LagoSlavesFix, KnightFactionFix (без релизов)
dev-history\      журнал разработки, изменения в игре автора, история коммитов QuestMarkers, исследования
```

## Лицензия

GPL-3.0-or-later (см. [LICENSE](LICENSE)), как у Gothic 3 SDK. Сторонние библиотеки:
[THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt).
Gothic 3 © Piranha Bytes / THQ Nordic. Это неофициальные фанатские модификации, файлов игры в них нет.
