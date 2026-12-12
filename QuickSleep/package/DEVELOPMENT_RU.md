# QuickSleep: как разрабатывался мод и как его собрать

## 1. Как игра делает сон (исследование)

**Гипотеза из файлов игры.** В `Game.dll` нет отдельного окна сна (среди RTTI-классов `gCHUDPage…` нет ничего про сон). Зато в `stringtable.ini` есть пункты `INFO_FILLERX2…` «Спать до следующего утра / до полудня / до следующего вечера / до полуночи». Значит, меню сна — это обычный диалог, а его пункты — записи `gCInfo_PS`.

**Отладочная DLL** (`Source\diag\Script_QuickSleepDiag.cpp`). Она ничего не меняет в игре: каждый перехват пишет лог и вызывает оригинал. Перехвачены экспорты `gCInfoManager_PS` (`StartInfoManager`, `ShowDialogManager`, `HideDialogManager`, `ExecuteDialogInfo`, `OnInfoScriptStarted/Finished`, `OnCommandCompleted`, `EndInfoManager`, `OnEndInfoManager`) и `gCScriptAdmin::CallScript/CallScriptFromScript`. При каждом показе меню она выводит все пункты: имя, владелец, тип, строки скрипта; и время на игровых часах.

**Что показал лог** (одна кровать, четыре сна подряд):

```
StartInfoManager self='PC_Hero' other='G3_Object_Interact_Bed_01'
ShowDialogManager (menu shown)
  [0] name='FILLERX293' owner='G3_Object_Interact_Bed_01' text='Спать до следующего утра'
        line 1: cmd='Sleep' e1='player' id1='8'
  [1] FILLERX294 'Спать до полудня'          -> Sleep player 12
  [2] FILLERX295 'Спать до следующего вечера' -> Sleep player 20
  [3] FILLERX296 'Спать до полуночи'          -> Sleep player 0
  [4] BPANKRATZ30 'Закончить' (owner PC_Hero, condType=51 End)
ExecuteDialogInfo  FILLERX293
OnEndInfoManager (dialog closed)   clock: day 31 08:56 -> day 32 08:00
```

Выводы:
- Кровать — это собеседник в диалоге (объект без NPC-свойств). Пункты сна принадлежат ей самой.
- `Sleep` — встроенная команда info-скрипта: она сразу переводит часы, после чего игра сама закрывает диалог. Скрипты Script_Game.dll (`PlayerSleep` и др.) в этом не участвуют.
- Щелчок мышью по пункту — это вызов `gCInfoManager_PS::ExecuteDialogInfo(info)`. Это было выяснено ещё при разработке EscEndDialog: путь щелчка в `gCHUDListCtrlDialog` заканчивается именно этим вызовом.
- В игре шесть объектов кроватей `G3_Object_Interact_Bed_01…06`, у каждого свой набор из четырёх пунктов. Все они описаны в базовом `Data\Infos.pak`.

## 2. Как работает мод

Перехвачены три экспорта Game.dll (хуки `mCFunctionHook` из Gothic 3 SDK):

1. **`StartInfoManager`**: начался новый диалог, состояние сбрасывается.
2. **`ShowDialogManager`** (после оригинала): если собеседник не NPC и среди пунктов меню есть пункт, принадлежащий этому собеседнику, со строкой скрипта `Sleep player <SleepUntil>`, этот пункт запоминается. Если в этот момент зажата клавиша обхода (Shift), мод ничего не делает.
3. **`OnProcess`** (на следующем кадре): если диалог всё ещё идёт, скрипт не занят и пункт всё ещё в меню, вызывается `ExecuteDialogInfo(пункт)`.

Почему выбор делается на следующем кадре. Меню показывается изнутри `StartInfoManager`, и диалог в этот момент ещё не до конца открыт. Если сразу выполнить пункт (сон → `EndInfoManager`), диалог закроется посреди собственного открытия. Щелчок мышью тоже приходит позже, из обработки сообщений окна.

Меры защиты:
- Используются только экспорты по имени, «сырых» адресов нет. Если экспорт не найден или перехват не встал, мод выключается (`install: FAILED`), а уже поставленные перехваты только вызывают оригинал.
- Мод выбирает пункт не больше одного раза за диалог, поэтому зациклиться он не может.
- Если пункт не найден, не прочитался (чтение обёрнуто в SEH) или исчез из меню, остаётся обычное меню.
- Самопроверка: при установке мод пишет в лог, если функцию уже перехватил кто-то другой. При первом меню кровати проверяет, не перехватил ли её кто-то после него (`selfcheck:`).

Логика распознавания (без SDK) вынесена в `QuickSleepLogic.h`, и её проверяет модульный тест.

### Страница в меню скриптов (F10), с версии 1.2.0

`Script_ScriptsMenu.dll` (оверлей на ImGui, документации нет) используется через интерфейс, восстановленный для EscEndDialog: `ScriptsMenuApi.h`, экспорт `RegisterScriptMenu(SScriptMenu const *)`, при выгрузке `UnregisterScriptMenu(имя)`. Меню меняет значения прямо в памяти мода, а кнопка Save вызывает функцию мода без аргументов.

- Регистрация в `ScriptInit`, только после успешной установки перехватов и только если есть `scripts\Script_ScriptsMenu.dll`. Скрипты грузятся по алфавиту, поэтому сначала вызывается `GetScriptAdmin().LoadScriptDLL("Script_ScriptsMenu.dll")`, как в ItemMap и EscEndDialog.
- Настройки используются только при показе меню диалога, поэтому перехват `ShowDialogManager` прямо там забирает значения из меню (`SyncMenuSettings`). Отсюда каждое изменение действует со следующего щелчка по кровати без перезапуска, и отдельный компонент «каждый кадр» не нужен.
- Типы: `Enabled` — bool; `SleepUntil` — поле int с шагом 0 (число вводится, нет кнопок +/-, которые проходили бы через недопустимые часы); `BypassKey` — int 0/1/2 с шагом 1. Типа «список» в меню нет. Четыре bool для часа отвергнуты: меню не умеет снимать остальные галочки, а мод видит значения только при следующем щелчке по кровати. Тип «клавиша» отвергнут: он ловит `WM_KEYDOWN`, а Alt посылает только `WM_SYSKEYDOWN`.
- Недопустимые значения: час → 8, номер клавиши → 0 (Shift), с записью в лог; поле в меню исправляется.
- Save: `WritePrivateProfileString` для трёх ключей `[Main]`. Функция заменяет только строки `ключ=значение`, комментарии остаются (это проверяет модульный тест).
- Подписи на ASCII: в DLL меню есть только встроенный шрифт ImGui ProggyClean (файлы шрифтов не загружаются), а в нём нет кириллицы.
- Часть без SDK — `QuickSleepMenu.h` (страница, проверка значений, запись ini). Её проверяет модульный тест, вместе с размерами структур 0x1C/0x10.

## 3. Сборка из исходников

Нужно: Windows, Visual Studio 2022 Build Tools (рабочая нагрузка «Разработка классических приложений на C++», MSVC v143, Windows SDK), CMake 3.16+ (входит в Build Tools), git.

```powershell
git clone https://github.com/georgeto/gothic3sdk
cd gothic3sdk
git checkout 90bfd344de4510dda7ac9da7461cc7f1eac911f7
cd ..
```

Положите папку `Source` рядом так, чтобы получилось:

```
<папка>\gothic3sdk\
<папка>\QuickSleep\mod\        (из Source\mod)
<папка>\QuickSleep\tests\      (из Source\tests)
<папка>\QuickSleep\diag\       (из Source\diag, необязательно)
```

и укажите путь к SDK в `mod\CMakeLists.txt` (переменная `G3SDK_DIR`, по умолчанию `../../EscEndDialog/gothic3sdk`), например:

```powershell
cmake -S QuickSleep\mod -B QuickSleep\mod\build -A Win32 -DG3SDK_DIR="C:/path/gothic3sdk"
cmake --build QuickSleep\mod\build --config Release
```

Результат: `mod\build\Release\Script_QuickSleep.dll` и `mod\build\tests\Release\QuickSleep_UnitTest.exe`.
При первой настройке CMake скачает зависимости SDK с GitHub (AsmJit, AsmTK, diStorm, EASTL, EABase; версии зафиксированы в SDK). Сборка обязательно 32-битная (`-A Win32`): Gothic 3 — 32-битная игра.

## 4. Тесты

- `QuickSleep_UnitTest.exe` — модульный тест логики распознавания на реальных строках из лога и страницы F10 (размеры структур меню, проверка значений, запись в образец ini рядом с exe). Код возврата равен числу ошибок.
- `tests\Test-QuickSleep.ps1` — статический тест установки и конфликтов. Он только читает файлы: проверяет экспорты Game.dll и то, что перехватываемые функции не изменены на диске; что ни один архив мода не переопределяет пункты кроватей; что не стоит мод ограничения сна. Ещё он проверяет другие `scripts\*.dll`, `*.asi` и DLL-прокси: не ссылаются ли они на перехватываемые функции по имени или по адресу.
  ```powershell
  powershell -ExecutionPolicy Bypass -File tests\Test-QuickSleep.ps1 -GameDir "C:\Games\Gothic 3"
  ```
- `tests\README.md` — чек-лист ручной проверки в игре (22 пункта).

## 5. Структура исходников

| Файл | Назначение |
|------|------------|
| `mod\Script_QuickSleep.cpp` | мод: перехваты, распознавание меню кровати, настройки, лог, самопроверка |
| `mod\QuickSleepLogic.h` | логика без SDK (общая с модульным тестом) |
| `mod\QuickSleepMenu.h` | часть страницы F10 без SDK: пункты меню, проверка значений, запись ini |
| `mod\ScriptsMenuApi.h` | интерфейс Script_ScriptsMenu.dll (при разработке общий файл из `EscEndDialog\mod`; если копия лежит рядом с `CMakeLists.txt`, CMake берёт её) |
| `mod\Version.h`, `mod\Script_QuickSleep.rc` | версия и ресурс VERSIONINFO |
| `mod\CMakeLists.txt` | сборка мода и модульного теста |
| `diag\` | отладочная DLL, с помощью которой исследовался сон (только лог) |
| `tests\` | модульный тест, статический тест конфликтов, чек-лист |
