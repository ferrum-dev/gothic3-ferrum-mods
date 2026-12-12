# EscEndDialog: как разрабатывался и как собрать

*English version: `DEVELOPMENT.md`.*

## 0. С какой Game.dll работает мод

Мод использует **внутренний код** `Game.dll`, который не экспортируется. Исследован и проверен он на Community Patch 1.75.14, версия файла 1.75.20108.14 от 15.01.2022 (SHA-256 `4728A47B244ADCB0EA2EC3501DB04994909DCFCFF338C7B8075F2B68DD8D6E00`). Адреса ниже относятся к этому файлу.

В версии 1.0.0 эти адреса были константами. **С версии 1.1.0 мод ищет их при запуске** (`mod\EscEndDialogLocate.h`). Если обновление игры только сдвинуло код, новая сборка мода не нужна:
1. Таблицы виртуальных функций `gCHUDViewDialog2` и `gCHUDListCtrlDialog` ищутся по RTTI-именам: дескриптор типа `.?AV<имя>@@` → complete object locator со смещением 0 → таблица, которая на него ссылается.
2. Обработчик ESC — единственный слот таблицы `gCHUDViewDialog2`, код которого выглядит так: `push edi / lea edi,[ecx+XX] / call F / mov al,1 / pop edi / ret`. При этом функция `F` сравнивает `[info+28h]` (`ConditionType`) с `33h` и `35h` и использует `CFFGFCListCtrl::GetItemCount`, `GetItemData` и `SetSelectionMark` (проверяется по **именам импорта** из `GFC.dll`). Из `XX` берётся смещение списка внутри окна.
3. Путь щелчка — единственный слот таблицы `gCHUDListCtrlDialog` с кодом `mov eax,[esp+4] / test / je / mov ecx,[ecx+XX] / test / je / mov [esp+4],eax / jmp E`. Здесь `E` обязательно должна быть **экспортируемой** функцией `gCInfoManager_PS::ExecuteDialogInfo`.

Если что-то не нашлось или нашлось больше одного раза, это ошибка: **ничего не меняется**, а причина пишется в `EscEndDialog.log`. Поэтому если код диалогов переписан, смещение `ConditionType` изменилось или другой мод уже заменил обработчик ESC, мод отключается, а не гадает. По логу видно, совпало ли найденное с CP 1.75.14 (`locate: same layout ...`) или нет (`locate: layout differs ...`).

На CP 1.75.14 поиск находит: таблицу окна `0x2D0474`, слот `+0x10C` → `0x808B0`, поиск пункта выхода `0x9EE40`, список по адресу `this+0x10`; таблицу списка `0x2D5E14`, слот `+0x108` → `0x9EE20`; `ExecuteDialogInfo` `0x1CCE40`. Это те же константы, что были в 1.0.0.

## 1. Как игра обрабатывает ESC в диалоге (исследование)

**Исходная ситуация.** В игре ESC переводит выделение на «Закончить», но не выбирает этот пункт. Enter ничего не делает, работает только щелчок мышью. В Community Patch 1.5 убрали старое завершение диалога клавишей Backspace, но это был принудительный обрыв, а не пункт «Закончить». Поэтому цель была именно *выбрать штатный пункт*, а не оборвать диалог.

**Первая догадка оказалась неверной.** В SDK есть `gCDialogManagerCtrl` с методами `OnKeyDownList` (обрабатывает только Enter) и `DoSelectEntry(int)`. Дизассемблер (`dumpbin /disasm Game.dll`) показал, что `DoSelectEntry` делает то же, что щелчок мышью: `gCInfoManager_PS::ExecuteDialogInfo(infos[i])`. Но тогда Enter должен был работать, а в игре он не работает. Противоречие.

**Отладочная DLL v1** (только лог, каждый перехват вызывает оригинал) перехватывала `gCDialogManagerCtrl::OnKeyDownList/Process/DoSelectEntry` и `ExecuteDialogInfo`. Сработал только `ExecuteDialogInfo` (щелчки мышью по «Закончить»), а `gCDialogManagerCtrl` **не вызывался ни разу**. Значит, меню реплик рисует не он. Пункт «Закончить» оказался обычной записью `gCInfo_PS` с именем `BPANKRATZ30`. `ExecuteDialogInfo` вызывается из Game+`0x9EE20`. Это метод внутреннего класса `gCHUDListCtrlDialog` (vtable `0x2D5E14`, наследник `CFFGFCListCtrl`). Его обработчик уведомлений `0x9EE00` реагирует только на `LVN_ITEMACTIVATE` (-114) и передаёт `gCInfo_PS*` из lParam строки.

**Отладочная DLL v2** (`Source\diag\Script_EscEndDialogDiag.cpp`) перехватывала уведомления и активацию списка, `CFFGFCDialog/View/Wnd::WindowProc` (клавиатура, фокус, `WM_COMMAND`, `WM_NOTIFY`), `OnOK/OnCancel`, `CFFGFCListCtrl::SetSelectionMark` и `ExecuteDialogInfo`. Результат: ESC (`VK 0x1B`) приходит в окна `gCHUDPageDialog2` и `gCHUDDialogMain2`. На **отпускание** клавиши игра вызывает `SetSelectionMark(строка)` у `gCHUDListCtrlDialog`: это и есть «выделение перескакивает на Закончить». Enter тоже приходит, но его никто не обрабатывает.

**Внутренняя v1 мода** пыталась запомнить строку, которую игра выделяет, пока `gCHUDPageDialog2::WindowProc` обрабатывает ESC, и выполнить её после. Это **не сработало**: функцию выделения игра вызывает не изнутри этого WindowProc.

**Настоящий обработчик ESC** нашёлся в дизассемблере по тому, кто здесь вызывает `SetSelectionMark`. Это виртуальный метод `gCHUDViewDialog2`: vtable по RVA `0x2D0474`, **слот `+0x10C`**, код по адресу `0x808B0`:

```
push edi
lea  edi,[ecx+10h]      ; список реплик (gCHUDListCtrlDialog) по адресу this+0x10
call Game+0x9EE40       ; найти пункт выхода и выделить его
mov  al,1
```

`Game+0x9EE40` перебирает строки списка (`GetItemData(i)` = `gCInfo_PS*`) и выделяет первый пункт, у которого `ConditionType` (`[info+0x28]`) равен 51 (End), 52 (Back) или 53 (BackPrevLevel). То есть игра сама знает нужный пункт, просто никогда его не выполняет.

## 2. Как работает мод

1. При запуске (`ScriptInit`) мод читает `Ini\EscEndDialog.ini`, находит код, как описано в разделе 0, и заменяет **один указатель**: слот `gCHUDViewDialog2 +0x10C` начинает указывать на обёртку мода. Страница памяти открывается на запись через `VirtualProtect` только на время этой записи, затем защита возвращается. Байты кода не меняются.
2. На ESC обёртка вызывает оригинальный обработчик (игра, как обычно, выделяет пункт выхода), затем:
   - проверяет, что по адресу `this+0x10` действительно лежит `gCHUDListCtrlDialog` (сравнивает vtable);
   - читает выделенную строку (`CFFGFCListCtrl::GetSelectionMark`) и её `gCInfo_PS*` (`GetItemData`);
   - `End` (51) выполняет. `Back`/`BackPrevLevel` (52/53) выполняет, если `EscInSubmenu=true`, иначе оставляет выделенным. Всё остальное не трогает;
   - «выполнить» значит вызвать Game+`0x9EE20(info)`, **тот же метод, которым заканчивается щелчок мышью**, а он вызывает `ExecuteDialogInfo`. Своей логики мод сюда не добавляет, поэтому скрипты диалогов работают в точности как при щелчке мышью.
3. **Самопроверка** при первом ESC (к этому моменту все остальные скриптовые DLL уже поставили свои патчи). `SelfCheck.h` сравнивает `Game.dll` и `GFC.dll` в памяти с файлами на диске. Он строит образ так, как это делает загрузчик (секции плюс перемещения HIGHLOW из `.reloc`), пропускает таблицу импорта и `.data` и пишет в лог каждый изменённый участок: `own patch` (собственный слот мода), `modified by another mod` (норма) или `! CONFLICT` (участок пересекается с кодом или таблицами, на которые опирается мод). Память он только читает.

4. **Клавиша выхода (`ExitHotkey`, с версии 1.2.0).** Другие скриптовые моды (ItemMap, QuickLoot, TimeMultiplier, eCDELocator, G3Fixes, DialogueSkipper) читают клавиши через движок, а не через сообщения Windows. Имя клавиши они переводят в код функцией `eCKeyboard::GetKeyByName`, а нажатие проверяют через `eCKeyboard::KeyPressed` / `eCMouse::ButtonPressed`, опрашивая их из своего компонента движка. EscEndDialog делает так же. Компонент `mCEscEndDialogHotkey` (наследник `eCEngineComponentBase`; создаётся через систему свойств и регистрируется в `eCModuleAdmin`, как в примере SDK `Script_RemoteControl`) проверяет клавишу каждый кадр. Если клавишу отпустили, когда `gCGUIManager::GetActivePage()` равно `gEGamePage_Dialog` или `gEGamePage_Trade` (в торговле ESC закрывает окно торговли), он вызывает `gCGUIManager::HandleMessage(WM_KEYUP, VK_ESCAPE, ...)`. По дизассемблеру это штатный путь ESC для страниц интерфейса (Game+`0x7DE21`: `cmp [wParam],1Bh`, затем ESC обрабатывает открытая страница), так что дальше работает уже проверенный путь ESC из шага 2. Используются только экспортируемые функции. Имя клавиши проверяется обратным преобразованием (`GetKeyName(GetKeyByName(имя)) == имя`). `MOUSE LEFT/RIGHT` не принимаются. При другой клавише настоящий ESC должен работать как без мода. Поэтому перед тем как передать ESC в диалоге, мод ставит метку (`SHotkeyPending`), а обёртка ESC её забирает и только тогда выполняет пункт; без метки она лишь даёт игре выделить его. По логу обработчик вызывается внутри `HandleMessage` (в ту же секунду), окно 0,5 с нужно только на случай отложенного вызова.

5. **Меню в игре (с версии 1.3.0).** В `ScriptsMenuApi.h` описан недокументированный интерфейс Script_ScriptsMenu.dll. Он восстановлен по дизассемблеру и по тому, как его используют TimeMultiplier и ItemMap: экспорт `RegisterScriptMenu(SScriptMenu const*)` (__stdcall) принимает `{имя, обработчик Save, переменные, их число}`; каждая переменная — `{подпись, тип, указатель на значение, min, max, шаг, группа}` (0x1C байт; типы: 0 bool, 1 int, 2 float, 3 клавиша = код клавиши движка). Меню меняет значения напрямую и вызывает обработчик по кнопке «Save». Как и ItemMap, мод сначала вызывает `GetScriptAdmin().LoadScriptDLL("Script_ScriptsMenu.dll")` (скрипты грузятся по алфавиту), но только если этот файл есть. Компонент движка каждый кадр применяет значения меню, при выгрузке вызывается `UnregisterScriptMenu`.

Логика настроек и решения, что делать на ESC, вынесена в `EscEndDialogLogic.h` без SDK и покрыта модульным тестом.

## 3. Сборка из исходников

Нужно: Windows, Visual Studio 2022 Build Tools (рабочая нагрузка «Разработка классических приложений на C++», MSVC v143, Windows SDK), CMake 3.16+ (входит в Build Tools), git.

Из папки `Source`:

```powershell
git clone https://github.com/georgeto/gothic3sdk
git -C gothic3sdk checkout 90bfd344de4510dda7ac9da7461cc7f1eac911f7
cmake -S mod -B mod\build -A Win32
cmake --build mod\build --config Release
```

SDK может лежать и в другом месте: `-DG3SDK_DIR="C:/путь/gothic3sdk"`. По умолчанию это папка `gothic3sdk` рядом с `mod`.
Результат: `mod\build\Release\Script_EscEndDialog.dll`, `mod\build\tests\Release\EscEndDialog_LogicTest.exe`, `EscEndDialog_LocateTest.exe` и `EscEndDialog_UnitTest.exe`.
При первой настройке CMake скачивает с GitHub закреплённые в SDK зависимости (AsmJit, AsmTK, diStorm, EASTL, EABase). Сборка должна быть 32-битной (`-A Win32`): Gothic 3 — 32-битная игра.

Пересборка без интернета, если зависимости уже скачаны: добавьте `-DFETCHCONTENT_FULLY_DISCONNECTED=ON -DFETCHCONTENT_SOURCE_DIR_ASMTK=<build>\_deps\asmtk-src -DFETCHCONTENT_SOURCE_DIR_EABASE=<build>\_deps\eabase-src -DFETCHCONTENT_SOURCE_DIR_EASTL=<build>\_deps\eastl-src`.

Отладочная DLL собирается так же: `cmake -S diag -B diag\build -A Win32`.

## 4. Тесты

- `EscEndDialog_LogicTest.exe`: разбор настроек и решение на ESC (End/Back/прочее, `EscInSubmenu`). Код выхода равен числу ошибок.
- `EscEndDialog_LocateTest.exe <путь\Game.dll>`: поиск адресов в файле `Game.dll`. Файл читается в память, ничего не загружается и не выполняется. Тест проверяет результат, совпадение результата после перемещения на другой базовый адрес и то, что обработчик в другом слоте таблицы всё равно находится. Ещё он проверяет, что поиск отказывается работать, если изменён код или RTTI-имя, переход ведёт не туда, есть слот-дубликат или нет экспорта. С `--print` тест только печатает найденное (это использует статический тест).
- `EscEndDialog_UnitTest.exe <временная папка>`: модульный тест самопроверки на системной `version.dll`. Сравнивает DLL с её файлом и с изменённой копией во временной папке, память только читает.
- `tests\Test-EscEndDialog.ps1`: статический тест установки и конфликтов, только чтение. Запускает тот же поиск адресов (через `EscEndDialog_LocateTest.exe --print`, а если он не собран, берёт адреса CP 1.75.14), перепроверяет Game.dll (RTTI, слоты, байты, экспорт), экспорты GFC, установленную DLL и её версию, `Ini\EscEndDialog.ini`, а также другие `scripts\*.dll`, `*.asi` и прокси-DLL, которые ссылаются на те же адреса или функции.
  ```powershell
  powershell -ExecutionPolicy Bypass -File tests\Test-EscEndDialog.ps1 -GameDir "C:\Games\Gothic 3"
  ```
- `tests\README.md`: чек-лист проверки в игре.

## 5. Состав исходников

| Файл | Назначение |
|------|------------|
| `mod\Script_EscEndDialog.cpp` | мод: проверки, замена слота vtable, обёртка ESC, настройки, лог |
| `mod\EscEndDialogLocate.h` | поиск кода игры без SDK (RTTI, шаблоны кода, импорт и экспорт) |
| `mod\ScriptsMenuApi.h` | интерфейс Script_ScriptsMenu.dll (меню F10 в игре) |
| `mod\EscEndDialogLogic.h` | логика настроек и решения без SDK (общая с модульным тестом) |
| `mod\SelfCheck.h` | самопроверка конфликтов во время работы (память против файла) |
| `mod\Version.h`, `mod\Script_EscEndDialog.rc` | версия и ресурс VERSIONINFO |
| `mod\CMakeLists.txt` | сборка мода и модульных тестов |
| `diag\` | отладочная DLL v2, с помощью которой шло исследование (только лог) |
| `tests\` | модульные тесты, статический тест конфликтов, чек-лист |
| `package\` | тексты, файлы для Union+ и `build-release.ps1`, который собирает релиз |

Релиз: `powershell -ExecutionPolicy Bypass -File package\build-release.ps1 -Author "ник"`.
