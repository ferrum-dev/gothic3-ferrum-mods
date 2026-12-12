# AutoSteal: как сделан мод и как его собрать

## 1. Как крадёт QuickLoot (исследование)

`Script_QuickLoot.dll` не экспортирует ничего полезного, поэтому его код дизассемблирован (pefile + capstone).

- **Ручная кража** (клавиша быстрого лута на NPC): если цель — NPC, не мёртв, не без сознания, его задача распорядка `ZS_Sleep` или `ZS_MagicSleep` (без учёта регистра), в QuickLoot включён `QuickLootSteal`, герой не в бою (собственный флаг QuickLoot), у него есть `Perk_MasterThief` (`PSInventory::IsSkillActive`) и он крадётся (`AniState == Sneak`), то QuickLoot вызывает
  `if (!Inventory.IsGeneratedPlunder()) Inventory.GeneratePlunderInvFromTreasureSets(); Inventory.TransferAllTo(hero);`
- **Автолут** (клавиша O) — безымянная функция, которая берёт вещи и трупы в радиусе 7,5 м при прямой видимости (`IsFreeLOS(..., true)`). Покадровый обработчик QuickLoot вызывает её, только когда автолут включён и выполнены остальные условия (нет паузы/меню/консоли/меню скриптов, герой не заморожен/не без сознания/не мёртв/не прыгает/не плывёт, не `PS_Interact`, AllowWhenTransformed, AllowWithItemInHands, AllowInCombat). Спящих он не обворовывает.
- `TransferAllTo` (Script.dll) пропускает товар торговцев и категории None, Spellbook и Skill; остальное переносится целиком, надетое сначала снимается.

## 2. Как работает мод

В первом кадре `gCSession::Process` (скриптовые DLL грузятся в произвольном порядке) мод ищет в коде QuickLoot:

| Что | Шаблон байтов |
|-----|---------------|
| переключатель автолута (только для лога) | `80 3D <flag> 00  C6 05 <x> 01  0F 94 05 <flag>` |
| флаги QuickLootSteal и «в бою» | `80 3D <steal> 00  74 xx  68 <"Perk_MasterThief">` … `83 F8 03  75 xx  80 3D <combat> 00` |
| функция автолута | `55 8B EC 81 EC <frame>  80 3D <combat> 00  53 56 57` |

Каждый шаблон должен совпасть ровно один раз, иначе мод ничего не делает. Функция автолута перехватывается (`mCFunctionHook`, thiscall: сущность в фокусе в ecx). После оригинала, не чаще раза в 200 мс, мод применяет ручную кражу QuickLoot ко всем спящим NPC в радиусе 7,5 м при прямой видимости. Строка лога `state:` пишет QuickLootSteal / бой / крадётся / перк при каждом изменении.

### KeepTimeMultiplier

`Script_TimeMultiplier.dll` хранит «ускорение включено» в одном байте (клавиша F его переключает). Его покадровое обновление насовсем обнуляет байт, если `IsMenuOpen`, `IsAnyPageOpen` или `gCInfoManager_PS::m_bIsRunning` (+0x14). Менеджер инфо запускает и короткие реплики NPC, и квестовые триггеры (в тесте: `TR_PlayerLootHammerSmith` после кражи у кузнеца), поэтому ускорение выключалось после кражи, хотя диалога на экране не было.

Мод находит обновление по `A0 <on> 84 C0 74 xx 32 C0 A2 <on>` (код «если включено — выключить») и ближайшему `55 8B EC 83 E4 F8` перед ним и перехватывает его. Переход 1 → 0 *внутри* обновления — это выключение самим TimeMultiplier (F переключает в другой функции). Мод пишет причину в лог и, если шло инфо или мод обворовал кого-то за последние 3 с и меню не открыто, возвращает байт в 1, как только нет ни инфо, ни страницы. Выключения меню / одной страницей и клавиша F не трогаются.

### Страница в меню скриптов (F10)

Как в других модах автора: `ScriptsMenuApi.h`, `RegisterScriptMenu`. Два флага (`Enabled`, `KeepTimeMultiplier`) принимаются каждый кадр; Save записывает два ключа `[Main]` через `WritePrivateProfileString` (комментарии сохраняются).

## 3. Сборка из исходников

Нужно: Windows, Visual Studio 2022 Build Tools (нагрузка «Разработка классических приложений на C++», MSVC v143, Windows SDK), CMake 3.16+ (входит в Build Tools), git.

```powershell
git clone https://github.com/georgeto/gothic3sdk
cd gothic3sdk
git checkout 90bfd344de4510dda7ac9da7461cc7f1eac911f7
cd ..
```

Положите папку `Source` рядом (`<папка>\AutoSteal\mod`, `<папка>\AutoSteal\tests`) и укажите путь к SDK (`G3SDK_DIR`, по умолчанию `../../EscEndDialog/gothic3sdk`):

```powershell
cmake -S AutoSteal\mod -B AutoSteal\mod\build -A Win32 -DG3SDK_DIR="C:/path/gothic3sdk"
cmake --build AutoSteal\mod\build --config Release
```

Результат: `mod\build\Release\Script_AutoSteal.dll`. При первой настройке CMake скачивает зависимости SDK с GitHub. Сборка обязательно 32-битная (`-A Win32`).

## 4. Тесты

- `tests\Test-AutoSteal.ps1`: статический тест, только чтение. Делает те же поиски байтов в установленных QuickLoot и TimeMultiplier, проверяет экспорты Script.dll / Game.dll, которые импортирует мод, установку и ini.
  ```powershell
  powershell -ExecutionPolicy Bypass -File tests\Test-AutoSteal.ps1 -GameDir "C:\Games\Gothic 3"
  ```
- `tests\README.md`: чек-лист проверки в игре.

## 5. Файлы исходников

| Файл | Назначение |
|------|------------|
| `mod\Script_AutoSteal.cpp` | мод: поиск QuickLoot/TimeMultiplier, перехваты, кража, настройки, страница F10, отладка, лог |
| `mod\ScriptsMenuApi.h` | интерфейс Script_ScriptsMenu.dll |
| `mod\Version.h`, `mod\Script_AutoSteal.rc` | версия и ресурс VERSIONINFO |
| `mod\CMakeLists.txt` | сборка |
| `tests\` | статический тест, чек-лист |
| `package\` | тексты и `build-release.ps1` |
