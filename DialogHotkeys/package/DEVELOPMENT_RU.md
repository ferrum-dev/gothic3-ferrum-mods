# DialogHotkeys: как разрабатывался мод и как его собрать

## 1. Как устроено меню реплик (исследование)

Многое было уже известно по EscEndDialog и QuickSleep:
- меню реплик показывает `gCInfoManager_PS::ShowDialogManager`, а на экране это список `gCHUDListCtrlDialog` (класс GFC `CFFGFCListCtrl`), у каждой строки которого в данных лежит `gCInfo_PS*`;
- щелчок мышью по строке заканчивается вызовом `gCInfoManager_PS::ExecuteDialogInfo(info)`;
- клавиши, назначенные через ввод движка (`eCKeyboard::KeyPressed`), доходят до модов во время диалога (DialogueSkipper, ExitHotkey в EscEndDialog).

Неизвестным было одно: совпадает ли порядок строк на экране с порядком `GetAvailableInfo(i)`. Игра могла сортировать или фильтровать пункты.

**Отладочная DLL** (`Source\diag\Script_DialogHotkeysDiag.cpp`). Она ничего не меняет в игре. Список диалога находится по RTTI (тот же поиск, что в EscEndDialog: `EscEndDialogLocate.h`), его объект ловится перехватом экспортов GFC.dll `CFFGFCListCtrl::InsertItem`/`DeleteAllItems` с отбором по vtable. При каждом показе меню и при каждом нажатии цифры в лог пишутся обе последовательности: строки на экране (`GetItemCount`/`GetItemData`) и `GetAvailableInfo`.

**Что показал лог** (кузнец, главное меню, подменю обучения, возврат):

```
available: count=3                        rows: count=3
  avail 0  SKALVERAM31044 'Расскажи мне…'   row 0  SKALVERAM31044
  avail 1  FILLER27 'Покажи мне свой товар' row 1  FILLER27
  avail 2  BPANKRATZ30 'Закончить'          row 2  BPANKRATZ30
подменю:
  avail 0  SKALVERAM31095 'Как заточить клинок? (10 Оч. обучения, 1500 золота)'   row 0 то же
  avail 1  SKALVERAM31048 '...назад'                                              row 1 то же
key 1 down in the dialogue (page 6) ...   key 1 down (page 5) - торговля   key 1 down (page -1) - вне диалога
```

Выводы:
- Порядок совпадает во всех меню, значит, мод может обойтись экспортами `GetAvailableInfo` + `ExecuteDialogInfo`, без GFC и без поиска кода.
- Клавиши 1–9 и NUM 1–9 в диалоге видны движку. Игроку быстрые слоты в диалоге не срабатывают, так что «съедать» нажатие не нужно.
- В подменю учителя первая строка — платный урок. Отсюда правило защиты (ниже).

## 2. Как работает мод

Перехвачены пять экспортов Game.dll (хуки `mCFunctionHook` из Gothic 3 SDK):

1. **`StartInfoManager`**: новый диалог. Меню считается закрытым, состояние клавиш при следующем кадре просто считывается (клавиша, зажатая до разговора, не считается).
2. **`ShowDialogManager`** (после оригинала): меню на экране, номер меню увеличивается.
3. **`ExecuteDialogInfo`** (до оригинала): любой выбор — мышью, ESC через EscEndDialog, кроватью через QuickSleep или самим модом — закрывает текущее меню.
4. **`OnEndInfoManager`**: диалог закрыт.
5. **`OnProcess`** (после оригинала, каждый кадр диалога): клавиши читаются через `eCKeyboard::KeyPressed`. Если клавиша N отпущена и сработала по правилу ниже, вызывается `ExecuteDialogInfo(GetAvailableInfo(N-1))`, ровно то же, что щелчок по строке N.

**Правило защиты** (`DialogHotkeysLogic.h`, `SKeyState`): реплика выбирается при отпускании клавиши, только если клавишу нажали, когда меню с тем же номером уже было готово. «Готово» значит: меню показано и с тех пор ничего не выбрано, диалог идёт и не ждёт скрипт, активна страница диалога (`gEGamePage_Dialog`), не открыто меню игры и меню скриптов F10. Если меню исчезло или сменилось, пока клавиша зажата, нажатие пропадает. Поэтому одно нажатие не может выбрать строку в следующем меню (например, урок в подменю).

Меры защиты:
- Только экспорты по имени, «сырых» адресов нет. Если экспорт не найден или перехват не встал, мод выключается (`install: FAILED`), а уже поставленные перехваты только вызывают оригинал.
- Номер больше числа строк ничего не делает.
- Чтение клавиш и вызовы движка обёрнуты в SEH.

### Страница в меню скриптов (F10)

Как у EscEndDialog и QuickSleep: `ScriptsMenuApi.h`, `RegisterScriptMenu`, при выгрузке `UnregisterScriptMenu`. Три bool (`Enabled`, `Keys 1-9`, `Numpad keys NUM 1-9`), значения забираются каждый кадр диалога, Save пишет три ключа `[Main]` через `WritePrivateProfileString` (комментарии остаются). Подписи на ASCII: в шрифте меню нет кириллицы.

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
<папка>\DialogHotkeys\mod\        (из Source\mod)
<папка>\DialogHotkeys\tests\      (из Source\tests)
<папка>\DialogHotkeys\diag\       (из Source\diag, необязательно; нужен ещё EscEndDialog\mod\EscEndDialogLocate.h)
```

и укажите путь к SDK (`G3SDK_DIR`, по умолчанию `../../EscEndDialog/gothic3sdk`):

```powershell
cmake -S DialogHotkeys\mod -B DialogHotkeys\mod\build -A Win32 -DG3SDK_DIR="C:/path/gothic3sdk"
cmake --build DialogHotkeys\mod\build --config Release
```

Результат: `mod\build\Release\Script_DialogHotkeys.dll` и `mod\build\tests\Release\DialogHotkeys_UnitTest.exe`. При первой настройке CMake скачает зависимости SDK с GitHub. Сборка обязательно 32-битная (`-A Win32`).

## 4. Тесты

- `DialogHotkeys_UnitTest.exe` — модульный тест логики: разбор ini, номера клавиш и строк, правило нажатия (в том числе сценарий с платным уроком в подменю). Код возврата равен числу ошибок.
- `tests\Test-DialogHotkeys.ps1` — статический тест установки и конфликтов (только чтение): экспорты Game.dll, перехватываемые функции не изменены на диске, мод установлен, нет остатков отладочной DLL, клавиша выхода EscEndDialog не цифра, другие DLL не ссылаются на те же функции.
  ```powershell
  powershell -ExecutionPolicy Bypass -File tests\Test-DialogHotkeys.ps1 -GameDir "C:\Games\Gothic 3"
  ```
- `tests\README.md` — чек-лист ручной проверки в игре.

## 5. Структура исходников

| Файл | Назначение |
|------|------------|
| `mod\Script_DialogHotkeys.cpp` | мод: перехваты, чтение клавиш, выбор строки, настройки, страница F10, лог |
| `mod\DialogHotkeysLogic.h` | логика без SDK (общая с модульным тестом) |
| `mod\ScriptsMenuApi.h` | интерфейс Script_ScriptsMenu.dll (общий файл из `EscEndDialog\mod`; если копия лежит рядом с `CMakeLists.txt`, CMake берёт её) |
| `mod\Version.h`, `mod\Script_DialogHotkeys.rc` | версия и ресурс VERSIONINFO |
| `mod\CMakeLists.txt` | сборка мода и модульного теста |
| `diag\` | отладочная DLL, с помощью которой проверялся порядок строк (только лог) |
| `tests\` | модульный тест, статический тест, чек-лист |
