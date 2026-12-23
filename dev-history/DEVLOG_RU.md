
## 2026-11-28: подготовка к моду «ESC = Конец разговора»

- Готового мода нет. В Community Patch 1.5 отключили завершение диалога клавишей Backspace (это был принудительный обрыв). Задача: по ESC выбирать штатный пункт «Конец», а не обрывать диалог.
- Пользователь разрешил две загрузки:
  1. `vs_BuildTools.exe` (Visual Studio 2022 Build Tools), 4 474 072 байт, с https://aka.ms/vs/17/release/vs_BuildTools.exe → download.visualstudio.microsoft.com.
     SHA-256 8AAF70D164808D313EE6226AF5D1E3B2DB43C60BE551BFEB2B70CE139D792C37 (совпадает с хешем в URL загрузки), подпись Authenticode Valid (Microsoft Corporation).
     Лежит во временной папке сессии. Запущен с `--passive --wait --norestart --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended`, через UAC.
  2. Gothic 3 SDK: `git clone --depth 1 https://github.com/georgeto/gothic3sdk` → `G3-setup\EscEndDialog\gothic3sdk`, коммит 90bfd344 (2025-11-13). Лицензия GPL-3.0.
- Что нашлось в SDK: класс `gCDialogManagerCtrl` (меню реплик) с методами `OnKeyDownList` (обработка клавиш в списке) и `DoSelectEntry(int)` (выбор пункта). На этом можно сделать мод. Пункт «Конец», похоже, не является обычной записью gCInfo, поэтому его нужно ещё найти.
- Папка игры не менялась.

### Проверка рассуждений (2026-11-28)
- Подтверждено: в `Game.dll` игры (15.01.2022) есть все нужные экспорты `gCDialogManagerCtrl`: `OnKeyDownList`, `DoSelectEntry(int)`, `OnNotifyList`, `Process`, `AddInfo`, `ClearInfos`.
- Подтверждено: в SDK есть механизм хуков (`util/RtPatch/Hook.h`, `mCFunctionHook`) и шаблон мода (`gothic3sdk-examples/Script_ModMe`).
- Не подтверждено: откуда берётся пункт «Конец». В stringtable нет строк «Конец» или «End» для отдельных NPC: есть только `BPANKRATZ31=End/Закончить` и `HUD_Menu_Back=Назад`. Надо смотреть дизассемблером.
- Не подтверждено: доходит ли ESC до списка реплик и что ESC делает в диалоге сейчас. Проверит пользователь в игре.
- Гипотеза: Backspace в оригинальной игре обрабатывался в `OnKeyDownList`, а CP 1.5 этот путь вырезал. Если так, по дизассемблеру будет видно, как движок сам завершает диалог.

### План
0. Проверка в игре (пользователь): что делает ESC во время диалога сейчас и как выглядит последний пункт меню (текст, всегда ли последний).
1. После установки Build Tools: собрать SDK (`cmake -A Win32`) и пример Script_ModMe. Проверить, что игра загружает пустую тестовую DLL.
2. Дизассемблировать (`dumpbin /disasm`) `OnKeyDownList`, `OnNotifyList`, `DoSelectEntry`: какие клавиши обрабатываются, как щелчок мышью выбирает пункт, как найти «Конец».
3. Написать `Script_EscEndDialog.dll`: хук `OnKeyDownList` или `Process`. ESC при открытом меню реплик → `DoSelectEntry(индекс «Конца»)`. Если пункта «Конец» нет, ничего не делать.
4. Установка: бэкап, DLL в `scripts\`, запись в журнал. Откат: удалить DLL.
5. Тест (пользователь): обычный NPC, торговец, учитель, подменю «Назад», сюжетный диалог без «Конца», совместимость с DialogueSkipper.

### Шаг 0, проверка в игре (пользователь, 2026-11-28)
- ESC в диалоге переводит выделение на пункт «Закончить», но не выбирает его. Enter и другие клавиши выделенный пункт тоже не выбирают. Выбрать его можно только мышью.
- Вывод: движок сам находит «Конец» по ESC. Искать его не нужно. Мод должен после ESC выбрать выделенный пункт (как щелчок мышью), например вызвать оригинальный `OnKeyDownList`, затем `DoSelectEntry(текущий индекс)`.
- Текст «Закончить» совпадает со строкой `BPANKRATZ31=End;;…;;Закончить`. Возможно, движок берёт текст пункта из этой записи.

### Шаг 1–2: сборка SDK и дизассемблер (2026-11-28)
- Build Tools 2022 (17.14, MSVC 14.44, CMake, Windows SDK 10.0.26100) установлены, код возврата 0.
- gothic3sdk собран под Win32/Release без ошибок. При настройке CMake сам скачал зависимости с GitHub: asmjit/asmtk, EASTL. Всё лежит в `G3-setup\EscEndDialog\gothic3sdk\build`.
- Дизассемблер `Game.dll` (`dumpbin /disasm`) сохранён в `G3-setup\EscEndDialog\disasm_dialogmgr.txt`. Что выяснилось про `gCDialogManagerCtrl`:
  - `+0xF0`: список `eCListBoxCtrl`, `+0x20C`: массив `gCInfo_PS*` (пункты меню), `+0x218`: `gCInfoManager_PS*`.
  - Щелчок мышью (`OnNotifyList`, код 0x201): `ItemFromPoint` → `IsValidIndex` → `InfoManager->ExecuteDialogInfo(infos[idx])`.
  - `DoSelectEntry(i)`: то же самое, `ExecuteDialogInfo(infos[i])`. Значит, выбор через `DoSelectEntry` равен щелчку мышью.
  - `OnKeyDownList`: обрабатывает только код 0x1C (DIK_RETURN, Enter) и выполняет пункт под курсором (`GetCaretIndex`). ESC здесь не обрабатывается.
  - Противоречие: по коду Enter должен работать, а в игре не работает. Значит, `OnKeyDownList` либо не получает события клавиатуры, либо их раньше перехватывает кто-то другой. ESC тоже обрабатывает не этот код.
- Следующий шаг: отладочная DLL, которая только пишет в лог, какие клавиши приходят в `OnKeyDownList`, какой пункт выделен и какие пункты есть в меню. Поведение игры она не меняет.

### Отладочная DLL (2026-11-28)
- Исходники: `G3-setup\EscEndDialog\diag\` (`Script_EscEndDialogDiag.cpp`, `CMakeLists.txt`). Шаблон взят из gothic3sdk-examples (клон в `G3-setup\EscEndDialog\examples`, коммит 71bc893).
- DLL только пишет лог. Каждый перехват вызывает оригинальную функцию без изменений. Перехватываются:
  `gCDialogManagerCtrl::OnKeyDownList`, `gCDialogManagerCtrl::Process`, `gCDialogManagerCtrl::DoSelectEntry`, `gCInfoManager_PS::ExecuteDialogInfo`.
- Сборка: x86, экспорт `_ScriptInit@0` (как у Script_DialogueSkipper и Script_Subtitles). Зависимости: Engine/Game/SharedBase/KERNEL32/USER32.
- Установлена как НОВЫЙ файл `scripts\Script_EscEndDialogDiag.dll`, 365 568 байт, SHA-256 761DD2C5274A27D4F5D86D6E87AC528D7FCBC1CAED30750E2534EEB874539456. Ничего не перезаписано.
- Лог будет в `<игра>\EscEndDialog_debug.log`.
- Откат: удалить `scripts\Script_EscEndDialogDiag.dll`.

### Результат отладочной DLL v1 (лог: `G3-setup\EscEndDialog\debug_v1.log`)
- Все 4 перехвата установились, но сработал только `ExecuteDialogInfo`: 5 раз, это щелчки мышью по «Закончить». `gCDialogManagerCtrl` (Process/OnKeyDownList) вообще не вызывался. Значит, меню рисует не он.
- Пункт «Закончить» — обычная запись `gCInfo_PS`: name=`BPANKRATZ30`, type=3 (Info), text «Закончить».
- Кто вызывает `ExecuteDialogInfo` в Game.dll: 0x9EE20 (метод внутреннего класса `gCHUDListCtrlDialog`, vtable RVA 0x2D5E14, слот 0x108). Его вызывает обработчик уведомлений 0x9EE00, и только для кода -114 (LVN_ITEMACTIVATE), передавая `lParam` (+0x28) = gCInfo_PS*.
- `CFFGFCDialog::WindowProc` (GFC.dll): WM_COMMAND IDOK → vtable 0x110, IDCANCEL → vtable 0x114.

### Отладочная DLL v2
- Перехватывает (всё только пишет лог и вызывает оригинал): уведомления и активацию `gCHUDListCtrlDialog` (Game+0x9EE00, Game+0x9EE20); `CFFGFCDialog/CFFGFCView/CFFGFCWnd::WindowProc` (только клавиатура, фокус, WM_COMMAND, WM_NOTIFY); `CFFGFCWnd::OnKeyDown`; `CFFGFCDialog::OnOK/OnCancel`; `CFFGFCListCtrl::SetSelectionMark`; `ExecuteDialogInfo`.
- `scripts\Script_EscEndDialogDiag.dll` заменён на v2: 370 176 байт, SHA-256 CC3B56FFFA4E8A4DDF3142A7CD1098AEAAFA290B4849F4D4251BA832C746AB85.
- ⚠️ Ошибка: перед заменой я пытался сохранить v1 в `G3-setup\backup`, но такой папки здесь не было, и копирование не прошло. В итоге v1 перезаписан без бэкапа. Это моя собственная отладочная сборка (SHA-256 761DD2C5…), её результаты уже записаны выше, файлы игры не пострадали. Папку `G3-setup\backup` теперь создал.
- Замечание: бэкапы прошлой работы с DXVK лежат в `<копия игры>\G3-setup\backup`, не в этой папке игры.

### Результат отладочной DLL v2 (лог: `G3-setup\EscEndDialog\debug_v2.log`)
- Нажатие ESC (WM_KEYDOWN/WM_KEYUP, VK 0x1B) получают окно `gCHUDPageDialog2` (vtable Game+0x2D2CDC) и `gCHUDDialogMain2` (Game+0x2D3DDC). На **отпускание** ESC игра вызывает `CFFGFCListCtrl::SetSelectionMark(последняя строка)` у списка реплик `gCHUDListCtrlDialog` (Game+0x2D5E14). Это и есть «выделение переходит на Закончить».
- Enter (VK 0x0D) приходит туда же, но игра ничего с ним не делает. OnOK/OnCancel не вызываются.
- Щелчок мышью: уведомление LVN_ITEMACTIVATE (-114) → метод Game+0x9EE20(info) → `ExecuteDialogInfo`. Пункт «Закончить» = `BPANKRATZ30`.
- Перехват `CFFGFCWnd::OnKeyDown` на самом деле ловил движение мыши (видимо, у функций общий код). Эти записи не учитываем.

### Мод Script_EscEndDialog.dll (2026-11-28)
- Исходники: `G3-setup\EscEndDialog\mod\Script_EscEndDialog.cpp`.
- Как работает: пока игра обрабатывает отпускание ESC в `gCHUDPageDialog2`, мод запоминает строку, которую игра выделяет через `SetSelectionMark`. Когда игра закончила обработку клавиши, мод проверяет: выделение всё ещё на этой строке, а сама строка — пункт `BPANKRATZ30`. Только тогда он вызывает тот же метод Game+0x9EE20, что и щелчок мышью. Во всех остальных случаях не делает ничего.
- Защита: при запуске мод сверяет RTTI-имена обоих классов и первые байты метода Game+0x9EE20. При любом несовпадении (другая версия Game.dll) перехваты не ставятся.
- Отладочная DLL v2 убрана из `scripts\` → `G3-setup\backup\Script_EscEndDialogDiag.v2.dll`.
- Установлен НОВЫЙ файл `scripts\Script_EscEndDialog.dll`, 356 352 байт, SHA-256 C9B22EEDCA0A2701140E89FCD690A08FD8FB09634D13C24CE5D3852FEB0F05A2.
- Откат: удалить `scripts\Script_EscEndDialog.dll`.

### Мод v1 не сработал → v2 (2026-11-28)
- Пользователь: «не работает». Причина: функцию, которая выделяет пункт выхода, игра вызывает не изнутри `gCHUDPageDialog2::WindowProc`, поэтому счётчик вложенности в v1 никогда не срабатывал.
- Что нашлось в дизассемблере: на ESC вызывается виртуальный метод `gCHUDViewDialog2` (vtable Game+0x2D0474, слот +0x10C, код Game+0x808B0). Он вызывает Game+0x9EE40: тот перебирает строки списка (`this+0x10`, `gCHUDListCtrlDialog`) и выделяет первую, у которой `gCInfo_PS::ConditionType` равен End (51), Back (52) или BackPrevLevel (53).
- v2: подменён один указатель в vtable `gCHUDViewDialog2` (слот +0x10C). Обёртка вызывает оригинал, затем берёт выделенную строку и, если её тип End/Back/BackPrevLevel, вызывает Game+0x9EE20, то есть путь щелчка мышью.
  Значит, в подменю ESC выполнит «Назад» (так задумала сама игра), а в главном меню — «Закончить».
- Проверки перед установкой патча: RTTI обоих классов, байты обеих функций, слот vtable указывает на Game+0x808B0. Если что-то не совпало, ничего не меняется (причина пишется в лог).
- Лог мода: `<игра>\EscEndDialog.log`. Пишется результат установки и каждое срабатывание ESC.
- v1 сохранён: `G3-setup\backup\Script_EscEndDialog.v1.dll`. Установлен v2: `scripts\Script_EscEndDialog.dll`, 129 536 байт, SHA-256 90E225D584B93B3296A8C58BBE824316061CD8D61409ED6946FD1A0E9B4AACF8.

### Итог: мод работает (2026-11-28)
- Пользователь проверил в игре: ESC закрывает разговор.
- `EscEndDialog.log`: `install: ok`, затем 6 срабатываний ESC. Каждый раз выполнялся пункт `BPANKRATZ30` (condType=51, End), в строках 1, 2 и 3. Значит, пункт находится по типу, а не по позиции.
- Установлено: `scripts\Script_EscEndDialog.dll` (v2). Исходники: `G3-setup\EscEndDialog\mod`. Бэкапы v1 и отладочной DLL лежат в `G3-setup\backup`.
- Откат: удалить `scripts\Script_EscEndDialog.dll`.

### Тесты на конфликты (2026-11-29)
- Статический тест `G3-setup\EscEndDialog\tests\Test-EscEndDialog.ps1` (только чтение): 12 PASS, 0 FAIL, 0 WARN. Проверено 41 файл модов и DLL, ни один не трогает код, который использует мод. При первом прогоне было предупреждение про `dbghelp.dll`: это случайное совпадение числа в библиотеке Microsoft. Библиотеки Microsoft теперь пропускаются.
- В мод добавлена самопроверка (`mod\SelfCheck.h`). При первом ESC она сравнивает Game.dll и GFC.dll в памяти с файлами (с учётом перемещений, без IAT) и пишет в `EscEndDialog.log` все чужие патчи. Если какой-то из них касается кода мода, он помечается `! CONFLICT`. Сама самопроверка в память ничего не пишет.
- Исправлена ошибка, найденная при написании теста: свой патч указателя мог отличаться от исходного меньше чем в 4 байтах и тогда считался бы конфликтом. Теперь сравнение идёт по пересечению диапазонов.
- Модульный тест `tests\SelfCheckTest.cpp` → `mod\build\tests\Release\EscEndDialog_UnitTest.exe`: 0 FAIL.
  Первая версия теста меняла байты кода в памяти (VirtualProtect), и антивирус её удалил. Обходить антивирус не стал: тест переписан так, что память только читается, а сравнивается она с изменённой копией файла. Пользователь сам добавил исключение в антивирусе.
- Мод v3 установлен: `scripts\Script_EscEndDialog.dll`, 142 336 байт, SHA-256 0EE9F068D2E8539B91E96C41D46BAF163946E61F5E3E96D49FB908D7DB400123. v2 сохранён в `G3-setup\backup\Script_EscEndDialog.v2.dll`.
- Чек-лист ручной проверки в игре: `G3-setup\EscEndDialog\tests\README.md`.

### Ручная проверка v3 в игре (2026-11-29)
- По словам пользователя, работают: 1, 2, 3, 4, 7, 8, 10, 12. Пункт 4: в подменю ESC возвращает в меню выбора, повторный ESC закрывает диалог. Пункт 5 по сути проверен вместе с 4.
- Пункт 9 проверить нельзя: из-за модов реплики появляются мгновенно. Пункты 6 (сюжетный диалог без «Закончить») и 11 (квестовый NPC с действием после «Закончить») пока не проверены.
- `EscEndDialog.log`: самопроверка `RESULT OK`. В Game.dll 252 участка изменены другими модами, в GFC.dll 1 участок, ни один не касается кода мода. Свой патч слота vtable опознан как `own patch`.
- 15 срабатываний ESC: 14 раз End (`BPANKRATZ30`, condType=51), 1 раз Back (`SKALVERAM31047`, condType=52).

## 2026-11-29: мод «Быстрый сон» (QuickSleep)

Задача: сейчас, чтобы поспать, нужно три щелчка: кровать → «Спать до следующего утра» → «Закончить». Надо сократить до одного.
Папка мода: `G3-setup\QuickSleep`.

### Что выяснилось без игры
- Меню сна — это не отдельное окно, а обычный диалог (в Game.dll нет класса вроде «HUDPageSleep»). Пункты — записи `gCInfo_PS` из stringtable:
  `INFO_FILLERX220060712182500` «Спать до следующего утра», `…182919` «до полудня», `…182954` «до следующего вечера», `…183046` «до полуночи».
  Таких наборов по 4 пункта шесть (`…1825xx`–`…1850xx`). Видимо, у каждого набора свои условия: тип кровати, владелец или время суток.
- В `Script_Game.dll` (CP) есть скрипты `PS_Interact_SleepBed`, `PlayerSleep`, `CanSleep`, `SleepRefuse`. Скорее всего, пункт меню вызывает `PlayerSleep` через команду `RunScript`.
- Мод `S_LimitedSleep` (TRLimitedSleep, «после сна 8 часов нельзя спать») лежит в Union+, но НЕ установлен (его нет в `US.ini`).
- В Game.dll экспортируются нужные методы `gCInfoManager_PS`: `StartInfoManager`, `ShowDialogManager`, `HideDialogManager`, `ExecuteDialogInfo`, `OnInfoScriptStarted/Finished`, `EndInfoManager`, `OnEndInfoManager`, `GetAvailableInfo(Count)`. Значит, мод можно сделать через экспортированные функции, без «сырых» адресов, в отличие от EscEndDialog.

### Отладочная DLL
- Исходники: `G3-setup\QuickSleep\diag\` (`Script_QuickSleepDiag.cpp`, `CMakeLists.txt`). Используется тот же SDK `G3-setup\EscEndDialog\gothic3sdk`.
- Сборка офлайн: `FETCHCONTENT_FULLY_DISCONNECTED=ON`, зависимости берутся из `EscEndDialog\mod\build\_deps`. Из интернета ничего не скачивалось.
- DLL только пишет лог и всегда вызывает оригинальную функцию. Что записывает: начало и конец диалога (с кем), каждый показ меню со всеми пунктами (имя, тип, условие, строки скрипта), выбор пункта, старт и финиш скрипта пункта, вызовы `gCScriptAdmin::CallScript`/`CallScriptFromScript` со «leep»/«Bed»/«Rest» в имени, игровое время на каждом шаге.
- Установлена как НОВЫЙ файл `scripts\Script_QuickSleepDiag.dll`, 376 320 байт, SHA-256 E48B2FEBA6BB37D29403F5331B6957F51CE5262B4DED25679BBB58DDF06BDF56. Ничего не перезаписано.
- Лог: `<игра>\QuickSleep_debug.log`.
- Откат: удалить `scripts\Script_QuickSleepDiag.dll`.
- Решения пользователя: один щелчок по кровати = «Спать до следующего утра», после сна диалог закрывается сам. Щелчок с зажатым Shift открывает обычное меню, как без мода.
- Следующий шаг (пользователь): в игре поспать на кровати обычным способом. Один раз до утра, один раз до другого времени, плюс по возможности спальник или подстилка на земле. Лог `QuickSleep_debug.log` мне передавать не нужно, я прочитаю его сам.
- Поправка пользователя: щелчков на самом деле два: кровать и время. После сна диалог закрывается сам, «Закончить» нажимать не нужно. Значит, мод должен только при открытии меню кровати сам выбирать «Спать до следующего утра». Автовыход не нужен.

### Результат отладочной DLL v1 (лог: `G3-setup\QuickSleep\debug_v1.log`)
- Щелчок по кровати: `StartInfoManager(PC_Hero, G3_Object_Interact_Bed_01)` → `ShowDialogManager`. В меню 5 пунктов, все принадлежат объекту кровати (folder `Interacts/`, permanent=1):
  `FILLERX293` «до следующего утра» = скрипт `Sleep player 8`; `FILLERX294` «до полудня» = `Sleep player 12`; `FILLERX295` «до вечера» = `Sleep player 20`; `FILLERX296` «до полуночи» = `Sleep player 0`; плюс `BPANKRATZ30` «Закончить» (владелец PC_Hero).
- Выбор пункта: `ExecuteDialogInfo` → команда `Sleep` сразу переводит часы (08:56 → 08:00 следующего дня, 08:01 → 12:00, 12:01 → 20:00, 20:01 → 00:00) → игра сама закрывает диалог (`OnEndInfoManager`). Подтверждено: «Закончить» нажимать не нужно.
- `Sleep` — это встроенная команда info-скрипта. Скрипты `gCScriptAdmin::CallScript` при этом не вызываются, поэтому Script_Game.dll не участвует.
- Шесть наборов пунктов в stringtable соответствуют шести объектам `G3_Object_Interact_Bed_01..06`. Все они описаны только в `Data\Infos.pak`, и ни один архив мода (`Infos.m*`, `.cpt` …) их не переопределяет.
- Сон на земле не проверен: такого диалога у кроватей нет, он, видимо, устроен иначе. Мод его не трогает.

### Мод Script_QuickSleep.dll v1 (2026-11-29)
- Исходники: `G3-setup\QuickSleep\mod\` (`Script_QuickSleep.cpp`, `QuickSleepLogic.h`, `CMakeLists.txt`, образец `QuickSleep.ini`).
- Как работает. Перехвачены три экспортированные функции Game.dll: `gCInfoManager_PS::StartInfoManager`, `ShowDialogManager`, `OnProcess`.
  1. `StartInfoManager`: начался новый диалог, состояние сбрасывается.
  2. `ShowDialogManager`, после оригинала: собеседник не NPC, и в меню есть пункт, принадлежащий этому объекту, со строкой скрипта `Sleep player <SleepUntil>`. Если Shift зажат, ничего не делается. Иначе пункт запоминается.
  3. `OnProcess`, на следующем кадре: диалог ещё идёт, скрипт не занят, пункт ещё в меню → `ExecuteDialogInfo(пункт)`. Это ровно то, что делает щелчок мышью.
  Не больше одного автовыбора за диалог, поэтому зациклиться мод не может. При любом сомнении остаётся обычное меню.
- Выбор выполняется на следующем кадре, а не прямо внутри `ShowDialogManager`, потому что в момент показа меню ещё не завершился `StartInfoManager`. Если вызвать `ExecuteDialogInfo` → `EndInfoManager` изнутри него, диалог закроется посреди собственного открытия. Щелчок мышью тоже приходит позже, из обработки окна.
- Защита: используются только экспорты по имени, «сырых» адресов нет. Если какой-то экспорт не найден или перехват не встал, мод выключается сам (`install: FAILED`), а уже поставленные перехваты только вызывают оригинал. При установке мод пишет в лог, если функцию уже перехватил другой мод. При первом меню кровати (`selfcheck:`) проверяет, не перехватил ли её кто-то после него.
- Настройки `<игра>\QuickSleep.ini` (новый файл, необязательный): `Enabled=1`, `SleepUntil=8` (8/12/20/0), `BypassKey=Shift` (Shift/Ctrl/Alt).
- Лог: `<игра>\QuickSleep.log`.
- Отладочная DLL убрана из `scripts\` → `G3-setup\backup\Script_QuickSleepDiag.v1.dll`.
- Установлен НОВЫЙ файл `scripts\Script_QuickSleep.dll`, 371 200 байт, SHA-256 32DFC703C3BF1D0621DE34C4FB09E0D6207D8718D95507A0F648E269087ABF69. Ничего не перезаписано.
- Откат: удалить `scripts\Script_QuickSleep.dll` (и `QuickSleep.ini`).

### Тесты (2026-11-29)
- Модульный тест `QuickSleep\tests\QuickSleepLogicTest.cpp` → `mod\build\tests\Release\QuickSleep_UnitTest.exe`: 30 проверок, 0 FAIL. Данные взяты из реального лога: правильный пункт, чужие команды, владелец NPC/PC_Hero, настройки, защита от зацикливания.
- Статический тест на конфликты `QuickSleep\tests\Test-QuickSleep.ps1` (только чтение): 0 FAIL, 0 WARN. Проверены экспорты и нетронутость функций на диске, данные кроватей, отсутствие TRLimitedSleep, установка, 42 файла других модов (имена функций и «сырые» адреса/RVA). Для контроля проверка на самом моде находит все три имени, то есть поиск работает.
- Чек-лист ручной проверки: `QuickSleep\tests\README.md` (14 пунктов).

### Ручная проверка v1 в игре (2026-11-29)
- По словам пользователя, проверены пункты 1, 4, 5, 6, 8, 9, 10, 12, 13, 14.
- Пункт 13 (`SleepUntil=20` → один щелчок → сон до 20:00) косвенно подтверждает, что автовыбор работает. Но пункты 2 и 3 (сон до утра днём и ночью), а также 7 (разные типы кроватей) и 11 (кровать, где сон запрещён) в списке не названы.
- В `QuickSleep.log` остался только последний запуск, тест пункта 14 (`Enabled=0`, passive): лог перезаписывается при каждом старте игры. Строк `bed menu`/`executed`/`selfcheck` от прошлых запусков не сохранилось, поэтому проверить их по логу нельзя.
- `QuickSleep.ini` пользователь вернул на `Enabled=1`, `SleepUntil=8`.
- Пользователь решил оставить лог как есть: он перезаписывается при каждом запуске, переделывать не нужно.

### Подготовка к публикации, v1.1.0 (2026-11-29)
- Формат Union+ взят из `Union+ v1.8.2\Readme\Modder's manual.rtf` и пакетов других скриптовых модов (DialogueSkipper, StatBarValues, QuickLoot):
  `Mod.ini` (Name/Category/SafeInstallationRemoving), `ScriptFiles\` копируется в папку игры (`scripts\`, `Ini\`), `Readme\ReadmeXX.rtf`, `ModInfo\ModInfoXX.rtf`. Вкладка настроек в Starter — отдельный файл в `Union+\Scripts\<имя>.ini` (UTF-16 LE с BOM).
- Изменения мода v1.1.0: настройки теперь в `Ini\QuickSleep.ini`, секция `[Main]`, `Enabled=true/false` (так же, как у других скриптовых модов и как пишет CheckBox в Starter). Добавлены `Version.h` и ресурс VERSIONINFO. Путь к SDK задаётся переменной CMake `G3SDK_DIR`. Модульный тест расширен до 35 проверок, 0 FAIL.
- Новые файлы в `G3-setup\QuickSleep\package\`: README/README_RU, DEVELOPMENT/DEVELOPMENT_RU (как разрабатывался и как собрать), CHANGELOG, THIRD-PARTY-NOTICES, Mod.ini, QuickSleep.ini, StarterTab.ini, `starter-readme\*.txt` (RU/EN/DE/UK/PL), `build-release.ps1`.
- `build-release.ps1 -Author "<ник>"` собирает `G3-setup\QuickSleep\release\QuickSleep-1.1.0\` и `QuickSleep-1.1.0.zip`, 47 файлов, около 477 КБ: пакет Union+, Manual, Source, документы, LICENSE (полный GPL-3.0 из SDK), SHA256SUMS.txt. Если папка этой версии уже есть, она переносится в `G3-setup\backup` с отметкой времени.
  Первая сборка сломала кириллицу в RTF: в PowerShell `"\u$v?"` читается как переменная `$v?`, исправлено на `${v}`. Испорченная сборка лежит в `backup\QuickSleep-1.1.0.20261129_005419`. RTF проверены через RichTextBox: RU/DE/ModInfo читаются правильно.
- Лицензия: GPL-3.0-or-later, потому что DLL статически собрана с Gothic 3 SDK (GPL-3.0). Сторонние библиотеки (AsmJit/AsmTK — zlib, diStorm/EASTL/EABase — BSD-3) указаны с точными коммитами.
- Проверка исходников из релиза: копия `Source` во временной папке собралась отдельно (DLL v1.1.0). Модульный тест оттуда не запустился: «файл занят другим процессом», видимо, антивирус держит новый exe во `Temp`. Обходить не стал. Тот же тест в `G3-setup` проходит, 35/0.
- Автор в текстах пока `YOUR_NAME`. Пересобрать: `build-release.ps1 -Author "ник"`.
- Установлен v1.1.0: `scripts\Script_QuickSleep.dll`, 372 736 байт, SHA-256 8EFB0637C1D699AA02A42C711EDE87BDE07909080721A67EBF690AC50704DAE4. Новый `Ini\QuickSleep.ini` с теми же значениями (true/8/Shift).
  Бэкапы: `backup\Script_QuickSleep.v1.0.dll`, `backup\QuickSleep.v1.0.ini` (старый ini из корня игры перенесён, а не удалён). Статический тест после обновления: 0 FAIL, 0 WARN.
- В Union+ `Mods` пакет не добавлялся: мод по-прежнему стоит вручную и в `US.ini` не записан.

### Проверка v1.1.0 в игре (2026-11-29)
- Пользователь: «зашёл, работает». `QuickSleep.log` (01:00): `Script_QuickSleep 1.1.0`, `settings: Enabled=1 SleepUntil=8 BypassKey=Shift` без строки `not found`, значит, `Ini\QuickSleep.ini` прочитан. Затем `install: ok`.
- Самопроверка: все три перехвата (`StartInfoManager`, `ShowDialogManager`, `OnProcess`) `own hook`, после QuickSleep их никто не перехватывал.
- Кровать: `bed menu: 'FILLERX293' found` → `executed 'FILLERX293' -> 1`, сон до утра одним щелчком (пункт 2 чек-листа). Через 2 секунды `Shift held - normal menu shown` (пункт 4).
- По-прежнему не проверены: пункт 3 (кровать ночью), 7 (другие типы кроватей), 11 (запрет сна), установка пакета через UnionStarter и вкладка настроек в Starter.

## 2026-11-29: EscEndDialog 1.0.0, подготовка к публикации и пакет Union+
- Образец: пакет QuickSleep 1.1.0. Перед изменениями исходники и тесты v3 сохранены в `backup\EscEndDialog-src-v3\` (mod, tests, diag).
- Изменения в коде (поведение ESC по умолчанию то же, что у v3):
  - `mod\EscEndDialogLogic.h` (без SDK): `ParseBool`, `ParseSettings`, `Decide(condType, EscInSubmenu)`. `static_assert` сверяет 51/52/53 с перечислением SDK.
  - Настройки `Ini\EscEndDialog.ini`, `[Main]`: `Enabled` (false: слот vtable не трогается вообще), `EscInSubmenu` (false: в подменю «Назад» только выделяется), `SelfCheck` (false: самопроверка пропускается). Без файла или при неверном значении действуют значения по умолчанию (все true).
  - `mod\Version.h` + `Script_EscEndDialog.rc` (VERSIONINFO 1.0.0). В лог пишутся версия и строка `settings:`.
  - CMake: путь к SDK задаётся `G3SDK_DIR` (в mod и diag), новая цель `LogicTest` → `EscEndDialog_LogicTest.exe`.
- Тесты: `EscEndDialog_LogicTest` 20 проверок, 0 FAIL. `EscEndDialog_UnitTest` (самопроверка), 0 FAIL.
  `Test-EscEndDialog.ps1` дополнен: версия DLL, разбор `Ini\EscEndDialog.ini`, ini в корне игры, Union+ (US.ini, совпадение DLL в `Mods`), необязательная проверка релиза `-ReleaseDir`. QuickSleep отмечен как известный мод (вызывает `ExecuteDialogInfo`, но не трогает обработчик ESC).
- `package\`: Mod.ini (Name=EscEndDialog, Category=Interface, SafeInstallationRemoving=1), EscEndDialog.ini, StarterTab.ini (3 флажка), `starter-readme` RU/EN/DE/UK/PL (названия пунктов взяты из stringtable: DE «ENDE»/«Zurück», PL «Koniec»/«Wróć»), README/README_RU, DEVELOPMENT/DEVELOPMENT_RU (с честным разделом про привязку к RVA этой Game.dll), CHANGELOG (1.0.0 и внутренние v1–v3), THIRD-PARTY-NOTICES (коммиты сверены с `_deps`, для AsmTK указан точный коммит 425b108d), build-release.ps1.
- Релиз: `EscEndDialog\release\EscEndDialog-1.0.0\` и `.zip` (265 284 байт, 49 файлов). RTF проверены через RichTextBox, кириллица и умлауты читаются. Статический тест с `-ReleaseDir`: 0 FAIL, 1 WARN (автор `YOUR_NAME`).
- Source из релиза собран в чистой временной папке (SDK скопирован без build/.git, зависимости офлайн): DLL 1.0.0 собралась. Тесты оттуда не запустились («файл занят другим процессом», видимо, антивирус в Temp, как у QuickSleep). Обходить не стал, в G3-setup тесты проходят.
- Установлено вручную: `scripts\Script_EscEndDialog.dll` 1.0.0, 144 896 байт, SHA-256 37664CCE20D412E2D1B2CBE26B8285019484F71C84E7306B656229B1F4DB1CA0. Новый `Ini\EscEndDialog.ini` (все true), SHA-256 379179B3…
  v3 сохранён в `backup\Script_EscEndDialog.v3.dll` (хеш проверен). Статический тест после установки: 0 FAIL, 0 WARN. В Union+ `Mods` пакет не добавлялся, в `US.ini` мод не записан.
- Откат на v3: вернуть `backup\Script_EscEndDialog.v3.dll` в `scripts\Script_EscEndDialog.dll` и удалить `Ini\EscEndDialog.ini`.

### Проверка 1.0.0 в игре (2026-11-29)
- Пользователь: пункты 2, 3, 4, 5, 6 итогового чек-листа работают. Это ESC в главном меню, ESC в подменю, `EscInSubmenu=false`, `Enabled=false` и совместимость с DialogueSkipper и QuickSleep.
- Последний `EscEndDialog.log` (01:19) соответствует запуску с `Enabled=false`: `Script_EscEndDialog 1.0.0`, `settings: Enabled=0 EscInSubmenu=1 SelfCheck=1`, `install: Enabled=false ... nothing patched`. Логи прошлых запусков перезаписаны.
- После проверки пользователь вернул `Ini\EscEndDialog.ini` к значениям по умолчанию (все true, 01:20).
- Ещё не проверены: установка через UnionStarter и вкладка настроек (пункты 19–22 в `tests\README.md`), а также `SelfCheck=false` (п. 17).

## 2026-11-29: карта ItemMap (клавиша U) перестаёт открываться через какое-то время игры
Только чтение и анализ, в игре ничего не менялось. Инструменты: dumpbin (VS BuildTools 14.44) и разбор дизассемблера скриптом во временной папке.

### Что это за мод
- **ItemMap 1.9** (fyryNy & Qantax), `scripts\Script_ItemMap.dll` 435 200 байт, SHA-256 2B5EFB73…D503. Совпадает с `Union+ v1.8.2\Mods\Script_ItemMap\ScriptFiles`, установлен через Union+ (`US.ini`: `ItemMap=1`). Настройки в `Ini\ItemMap.ini`: `ItemMapHotkey=U`.
- **Мод ничего не логирует**: в нём нет ни строк с `.log`, ни вывода в файл. Своего лога нет, и `Gothic3_d3d9.log` (это DXVK) тоже ничего не покажет.
- Он работает в перехвате `GFC.dll CFFGFCWnd::OnPaint` (GFC+0x4680), то есть каждый кадр. Экспорты: `ScriptInit`, `ScriptUnload`. Через `Script_ScriptsMenu.dll` регистрирует себя в меню скриптов и вызывает его `IsMenuOpen`.

### Когда ItemMap молча игнорирует U (по дизассемблеру, функция 0x10005880)
1. **Аварийный выключатель (главная находка).** Обработчик OnPaint (0x10005390) завёрнут в `__try/__except` с фильтром «ловить всё», включая access violation:
   - исключение в собственном коде карты: счётчик `+0x69610` растёт, на 3-м исключении ставится флаг `+0x695D9 = 1`, карта закрывается;
   - исключение **внутри вызова оригинального OnPaint**, то есть в GFC и во всех модах, которые перехватили OnPaint раньше ItemMap: флаг ставится **сразу, с первого раза**.
   - Флаг и счётчик сбрасываются только в `ScriptInit` (при запуске игры). Загрузка сохранения не поможет, нужен перезапуск. Ничего не пишется ни в лог, ни на экран.
   - Это точно совпадает с симптомом: сразу после запуска карта работает, через какое-то время U перестаёт действовать до перезапуска.
2. Обычные блокировки, которые снимаются сами: `gCSession::IsPaused`, `gCGUIManager::IsMenuOpen`/`IsAnyPageOpen` (инвентарь, меню и т. п.), `gCInfoManager_PS::m_bIsRunning` (+0x14, идёт диалог), активна консоль, открыт ScriptsMenu (`Script_ScriptsMenu.dll!IsMenuOpen`), игрок мёртв (HP ≤ 0 или AIMode = Dead). Нажатие U отслеживается по фронту, флаг `+0x695D5` сбрасывается, когда клавиша отпущена.

### Кто ещё перехватывает OnPaint (строка `?OnPaint@CFFGFCWnd` в DLL)
FloatingDamage, G3Fixes, ItemMap, NewBalance, NewGameConfiguration, NewMagicNPC, QuickLoot, StatBarValues, Statuses, TimeMultiplier, eCDELocator (а также paru_s2.dll).
Если скрипты грузятся по алфавиту (`Script_*.dll`, NTFS), то **до** ItemMap перехват ставят eCDELocator, FloatingDamage, G3Fixes. Их OnPaint выполняется внутри `__try` ItemMap: любое их исключение, даже пойманное, сразу выключает карту. Порядок загрузки не проверен, это предположение.
Самопроверка EscEndDialog (лог 02:20:56) видела `GFC+004682..004685 modified by another mod`. Это и есть цепочка перехватов OnPaint (по адресу 0x4680 стоит jmp-заглушка).

### Наши моды
- `Script_EscEndDialog.dll` 1.0.0 меняет один указатель в .rdata (`Game+0x2D0580`, слот +0x10C vtable gCHUDViewDialog2) и по ESC в диалоге вызывает Game+0x9EE20, то есть тот же путь, что щелчок мышью по «Закончить». OnPaint, клавиатуру, GUIManager, паузу и консоль не трогает. Лог 02:13–02:28: install ok, selfcheck OK, около 30 раз `ESC: executing ... 'BPANKRATZ30'`, ошибок нет.
- `Script_QuickSleep.dll` 1.1.0 перехватывает `gCInfoManager_PS::StartInfoManager`/`ShowDialogManager`/`OnProcess` и вызывает `ExecuteDialogInfo`. OnPaint не трогает. Лог 02:13–02:14: install ok, один сон, `executed 'FILLERX293' -> 1`. По `QuickSleep_debug.log` после сна диалог закрывается штатно (`OnEndInfoManager`), так что `m_bIsRunning` не залипает.
- Пересечений с ItemMap нет: разные функции, ItemMap ничего из перехватываемого нашими модами не вызывает, кроме чтения `m_bIsRunning`. Строк OnPaint в наших DLL нет. Вывод: наши моды почти наверняка ни при чём. Для чистоты их всё равно стоит отключить в первом шаге бисекции.

### Вероятная причина
В цепочке OnPaint возникает исключение: либо в коде ItemMap (3 раза), либо в одном из модов, перехвативших OnPaint раньше него (с первого раза). ItemMap молча ставит себе флаг «выключен» до перезапуска. Что «раньше редко, теперь постоянно», объясняется ростом мира или сохранения (больше сущностей, предметов, боёв) или обновлением одного из OnPaint-модов (FloatingDamage, G3Fixes и eCDELocator от 12.04.2026). Какой модуль бросает исключение, по статике не определить.

### План бисекции
Подготовка: замерить базовое время до отказа T. Каждые 5 минут жать U (и закрывать карту), заметить время отказа и что происходило в последнюю минуту: бой, сон, диалог, загрузка, телепорт.
Проверка механизма: после отказа загрузить сохранение без выхода из игры. Если U всё равно не работает, а после перезапуска работает, это подтверждает выключатель.
Каждый шаг: играть не меньше 2×T (если T около 20 минут, то 40–60 минут), с боями, сном и диалогами, отказ ловить так же. Отключение DLL делать переносом в `G3-setup\backup\bisect\` (не удалять). После шага вернуть на место. Если UnionStarter восстановит файл при запуске, сообщить, тогда отключать через Starter.
1. Наши моды: `Ini\EscEndDialog.ini` `Enabled=false`, `Ini\QuickSleep.ini` `Enabled=false`. Ожидание: отказ остаётся.
2. FloatingDamage, eCDELocator, G3Fixes (кто по алфавиту раньше ItemMap) отключить все три разом. Если отказ пропал, вернуть по одному: сначала FloatingDamage (рисует урон по сущностям в бою, самый вероятный), затем eCDELocator, затем G3Fixes.
3. Если шаг 2 не помог: QuickLoot, StatBarValues, Statuses, TimeMultiplier, NewBalance, NewGameConfiguration, NewMagicNPC. Половинами: сначала первые 4, потом остальные 3.
4. Если и это не помогло, исключения, скорее всего, в коде самого ItemMap (3 штуки). Смотреть, после чего отказывает: открывали карту, был квестовый маркер или waypoint, на что-то нажимали.
Что смотреть в логах после воспроизведения: у ItemMap своего лога нет. `EscEndDialog.log`/`QuickSleep.log` нужны только для исключения наших модов (должны быть без ошибок). Точный ответ дал бы диагностический DLL (только чтение): раз в секунду пишет флаг `ItemMap+0x695D9` и счётчик `+0x69610`, плюс vectored exception handler логирует первое исключение (адрес, модуль, стек). Это показало бы модуль-виновник за один прогон. Не сделано, ждёт решения пользователя.

### Диагностический DLL Script_ItemMapDiag 1.0 (2026-11-29)
- Исходники: `G3-setup\ItemMapDiag\` (`Script_ItemMapDiag.cpp`, `CMakeLists.txt`). SDK `EscEndDialog\gothic3sdk`, сборка офлайн (`FETCHCONTENT_FULLY_DISCONNECTED=ON`, зависимости из `EscEndDialog\mod\build\_deps`). Из интернета ничего не скачивалось. Сборка Win32/Release без ошибок.
- **Только чтение:** без перехватов, без патчей, ничего не пишет в память игры или модов. Лог `ItemMapDiag.log` в папке игры, перезаписывается при каждом запуске.
- Что пишет:
  - каждое первичное исключение (vectored handler видит его раньше, чем `__except` ItemMap): код, адрес как модуль+RVA, поток, цепочка EBP и адреса возврата со стека. Первые 5 на каждую пару (код, адрес) полностью, дальше только счёт, сводка раз в 60 с;
  - изменения состояния ItemMap: флаг `disabled` (+0x695D9), счётчик своих исключений (+0x69610), карта открыта (+0x695C6), `enabled` (+0x67BA4). При изменении флага или счётчика выводится строка `!!!` и все исключения за последние 3 с;
  - каждое нажатие клавиши карты (из `Ini\ItemMap.ini`, U) в окне игры: флаги ItemMap и все блокировки (пауза, меню, GUI-страница, диалог, консоль, ScriptsMenu) с итогом `-> should work / BLOCKED: ...`;
  - через 15 с после старта порядок загрузки скриптовых DLL и куда сейчас прыгает GFC OnPaint (это проверяет предположение про алфавитный порядок).
- Перед работой проверяет, что ItemMap именно этой сборки (инструкции по RVA 0x5656/0x5646 ссылаются на флаг и счётчик; на диске совпадение проверено). Если сборка другая, слежение за флагом выключено, исключения всё равно пишутся.
- Установлено как НОВЫЙ файл `scripts\Script_ItemMapDiag.dll`, 140 800 байт, SHA-256 13914CF6C362FF4A28F05661B01DEAE3A073EEE448D966FC48518504EFC9881A. Ничего не перезаписано. Статический тест `Test-EscEndDialog.ps1`: 0 FAIL, 0 WARN.
- В игре не проверено. Удаление: перенести DLL в `G3-setup\backup\`.
- Как читать лог после отказа: найти строку `!!! itemmap: DISABLED flag 0 -> 1`. Под ней исключения за 3 с до неё, модуль в `at ...` и в `frames/stack` и есть виновник. Если перед этим были `own-exception counter 1/2/3`, падает сам ItemMap. Строка `DISABLED` вместе с `enabled 1 -> 0` при выходе из игры нормальна.

### Первый прогон с Script_ItemMapDiag (2026-11-29, 02:44–03:3x). Пользователь: «игра вылетела, но карта не сломалась»
- **Карта на самом деле сломалась в 03:28:57.766.** За один кадр (31 мс) произошли 3 исключения `ACCESS_VIOLATION` (чтение 80000001, 00000930, 00000000) в `GUI.dll+52EA1`. Цепочка: `GFC.dll+022D1` (внутри `CFFGFCDeviceContext::DrawTextA`, wide-версия, экспорт GFC+0x22A0) ← `Script_ItemMap.dll+055EA` (вызов отрисовки 0x10002D70, она идёт и при закрытой карте) ← QuickLoot ← TimeMultiplier ← GFC OnPaint. На стеке `ItemMap+034A2`/`+03563`, это возвраты из двух `DrawTextA` (+0x58 у объекта ItemMap, текст цели или метки). Счётчик стал 0 → 3, флаг disabled 0 → 1. После 03:28:57 U ни разу не нажимали (строк `key U` нет), поэтому поломку и не заметили.
- Исключение в самом GUI.dll (рисование текста) с мусорными указателями означает, что испорчено состояние GUI или устройства. ItemMap здесь не виновник, а первый, кто это заметил («канарейка»): его `__except` поймал AV и выключил карту. Вероятно, это то же, из-за чего потом вылетела игра.
- Сам вылет в ItemMapDiag.log не попал. Лог-поток пишет раз в 50 мс, и при завершении процесса записать не успел. В журнале Application событий Gothic3 нет. В `%LOCALAPPDATA%\CrashDumps` нового дампа нет (последние от 00:43–00:44 29.11 и с 20–25.11). `Gothic3_d3d9.log` изменён в 03:33:57 и кончается `Device reset` + `Restoring display mode`. Время и вид вылета (сообщение, зависание, просто выход на рабочий стол) нужно уточнить у пользователя.
- **Попутная находка: загружены три копии Script_Game.dll.** Порядок загрузки (Toolhelp): `Script_Game.dll` (119), затем после G3Autosave `Script_Game.dll.bak` (132, оригинал без патча карманной кражи, SHA-256 4D2918…) и `Script_Game.dll.patched` (133, копия текущего). Загрузчик Script.dll берёт и эти файлы. Это последствие работы 28.11 19:07 (патч 0x3DF38). Совпадает по времени с «теперь постоянно». Что именно делает второй и третий экземпляр основного CP-скрипта (повторный ScriptInit, двойные перехваты), не проверено. Ничего не трогал, жду решения.
- Порядок загрузки не алфавитный, зависимости грузятся раньше: eCDELocator → ScriptsMenu → EscEndDialog → ExtendedFrying → FloatingDamage → Statuses → NewBalance → G3Fixes → RapierAnimation → G3Autosave → Script_Game.dll.bak/.patched → ItemMap → ... Последний перехват OnPaint указывает в заглушку без модуля, как и ожидалось.
- DXVK (`d3d9.dll` от 28.11): `Cannot create texture` 110 раз. Это 22 повторения одной пятёрки (DXT3 128², DXT1 64²/256²/16²/128²) с `Usage 0x1` (RENDERTARGET), `Pool DEFAULT`: 1 раз при первом устройстве и 21 раз за игру. DXT-формат как render target недопустим и в обычном D3D9, так что это, скорее всего, повторяющийся запрос игры или мода, который DXVK отклоняет, а не нехватка памяти. Связь с поломкой GUI не доказана (в логе DXVK нет времени). DXVK тоже поставлен 28.11.
- Gothic3.exe: LargeAddressAware = да.
- Остальное в норме: EscEndDialog (8 ESC), QuickSleep (2 сна, `executed -> 1`), одно C++-исключение в G3Autosave (02:55, перехвачено внутри мода).

### Нужны ли `scripts\Script_Game.dll.bak` и `.patched` (проверка 2026-11-29)
- **Загрузчик скриптов (Game.dll, 0x10160A70) грузит любой файл из `scripts\`, в имени которого есть `.dll`/`.DLL` и `script_`/`Script_`/`SCRIPT_`, а `_debug`/`_Debug`/`_DEBUG` нет.** Проверка идёт через `bCString::Contains`, а не через окончание имени. Поэтому `Script_Game.dll.bak` и `Script_Game.dll.patched` грузятся как полноценные скриптовые модули: это видно и в списке модулей ItemMapDiag (132, 133). Файл с `_debug` в имени не загружается вообще.
- Ссылок на эти файлы нет нигде: ни в `US.ini`, ни в ini, ни в Union+ `Mods` (поиск по всей папке игры, кроме G3-setup). Union+ их не ставил и не отслеживает. Создала их работа 28.11 с патчем карманной кражи, как копии.
- `Script_Game.dll.patched` побайтово совпадает с `Script_Game.dll` (SHA-256 D300AE94…). Это лишняя копия, тот же код грузится второй раз.
- `Script_Game.dll.bak` (SHA-256 4D291892…, 1 265 664 байт) — оригинал. От текущего отличается одним байтом: 0x3DF38 `7E` (в текущем `EB`, патч кражи). **Это единственная копия оригинала** (в `G3-setup\backup` её нет, в `<копия игры>\scripts` другая версия, B963D5BE…). Хранить надо, но не в `scripts\`.
- Вывод: для игры файлы не нужны, а их загрузка вредна. Основной CP-скрипт запускается 3 раза, причём один экземпляр без патча. Не проверено, какой из них в итоге отвечает за карманную кражу и что дают тройные регистрации и перехваты.
- Вылеты были и раньше (дампы `CrashDumps` от 20–25.11, до появления этих файлов 28.11, и, по словам пользователя, без DXVK). Значит, копии не единственная причина вылетов. Убрать их нужно в любом случае.
- Предложение (ждёт «да»): перенести оба файла в `G3-setup\backup\Script_Game-copies-20261129\`, оставив `Script_Game.dll` (пропатченный) на месте. Откат: вернуть обратно.
- **Выполнено (2026-11-29, по «да» пользователя):** `scripts\Script_Game.dll.bak` (4D291892…) и `scripts\Script_Game.dll.patched` (D300AE94…) перенесены в `G3-setup\backup\Script_Game-copies-20261129\`. Порядок: копия, сверка SHA-256, только потом удаление из `scripts\`. В `scripts\` остался один `Script_Game.dll` (пропатченный, D300AE94…). Игра в момент переноса не была запущена. Откат: вернуть оба файла в `scripts\`.
- В следующем прогоне в `ItemMapDiag.log` (раздел `env:`) не должно быть строк `Script_Game.dll.bak`/`.patched`. Проверить, что карманная кража по-прежнему 100%.

## 2026-11-29: EscEndDialog 1.1.0 — поиск адресов вместо констант

**Зачем:** в 1.0.0 адреса (RVA) кода были зашиты под одну `Game.dll` (CP 1.75.14 от 15.01.2022). При обновлении `Game.dll` мод отключался, и его пришлось бы пересобирать.

**Бэкапы:** исходники 1.0.0 лежат в `backup\EscEndDialog-src-1.0.0\` (mod, tests, документы package). Установленная DLL 1.0.0 сохранена как `backup\Script_EscEndDialog.1.0.0.dll` (SHA 37664CCE…, сверен).

**Что сделано (по дизассемблеру `Game.dll`):**
- В новом `mod\EscEndDialogLocate.h` (без SDK) поиск устроен так:
  - таблицы `gCHUDViewDialog2` и `gCHUDListCtrlDialog` ищутся по RTTI: TypeDescriptor → COL с offset 0 → vtable;
  - обработчик ESC — единственный слот с шаблоном `57 8D 79 XX E8 rel32 B0 01 5F C3`. Цель вызова должна содержать `8B 40 28 83 F8 33`, `83 F8 35` и использовать импорт GFC GetItemCount/GetItemData/SetSelectionMark (проверяется по именам импорта; GetItemData вызывается через `mov ebx,[IAT]`/`call ebx`);
  - путь щелчка — единственный слот таблицы списка с шаблоном `8B 44 24 04 85 C0 74 .. 8B 49 .. 85 C9 74 .. 89 44 24 04 E9 rel32`, где переход ведёт ровно на экспорт `?ExecuteDialogInfo@gCInfoManager_PS@@...` (0x1CCE40). Попутно выяснилось, что 0x9EE20 — это слот +0x108 таблицы списка, а обработчик уведомлений 0x9EE00 вызывает его через `[edx+108h]`.
  - Если что-то не найдено или найдено больше одного раза, мод ничего не патчит и пишет причину в лог.
- В `Script_EscEndDialog.cpp` используются найденные адреса, в том числе в обёртке и в диапазонах самопроверки. Добавлены лог-строки `locate:` и пометка `same layout as Game.dll CP 1.75.14` / `layout differs`. Поведение ESC и настройки не менялись.
- Версия 1.1.0.
- Новый тест `tests\LocateTest.cpp` → `EscEndDialog_LocateTest.exe <Game.dll> [--print]`.
- `Test-EscEndDialog.ps1`: раздел 1 берёт адреса из того же поиска (`--print`) и перепроверяет их своим PE-ридером; иголки раздела 4 тоже берутся из найденного.
- Обновлены README/README_RU, DEVELOPMENT/_RU (раздел 0), CHANGELOG, starter-readme ×5, tests\README, а также список исходников в build-release.ps1.

**Результаты:**
- На `Game.dll` (CP 1.75.14) поиск нашёл ровно константы 1.0.0: 0x2D0474 +0x10C → 0x808B0, 0x9EE40, this+0x10; 0x2D5E14 +0x108 → 0x9EE20; 0x1CCE40.
- LocateTest: 0 FAIL. Проверены: перемещение на базу 0x30000000; слоты, сдвинутые на −4 (на CP 1.75.14 слот +0x10C последний в таблице, +0x110 = 0); отказ при изменённом коде, cmp 33h, смещении +28h, цели jmp и RTTI-имени, при дубликатах слотов и переименованном экспорте.
- `<копия игры>\Game.dll` (31.12.2017, другой SHA, 8441 изменённый байт — чужие двоичные патчи в других местах): поиск нашёл тот же набор, 0 FAIL. Настоящей другой версии игры на диске нет.
- LogicTest 20/0 FAIL, UnitTest 0 FAIL.
- Установлена 1.1.0 (SHA 7B075D1F…). Статический тест: 0 FAIL / 0 WARN.
- Релиз `release\EscEndDialog-1.1.0` (+zip 287 903 байт, 51 файл), с -ReleaseDir 0 FAIL / 1 WARN (YOUR_NAME). Релиз 1.0.0 оставлен как есть.
- Чистая сборка из `Source` во временной папке дала DLL 1.1.0. Запуск теста там заблокирован («файл занят другим процессом», вероятно антивирус), обходить не стал.

**Осталось:** проверка в игре. В логе должны быть три строки `locate:` и `same layout as Game.dll CP 1.75.14`, ESC ведёт себя как в 1.0.0.

## 2026-11-29: EscEndDialog 1.2.0 — выбор клавиши выхода (ExitHotkey)

**Как другие моды читают клавиши** (изучены импорты ItemMap, QuickLoot, TimeMultiplier, ScriptsMenu, eCDELocator, G3Fixes, DialogueSkipper). Все используют ввод движка из Engine.dll, а не сообщения Windows:
- имена клавиш переводятся в код через `eCKeyboard::GetKeyByName` (отсюда общие имена `U`, `F10`, `CURSOR LEFT`, `MOUSE RIGHT`);
- нажатие проверяется через `KeyPressed` / `eCMouse::ButtonPressed` из своего компонента движка (`eCEngineComponentBase`; пример в SDK — `Script_RemoteControl`);
- на вкладке Union+ это `Component=ComboBox` + `AvailableValues=...`, в ini рядом пишется `; key, <по умолчанию>`.
DialogueSkipper читает так клавиши прямо во время диалога, значит, ввод движка там работает.

**Путь ESC в интерфейсе** (по дизассемблеру): `gCGUIManager::HandleMessage` (экспорт, 0x7D9E0), ветка `WM_KEYUP` (0x7DE21) проверяет `wParam == 1Bh` и передаёт ESC открытой странице. Мод при отпускании выбранной клавиши в открытом диалоге (`GetActivePage() == gEGamePage_Dialog`, `!IsMenuOpen()`) вызывает `HandleMessage(WM_KEYUP, VK_ESCAPE, 0xC0010001)`. Дальше работает проверенный путь ESC 1.1.0. Новых адресов нет, используются только экспорты.

**Сделано:**
- Сначала была сделана и отброшена версия 1.1.1 с `LogKeys`: перехват `WindowProc` у `gCHUDPageDialog2` (vtable 0x2D2CDC, слот +0x100 → переходник на `CFFGFCView::WindowProc`, вид на page+0x28). Её исходники лежат в `backup\EscEndDialog-src-1.1.1-logkeys`, в игру она не ставилась. Исходники 1.1.0 сохранены в `backup\EscEndDialog-src-1.1.0`.
- `EscEndDialogLogic.h`: `ParseHotkey` (нормализация, ESC/пусто → только ESC, `MOUSE MIDDLE/WHEEL/3` → кнопка 2, `MOUSE 4/X1` → 3, `MOUSE LEFT/RIGHT` → запрещены) и `SHotkeyEdge` (срабатывает при отпускании; только если клавишу нажали и отпустили при открытом диалоге).
- `Script_EscEndDialog.cpp`: компонент `mCEscEndDialogHotkey` (bTPropertyObject + bCAccessorCreator, регистрация в `eCModuleAdmin`); имя клавиши проверяется обратным преобразованием `GetKeyName(GetKeyByName)`; лог-строки `hotkey:`. Вызовы движка обёрнуты в `__try`.
- ini пакета и вкладка Union+ (ComboBox, список как у ItemMap + ESC, MOUSE MIDDLE, MOUSE 4); статический тест проверяет имя клавиши и совпадение с горячими клавишами других модов в `Ini\*.ini`; обновлены README/_RU, DEVELOPMENT/_RU, CHANGELOG, tests\README (пункты 23–30). Версия 1.2.0.

**Результаты:** сборка без предупреждений; LogicTest 34/0 FAIL, LocateTest 0 FAIL, UnitTest 0 FAIL. Бэкапы: `backup\Script_EscEndDialog.1.1.0.dll` (SHA 7B075D1F…), `backup\EscEndDialog.ini.before-1.2.0`. Установлена 1.2.0 (SHA E494E748…), `Ini\EscEndDialog.ini` взят из пакета (`ExitHotkey=ESC`, остальное true). Статический тест: 0 FAIL / 0 WARN. Релиз `release\EscEndDialog-1.2.0` (+zip 360 513 байт): 0 FAIL / 1 WARN (YOUR_NAME).

**Не проверено в игре:** пункты 23–30 в tests\README.md.

### 1.2.0, исправление по проверке в игре (2026-11-29)

**Что пользователь нашёл в игре** (`EscEndDialog.log` 19:11, `ExitHotkey=BACKSPACE`):
- Backspace закрывает разговор: `hotkey: BACKSPACE released ...` → `ESC: executing`.
- Ошибка 1: ESC тоже выполнял «Закончить» (19:11:56–19:12:06), хотя при другой клавише должен работать как без мода.
- Ошибка 2: в окне торговли Backspace не работал. Причина — проверялась только страница `gEGamePage_Dialog`.

**Исправлено:**
- `EscEndDialogLogic.h`: добавлены `IsHotkeyPage` (Trade=5, Dialog=6), `SHotkeyPending` (метка «следующий ESC от клавиши»: одноразовая, действует 500 мс, учитывает переполнение счётчика) и `EscMayExecute`.
- Обёртка ESC при активной клавише выполняет пункт только с меткой. Без метки пишет в лог `ESC: ExitHotkey=... is set - ESC only highlights` и оставляет только выделение.
- Компонент передаёт ESC и при открытой торговле (`released in the trade window`). Метку он ставит только в диалоге.
- LogicTest: 46 проверок, 0 FAIL. LocateTest и UnitTest: 0 FAIL.
- Тексты обновлены: README/_RU, CHANGELOG, DEVELOPMENT/_RU, ini пакета, вкладка, tests\README (пункты 26, 26a).

**Установка и релиз:**
- Бэкап первой сборки 1.2.0: `backup\Script_EscEndDialog.1.2.0-first.dll` (E494E748…).
- Установлена исправленная сборка (FEDBD4B3…). Ini пользователя (`ExitHotkey=BACKSPACE`) не тронут.
- Статический тест: 0 FAIL / 0 WARN.
- Релиз 1.2.0 пересобран, старый zip build-release перенёс в backup. С -ReleaseDir: 0 FAIL / 1 WARN (YOUR_NAME).

**Ждёт проверки в игре:**
- ESC в диалоге только выделяет «Закончить»;
- Backspace закрывает разговор и окно торговли.

## 2026-11-29: EscEndDialog 1.3.0 — страница в меню скриптов F10

Пользователь подтвердил, что 1.2.0 работает (ESC только выделяет, Backspace закрывает разговор и окно торговли), и попросил поддержку F10.

**Как устроено меню F10** (Script_ScriptsMenu.dll на ImGui, разбор дизассемблера и использования в TimeMultiplier/ItemMap; документации нет):
- экспорты `RegisterScriptMenu(SScriptMenu const*)` (__stdcall, 0x1790), `UnregisterScriptMenu(name)`, `IsMenuOpen`; в логе меню пишет `Registered menu: %s (%d vars)`;
- `SScriptMenu {имя, обработчик Save, переменные, число}`; переменная — `{подпись, тип, pValue, min, max, шаг, группа}`, 0x1C байт (у TimeMultiplier 4 переменные занимают 0x70 байт);
- типы: 0 bool (1 байт), 1 int, 2 float, 3 клавиша (int, скан-код из WM_KEYDOWN, расширенным клавишам +0x80; ESC отменяет назначение);
- меню меняет значения напрямую, кнопка «Save» вызывает обработчик без аргументов;
- ItemMap перед регистрацией вызывает `LoadScriptDLL("Script_ScriptsMenu.dll")`, потому что скрипты грузятся по алфавиту.

**Сделано:**
- новый `mod\ScriptsMenuApi.h` (структуры и static_assert на размеры);
- в `Script_EscEndDialog.cpp`: страница «EscEndDialog» с пунктами ESC in a submenu / Use another exit key / Exit key; компонент движка создаётся всегда и каждый кадр применяет значения меню; `MenuSave` пишет EscInSubmenu и ExitHotkey через WritePrivateProfileString; меню регистрируется, только если есть `scripts\Script_ScriptsMenu.dll`; при выгрузке DLL вызывается `UnregisterScriptMenu`;
- версия 1.3.0; обновлены документы и tests\README (пункты 31–36).

**Результаты:** LogicTest 47/0 FAIL, LocateTest и UnitTest 0 FAIL. Бэкап `backup\Script_EscEndDialog.1.2.0.dll` (FEDBD4B3…), бэкап исходников `backup\EscEndDialog-src-1.2.0`. Установлена 1.3.0 (B8BC1DAD…), ini пользователя не трогал. Статический тест 0 FAIL / 0 WARN, релиз 1.3.0: 0 FAIL / 1 WARN (YOUR_NAME).

**Не проверено в игре:** пункты 31–36.

### 1.3.0, проверка в игре (2026-11-29)

- Пользователь проверил меню F10: работает.
- ESC при выбранной другой клавише закрывает окно торговли, но это поведение самой игры (без мода так же), а не ошибка. Ничего не менял. Разбор пути ESC в торговле (Game+0x8C070 → слоты +0x128/+0x120 открытой вкладки) только прочитан, патча нет.

## 2026-11-29: QuickSleep 1.2.0 — страница в меню скриптов F10

Задача: страница «QuickSleep» в меню Script_ScriptsMenu (F10), как у ItemMap, TimeMultiplier и EscEndDialog 1.3.0. Поведение по умолчанию не менять.

**Что выяснилось в коде 1.1.0:** настройки читаются один раз, в `ScriptInit` → `ReadSettings`. Используются они только в перехвате `ShowDialogManager` (`g_bEnabled`, `g_iSleepUntil`, `g_iBypassKey`). Поэтому все три можно менять на лету: достаточно забирать значения меню в начале этого перехвата. Компонент «каждый кадр», как в EscEndDialog, не нужен. Пункта, требующего перезапуска, нет; перезапуск нужен только для правок самого ini-файла.

**Решения по типам** (типа «список» в меню нет):
- `Enabled` — bool.
- `SleepUntil` — int-поле, шаг 0 (число вводится, без +/-, которые проходили бы через 9, 10, 11 или 16). 4 взаимоисключающих bool отверг: меню само галочки не снимает, мод видит значения только при следующем щелчке по кровати, и на экране висели бы две галочки. Недопустимый час → 8, с записью в лог, поле в меню исправляется на 8.
- `BypassKey` — int 0/1/2 (Shift/Ctrl/Alt), шаг 1. Тип «клавиша» отверг: меню ловит `WM_KEYDOWN`, а Alt шлёт `WM_SYSKEYDOWN`, плюс он предлагал бы любые клавиши. Недопустимое → 0 (Shift), с записью в лог.
- Кириллица: в `Script_ScriptsMenu.dll` есть только встроенный шрифт ImGui `ProggyClean.ttf` (строка `ProggyClean.ttf, %dpx`), путей к файлам шрифтов нет, в `ScriptsMenu.ini` только клавиша. Значит, кириллицы нет, подписи сделаны на ASCII (английские). В игре не проверено.

**Сделано:**
- Бэкап исходников 1.1.0: `backup\QuickSleep-src-1.1.0` (23 файла).
- Новый `QuickSleep\mod\QuickSleepMenu.h` (без SDK): пункты меню, `ApplyMenuValues` (проверка и исправление), `WriteSettingsToIni` (WritePrivateProfileString, три ключа `[Main]`).
- `Script_QuickSleep.cpp`: `SyncMenuSettings` в начале перехвата `ShowDialogManager` и в `MenuSave`, `RegisterMenu` (только после `install: ok` и только если есть `scripts\Script_ScriptsMenu.dll`, перед этим `LoadScriptDLL`), снятие регистрации в `DllMain`. Если установка перехватов не удалась, страница не регистрируется, чтобы меню не могло включить неполностью установленный мод.
- `ScriptsMenuApi.h` не скопирован: CMake берёт общий файл из `EscEndDialog\mod`, а если рядом с `CMakeLists.txt` лежит копия, берёт её. `build-release.ps1` кладёт копию в `Source\mod`, поэтому релизные исходники собираются без папки EscEndDialog (проверено).
- Модульный тест: 62 проверки (было 35), 0 FAIL. Новое: размеры и смещения полей структур меню (0x1C/0x10), типы и указатели пунктов, ASCII-подписи, проверка значений, запись в образец ini: значения читаются обратно, все 6 комментариев на месте, дублей нет.
- `Test-QuickSleep.ps1`: раздел 3b (DLL мода регистрирует страницу; у Script_ScriptsMenu.dll есть экспорты Register/UnregisterScriptMenu).
- Версия 1.2.0; обновлены CHANGELOG, README/README_RU (раздел «Меню в игре (F10)», строки лога), DEVELOPMENT/_RU, starter-readme на 5 языках, tests\README (пункты 15–22).

**Результаты:**
- Сборка офлайн, без ошибок. Unit 62/0. Статический тест после установки: 0 FAIL, 0 WARN.
- Бэкап `backup\Script_QuickSleep.1.1.0.dll` (8EFB0637…, хеш сверен). Установлена 1.2.0: `scripts\Script_QuickSleep.dll`, 377 344 байт, SHA-256 82AC9FD0F2731B569257B6A22100CDEC4BDBD1017B0174C55676797A635D654D. `Ini\QuickSleep.ini` не тронут (хеш до и после одинаковый).
- Релиз без `-Author`: `QuickSleep\release\QuickSleep-1.2.0` и `.zip`, 49 файлов, 500 150 байт; 1 WARN (YOUR_NAME). SHA256SUMS сходятся, DLL в Manual и Union+ та же, RTF (RU/UK) читаются правильно. `Source` собран отдельно в Temp: DLL 1.2.0 собралась с копией `ScriptsMenuApi.h`. Тест-exe оттуда не запустился («файл занят другим процессом», как в 1.1.0, видимо, антивирус), обходить не стал.
- Из интернета ничего не скачивалось.

**Откат:** скопировать `backup\Script_QuickSleep.1.1.0.dll` в `scripts\Script_QuickSleep.dll`.

**Не проверено в игре:** пункты 15–22 tests\README.

### 1.2.0, проверка в игре (2026-11-29, 19:52–19:58)
- Пользователь: пункты 14–19 работают. Пункт 20: «если вводишь время не из представленных, цифра просто меняется на 8, больше ничего». Так и задумано: на экране сообщения нет, исправление видно только по полю меню и по логу.
- По `QuickSleep.log`: `menu: page 'QuickSleep' registered`, все три перехвата `own hook`. Изменения из меню применяются сразу (`menu: now ...` → `executed ...`): час 12, клавиши Ctrl и Alt, Enabled=0/1. Строки для пункта 20: `menu: SleepUntil=13 ... using 8`, `SleepUntil=19 ... using 8`. После исправления сон шёл до 8.
- Кровать здесь другого набора: пункты `FILLERX2105` (8:00) и `FILLERX2106` (12:00), а не `FILLERX293/294`, как в отладочном логе. Значит, другой тип кровати тоже работает (частично закрывает пункт 7).
- Замечание: в 19:53:34–19:53:46 строка `SleepUntil=13 ... using 8` повторилась 4 раза подряд, через 4–5 секунд (кровать и три Save). Возможно, пользователь вводил 13 заново. Но возможно и другое: пока поле ввода ImGui активно, оно хранит свой текст «13» и снова записывает его поверх исправленной 8. На работу это не влияет, при каждом использовании берётся 8. Проверка пользователя: ввести 13, щёлкнуть мимо поля, нажать Save. Поле показывает 8. Значит, исправление в меню держится, а повторы в логе были от повторного ввода, а не от ошибки. Ничего не менял.
- `Ini\QuickSleep.ini` после Save: true/8/Shift, все 6 комментариев на месте.
- Не проверены: 21 (Save → значения после перезапуска), 22 (без Script_ScriptsMenu).
- Пункт 21 (пользователь: «работает»). В логе после перезапуска строка `20:03:53 settings: Enabled=1 SleepUntil=20 BypassKey=Ctrl`: значения, сохранённые кнопкой Save, прочитаны из ini.
- Пункт 22, подготовка (по просьбе пользователя): `scripts\Script_ScriptsMenu.dll` (1 201 152 байт, SHA-256 8373C86A37F2BF19A11136E1EC425AF340914ED5719D92BB9800C370F6DE2745) перенесён в `backup\Script_ScriptsMenu.dll`, хеш сверен. `Ini\ScriptsMenu.ini` не трогал. Статический тест: 0 FAIL, 0 WARN («not installed: no F10 page»). Пока файла нет, меню F10 нет и у ItemMap, TimeMultiplier, EscEndDialog.
  Вернуть: перенести `backup\Script_ScriptsMenu.dll` обратно в `scripts\`.
- Пункт 22, результат (20:08): без меню в логе `menu: Script_ScriptsMenu.dll not installed ...`, `install: ok`, три `own hook`, два щелчка по кровати → `executed 'FILLERX2107' -> 1`. F10 не открывается, так и должно быть. Пользователь не знает, как посмотреть время без TimeMultiplier. Но мод выбирает только пункт со строкой скрипта `Sleep player 20`, а FILLERX2107 — третий пункт набора (2105 = 8, 2106 = 12), то есть «до вечера». Щелчок с Ctrl в этом запуске не проверялся (Ctrl как клавишу обхода проверили раньше, через меню, в 19:54:28).
- `Script_ScriptsMenu.dll` возвращён из бэкапа в `scripts\`, хеш 8373C86A… совпадает. Статический тест: 0 FAIL, 0 WARN. Итог: все пункты 15–22 для 1.2.0 проверены.
- В `Ini\QuickSleep.ini` пока остаются значения пункта 21 (20/Ctrl). Вернуть 8/Shift пользователь может в F10 → Save.


## 2026-11-29 20:25 — Проверка совместимости с Union+ / ScriptsMenu, чистка, подготовка к публикации

**Совместимость (результат: проблем, требующих пересборки DLL, нет).**
- Пакеты `Union+\Script_*` устроены как у DialogueSkipper/StatBarValues (`Mod.ini` Name/Category/SafeInstallationRemoving, `ScriptFiles\scripts`, `ScriptFiles\Ini`, `Readme\*.rtf`). Категории Interface/Gameplay есть в Union+.
- Вкладки UnionStarter: по `US_MainForm.pas` (`CreateScriptsTabs`) вкладка строится из любого `Union+\Scripts\<имя>.ini`, если есть `Gothic 3\Ini\<имя>.ini`. Наши файлы — UTF-16 LE с BOM, как родные; компоненты CheckBox/ComboBox, языки RU/UK/PL/EN/DE поддерживаются (`FormLanguage`). ComboBox сортирует значения — только порядок в списке. Родные вкладки зашиты в ресурсы exe (`UnionStarterResource.rc` + `UnpackScriptsSettings`), но эта процедура трогает только свои файлы, наши не перезаписываются. Для официального включения нужны 2 ресурса + 2 блока — расписано в `publish\union-plus\ПРЕДЛОЖЕНИЕ_Union+.md`.
- ScriptsMenu: во всех 5 пакетах Union+ один и тот же `Script_ScriptsMenu.dll` (SHA 8373C86A…), совпадает с установленным — API из `ScriptsMenuApi.h` подходит ко всем. Наши моды DLL меню не вкладывают, страница необязательна.
- DLL: статический CRT, импорт только Engine/Game/SharedBase/KERNEL32/USER32 (dumpbin). PDB-путь — только имя файла, локальных путей в DLL нет. Установленные DLL = релизные (SHA совпадают).
- S_LimitedSleep (TRLimitedSleep) меняет `Infos.m0x`: у пунктов кровати ConditionType=13 + квест PlayerRest, строка `Sleep player 8` осталась. QuickSleep берёт пункт только из доступных → ограничения LimitedSleep соблюдаются. R_ModClearDialog — только `gui.m0x`, кода не касается.
- Единственная найденная мелочь: `ExitHotkey` = клавиша меню скриптов (F10) → одно нажатие делает оба действия. Решено документацией (README/README_RU EscEndDialog, раздел «Совместимость»), без пересборки.
- Статические тесты после всех изменений: EscEndDialog 0 FAIL / 0 WARN, QuickSleep 0 FAIL / 0 WARN.

**Исправлено в сборке.** `Compress-Archive` (PS 5.1) писал в zip имена с `\` — на Linux/macOS и в части менеджеров модов распаковка ломается. В обоих `package\build-release.ps1` заменён на `New-ReleaseZip` (System.IO.Compression, `/`). Добавлен второй архив `<Мод>-<версия>-manual.zip` (только `scripts\` + `Ini\`, для Nexus/Vortex). Оба релиза пересобраны (автор пока YOUR_NAME), старые копии ушли в `backup\` скриптом.

**Чистка (ничего не удалено, всё в `backup\cleanup-20261129\`).** EscEndDialog: debug_v1/v2.log, disasm_dialogmgr.txt, PROMPT_union-release.md, examples\ (клон примеров SDK), diag\build, релизы 1.0.0–1.2.0. QuickSleep: debug_v1.log, PROMPT_f10-menu.md, diag\build, релиз 1.1.0. Корень игры: QuickSleep_debug.log (от диагностической DLL). `mod\build` оставлены — там `_deps` для офлайн-сборки. Комментарий в `QuickSleepLogicTest.cpp` больше не ссылается на перенесённый лог.

**Публикация (подготовлено, не выложено)** — `publish\`: `make-github-tree.ps1` собирает `github\gothic3-script-mods\` (63 файла, без build) из `repo-root\` и исходников; `repo-root\tools\get-sdk.ps1` клонирует SDK на коммите 90bfd344; тексты `texts\` (Nexus EN ×2, WoP DE+EN, RU-форумы); `union-plus\ПРЕДЛОЖЕНИЕ_Union+.md`; `CHECKLIST_RU.md` — шаги для пользователя. Открыто: ник автора, проверка установки через UnionStarter, скриншоты.

### Второй прогон с ItemMapDiag (2026-11-29, с 20:10, игра ещё идёт)
- Копий `Script_Game.dll.bak/.patched` в списке модулей больше нет (только `Script_Game.dll`, 118).
- Карта сломалась в **20:38:56.325**. Картина та же, что в 03:28:57: 3 × `ACCESS_VIOLATION` в `GUI.dll+52EA1` (чтение 000008FC / 0 / 0) из `DrawTextA` (GFC+022D1) ← `Script_ItemMap.dll+055EA` (возвраты +034A2/+03563), счётчик 0 → 3, флаг disabled 0 → 1. Других исключений до этого не было.
- С 20:41:35 нажатия U дают `BLOCKED: ItemMap disabled itself (needs restart)`. Блокировки игры (пауза, меню, диалог, консоль) все 0. Механизм подтверждён в живой игре.
- Рядом по времени: в 20:38:41 был ESC-выход из диалога (EscEndDialog), за 15 с до сбоя. В прошлый раз между последним ESC и сбоем прошло около 4 минут, так что связь не очевидна. Нужно спросить, что было на экране около 20:38:50.

### Разбор второго сбоя, crash-лог и память (2026-11-29, ~20:45, игра запущена)
- Со слов пользователя: около 20:38–20:39 бегал по Сильдену, говорил с NPC, собирал вещи, лутал сундуки. Сохранение в 20:39. Сохранения в этот момент идут почти каждую минуту (QuickSaveBackuper, `G3_World_01_*`, автосохранение раз в 10 мин), так что совпадение по времени с сохранением ничего не доказывает.
- **Где именно падает.** `GUI.dll+52EA1` лежит не в обычной функции, а во вставке в хвосте секции .text (за VirtualSize 0x5168B, сама вставка есть в файле GUI.dll от 01.01.2022, это CP 1.75). Её вызывает рисование текста GUI (`call 10052E6C` из функции по GUI+0xD094). Вставка смотрит в стек вызывающего: сравнивает младшие слова `[ebp+0x64]==0xDC87`, `[ebp+0x24]==0x7AF3` и читает указатель `[edx-0x164]`. По этому указателю (0 / 0x8FC / 0x80000001) и происходит AV: `8B 07 mov eax,[edi]`. Есть абсолютный адрес Gothic3.exe (0x42638C). То есть это эвристика «кто меня вызвал», рассчитанная на стек самой игры. Если DrawText зовёт мод (ItemMap), она может прочитать мусор. Вторая версия: вернулся NULL из-за нехватки памяти. Сам GUI.dll не менялся (Parallel Universe Patch его не бэкапил и не трогал).
- **Вылет 03:33 — нехватка памяти.** `Documents\Gothic3\Lastlog_GE3.log` (пишет Parallel Universe Patch): `Gothic3 engine FATAL ERROR: Module: SysDyn_{9A103CC2-…}.lrentdat --> (Failed allocate temp buffer for file data.)`. Не хватило памяти под буфер при чтении файла мира. В списке модулей того лога ещё были `.bak/.patched`.
- **Память сейчас** (игра запущена в 20:10, через ~35 мин): Virtual 3553 МБ, Private 2609 МБ, WorkingSet 2218 МБ, **PeakVirtual 3926 МБ** при пределе 4096 МБ для 32-битного LAA-процесса. Это практически потолок адресного пространства, такой вылет должен быть близко.
- Запущена фоновая запись памяти каждые 10 с в `G3-setup\memlog.csv` (PowerShell, Get-Process, только чтение). Остановится сама, когда игра закроется.
- Рабочая гипотеза: обе беды связаны с исчерпанием адресного пространства 32-битной игры со временем (много модов и текстур). Карта ломается от AV при рисовании текста в момент давления на память, игра падает при следующем неудачном выделении. Не доказано. Проверка: сопоставить время сбоя карты и вылета с memlog.
- Логи второго прогона (ItemMapDiag, EscEndDialog, QuickSleep, d3d9, Lastlog_GE3 от 03:33) скопированы в `G3-setup\backup\diag-run2-20261129\` перед перезапуском игры: при запуске логи перезаписываются.

### Вылеты: разбор дампов (2026-11-29, ~21:35)
- Третий запуск (PID 13464, 20:49:34–21:31): память росла 1523 → 2993 (20:53) → 3533 (21:03) → 3729 (21:28) → **4018 МБ** в 21:31:01. В 21:31:04 вылет, дамп `CrashDumps\Gothic3.exe.13464.dmp`: AV в `ntdll.dll+AD506`, запись по 0x000A08B8 (ESP 0x000A1370). Скрипты не выгружены, то есть вылет посреди игры. Lastlog_GE3.log не обновился. По объёму это, скорее всего, исчерпание адресного пространства (предел 4096 МБ). Без символов точнее не определить.
  ItemMapDiag.log этого запуска потерян: пользователь сразу перезапустил игру, и лог перезаписался. Карта в этом запуске, по memlog, работала до вылета (подтвердить у пользователя).
- **Ошибка моей диагностики:** дампы 20:04:32, 20:06:24, 20:08:40 и 20:49:11 (выходы из игры) — это AV «execute» по адресу `Script_ItemMapDiag.dll+0x13E0` (= `VectoredHandler`) в уже выгруженном модуле. Script.dll выгружает скриптовые DLL при выходе, а v1.0 не снимала обработчик исключений и не останавливала поток. Первое же исключение при завершении попадало в выгруженный код. Эти 4 вылета вызвал Script_ItemMapDiag 1.0, а не игра.
- Исправлено в **Script_ItemMapDiag 1.1:** модуль закрепляется (`GetModuleHandleEx PIN`), экспорт `ScriptUnload` снимает обработчик, останавливает поток (ждёт до 2 с) и закрывает лог. В `DLL_PROCESS_DETACH` обработчик тоже снимается. Собрано: 141 312 байт, SHA-256 DB0C93CA6E94237C5B145024DB9FD3D0D47F64836AF3E71AAB8DBFF3221F9479. Пока лежит в `ItemMapDiag\build\Release`, не установлено: игра запущена, и файл занят.
- Запись памяти теперь непрерывная: следит за всеми запусками Gothic3, пишет в `memlog.csv`, сама прекращается после 6 ч без игры.

### Вылет 22:36:06 (четвёртый запуск, PID 5172, 21:31:08–22:36)
- `Lastlog_GE3.log` 22:36:06, тот же текст, что в 03:33: `FATAL ERROR: Module: SysDyn_{9A103CC2-…}.lrentdat --> (Failed allocate temp buffer for file data.)`. Копия сохранена в `backup\diag-run2-20261129\Lastlog_GE3_2236.log`.
- Память (memlog): 3183 МБ уже через 4 мин после старта, 3607 (21:55), 3848 (22:15), перед вылетом 3766 МБ, **PeakVirtual 3930 МБ**. Вылет случился ниже 4096 МБ: не нашлось непрерывного куска под буфер файла. Это фрагментация почти заполненного 32-битного адресного пространства.
- Карта в этом запуске не ломалась (ItemMapDiag: открывалась в 21:31 и 22:04, `!!!` нет).
- Вывод: оба вылета «через какое-то время» (03:33 и 22:36) — это исчерпание адресного пространства. Вылет 21:31 (4018 МБ, ntdll), вероятно, тоже. Поломка карты — отдельная проблема с той же предпосылкой (долгая игра), её связь с памятью не доказана.
- **Установлен Script_ItemMapDiag 1.1** (после закрытия игры с ошибкой 22:36): `scripts\Script_ItemMapDiag.dll` SHA-256 DB0C93CA…F9479, 1.0 сохранена в `G3-setup\backup\Script_ItemMapDiag.v1.0.dll` (13914CF6…, сверено). Нового дампа при закрытии окна ошибки нет. В игре 1.1 ещё не запускалась: проверить, что в конце `ItemMapDiag.log` появилась строка `unload: handler removed, logger stopped` и что при выходе нет нового дампа в `CrashDumps`.
- Скриншоты пользователя от вылета 21:30–21:31 (PID 13464, 4018 МБ): два окна `Debug Assertion Failed!` из обработчика вылетов игры. Первое: `CrashHandler.cpp` line 519, `Expression: 0`. Второе: `TLHELPProcessInfo.cpp` line 184, `((HANDLE)(LONG_PTR)-1) != hModSnap`. Оба с `Last Error 0x1F` («Присоединенное к системе устройство не работает»). Это значит, что обработчик вылетов сам не смог собрать отчёт: `CreateToolhelp32Snapshot` вернул ошибку. Поэтому Lastlog_GE3.log не обновился. Такой отказ ожидаем, когда адресное пространство процесса почти исчерпано (4018 из 4096 МБ). Это подтверждает, что вылет 21:31 той же природы, что 03:33 и 22:36: кончается память, а не ошибка конкретного мода.

### Карта адресного пространства: MemMap.ps1 (2026-11-29, ~22:43)
- `G3-setup\ItemMapDiag\tools\MemMap.ps1`: PowerShell + C# (Add-Type), только `OpenProcess(QUERY_INFORMATION|VM_READ)`, `VirtualQueryEx`, `GetMappedFileNameW`. В игру ничего не пишет. Ждёт запуска Gothic3 (до 6 ч), раз в 120 с пишет строку в `G3-setup\memmap.csv` (занято/свободно, самый большой свободный блок, число свободных блоков ≥1 МБ, image/mapped/private) и разбивку в `G3-setup\memmap_details.txt` (частные выделения по размерам, выделения ≥64 МБ, крупнейшие mapped-файлы и модули). Останавливается при выходе из игры.
- Проверено на 32-битном `SysWOW64\ping.exe`: работает. У процесса без LAA верхние 2 ГБ показываются как один зарезервированный блок 2048 МБ, у Gothic3 (LAA) такого не будет. Заодно видно, что в 32-битные процессы внедряются модули антивируса (`atcuf32.dll`, `bdhkm32.dll`, Bitdefender), в игре они тоже занимают место.
- Запущен в фоне вместе с memlog.csv.
- На что смотреть: `LargestFreeMB` перед вылетом (если он маленький, это фрагментация), что растёт со временем (private ≥64 МБ = драйвер или текстуры, mapped = файлы данных или DXVK, image = модули).

### Пятый запуск (22:42–, диагностика 1.1 + MemMap): карта сломалась в 23:28:59
- Та же сигнатура: 3 × AV в `GUI.dll+52EA1` (чтение 0 / 3616698E / 0), счётчик 0 → 3, флаг disabled 0 → 1. Лог сохранён в `backup\diag-run2-20261129\ItemMapDiag_run5.log`.
- **Память в этот момент в порядке:** MemMap 23:29:06 показывает занято 3348 МБ, свободно 748 МБ, **самый большой свободный блок 598 МБ**. Значит, поломка карты НЕ вызвана нехваткой памяти, это отдельная причина. Сохранений рядом нет (ближайшие 23:28:06 и 23:29:22), в прошлые разы тоже.
- **Механизм поломки карты (разбор вставки CP в GUI.dll по байтам):** `60 pushad / 31 C9 / 8B 54 E4 28 mov edx,[esp+28h] / 66 81 7D 64 87 DC cmp word [ebp+64h],0DC87h / 74 18 je … / … / 66 81 7D 64 87 DC / 75 67 jne / 8B BA 9C FE FF FF mov edi,[edx-164h] / 8B 07 mov eax,[edi]` ← AV здесь (GUI+52EA1). Вставка решает, кто её вызвал, только по младшим 16 битам значения в стеке `[ebp+0x64]` (0xDC87, видимо, младшая часть адреса возврата нужного места в игре), и если совпало, разыменовывает указатель из стека вызывающего. Когда текст рисует ItemMap, в этом слоте лежат данные ItemMap, и если их младшее слово случайно равно 0xDC87, вставка читает мусор → AV. Мусорные адреса (0, 0x8FC, 0x80000001, 0x3616698E) соответствуют этому.
- **Когда ItemMap рисует текст при закрытой карте:** функция 0x10002D70 работает, только если взведён флаг `+0x695DA`. Это активная метка (waypoint) на HUD: проекция цели на экран и подпись с именем и расстоянием. Без метки текст не рисуется, и сбой невозможен. Значения в стеке зависят от экранных координат метки, то есть от движения игрока, поэтому совпадение 0xDC87 рано или поздно случается. Отсюда «через какое-то время». А «раньше редко, теперь постоянно» объяснимо, если метка теперь включена почти всегда (проверить у пользователя).
- **Память (MemMap 22:43–23:29):** через 2 мин после старта занято 2722 МБ. В процессе загружены **два видеодрайвера Vulkan**: `nvgpucomp32.dll` 89 МБ + `nvoglv32.dll` 26 + `nvapi_impl` 5 (NVIDIA) и `amdvlk32.dll` 86 МБ (AMD). Модули всего 320 МБ. Частные выделения ≥64 МБ: 5×128 + 96 МБ постоянно (похоже на кучи драйвера или DXVK), иногда кратковременно +320 МБ (23:13, 23:17, тогда самый большой свободный блок падает до 310–332 МБ). Частные выделения 4–16 МБ: 1126–1154 МБ в 209–213 кусках. Разбор продолжу.
- Пользователь подтвердил: в момент поломки 23:28:59 на HUD была включена метка ItemMap. Гипотеза «сбой только при активной метке» подкреплена, но ещё не проверена контрольным прогоном без меток.
- 23:40: пользователь закончил на сегодня. Открытые варианты: (1) контрольный прогон без меток около 1 ч; (2) самосборный мод, сбрасывающий флаг и счётчик ItemMap после сбоя; (3) правка проверки во вставке GUI.dll (сначала выяснить, для чего она нужна). Диагностика `Script_ItemMapDiag 1.1` остаётся установленной. Фоновые memlog/MemMap остановятся при выходе из игры. После выхода проверить: строка `unload:` в ItemMapDiag.log, нет нового дампа в CrashDumps.
- Выход из игры 23:33:51 с диагностикой 1.1: **нового дампа в CrashDumps нет**, Lastlog_GE3 не обновлялся (22:36), то есть вылета при выходе больше нет. Строки `unload:` в ItemMapDiag.log нет: `ScriptUnload` у этой DLL, видимо, не вызывается (или вызывается, когда процесс уже завершается и лог не дописан). Чистый выход обеспечили закрепление модуля (PIN) и снятие обработчика в `DLL_PROCESS_DETACH`. MemMap и memlog завершились сами.

## Шестой запуск: контрольный прогон без меток (2026-12-01 15:41)

Цель: около 1 ч игры без меток ItemMap. Если карта не сломается, это подтвердит, что причина во вставке CP в GUI.dll при активной метке. Включены memlog.csv (раз в 10 с) и MemMap (раз в 2 мин, memmap.csv / memmap_details.txt). Диагностика Script_ItemMapDiag 1.1 на месте.


### Вылет 16:48 (шестой запуск)

- Lastlog: FATAL ERROR, SysDyn_{9A103CC2-...}.lrentdat, «Failed allocate temp buffer for file data». Это тот же вылет, что в 03:33 и 22:36: кончилось адресное пространство. В статистике: свободно 154 МБ из 4095, у LARGE-кучи неудачных выделений 72 из 72.
- MemMap 16:48:42: занято 3910 МБ, крупнейший свободный блок 36 МБ. Частная память 2930 МБ, из них крупные выделения 128×5, 96, 71. Видеодрайверы: nvgpucomp32 89 МБ, amdvlk32 86 МБ.
- Карта без меток проработала 15:42–16:48 без сбоев (флаги ItemMap ни разу не менялись), но U нажимали всего 4 раза, последний в 16:05. Это довод в пользу версии с меткой, но слабый.
- Логи сохранены в backup\diag-run6-20261201.


### Разбор памяти (по шестому запуску, ничего не менялось)

Рост (MemMap, раз в 2 мин): старт 1464 МБ → 15:50 3282 → 16:10 3676 → 16:48 3910 (крупнейший свободный блок 36 МБ). Растут почти только частные куски по 4–16 МБ: 29 шт./198 МБ → 281 шт./1453 МБ, и они не освобождаются. Судя по статистике движка в Lastlog, это его собственные кучи (SMALL 852 МБ, MID 860 МБ «windows»). Внутри SMALL при этом 346 МБ свободно: память раздроблена, а ОС её назад не получает. Постоянные блоки: 128×5 + 96 МБ (96 МБ = BUFFER-куча движка), модули 320 МБ, из них nvgpucomp32 89 и amdvlk32 86 МБ.

Что влияет и можно уменьшить:
1. Дальность в ge3.INI увеличена относительно CP 1.75 (ge3_cp_1_75_backup.ini). Правка сделана до 28.11 18:52, кем — неизвестно. Изменения: fFarClippingPlane_High 10000→17000; LowPolyMesh_High 100000→140000; VegetationViewRange VeryHigh 7500→17000 (в UserOptions выбран 4 = VeryHigh); Render.PrefetchGridCellSize 10000→14000; Entity.ROI 4000→5000; RangedBaseLoDOffset_VeryHigh 800→1200. Площадь подгружаемого мира растёт как квадрат дальности: растительность ≈×5, объекты ≈×2,9. Предположительно это главный рычаг.
2. Драйвер AMD Vulkan (Radeon 860M, встроенная графика) грузится в процесс игры, хотя рисует NVIDIA: загрузчик Vulkan подгружает все драйверы. Можно отключить только для игры переменной VK_LOADER_DRIVERS_DISABLE при запуске (нужен .bat). Экономия ≥86 МБ кода плюс его выделения.
3. paru.ini Game.MaxSaveGameSize=320 (по умолчанию 192). Буфер сохранения нужен одним куском. Ранее виденные всплески +320 МБ, вероятно, от него. Сохранения весят 5,6 МБ в сжатом виде.
4. DXVK 3.1.1: в Gothic3_d3d9.log 75 раз «Cannot create texture», видимо, тоже от нехватки адресов. Настройки памяти DXVK не заданы.
5. TextureQuality=3 (кэш текстур 350 МБ против 96 на уровне 2) — заметно ухудшит картинку, на крайний случай.

### Перепроверка причины поломки карты (2026-12-01)

- Обе зафиксированные поломки (20:38 и 23:28, 29.11) одинаковы: 3 исключения AV за один кадр по GUI.dll+52EA1 (`mov eax,[edi]`). Цепочка: Script_ItemMap+034A2/03563 → GFC+022D1 (DrawText) → SharedBase+6D353 → GUI+0D099 → вставка CP GUI+52E6C. После этого ItemMap ставит флаг «выключен» (ownExc 0→3, DISABLED 0→1), и U блокируется до перезапуска.
- Вставка CP (заново дизассемблирована через capstone): `cmp word [ebp+64h],0DC87h` проверяет младшие 16 бит адреса возврата где-то выше по стеку. Затем `mov edi,[edx-164h]; mov eax,[edi]; cmp ax,8494h` — проверка класса объекта по младшим 16 битам vtable. 16 бит взяты, видимо, намеренно: DLL грузятся по адресам, кратным 64 КБ, поэтому младшие 16 бит адреса не меняются при перемещении модуля. Подходящий «свой» вызов — GUI+1DC82 (`call GUI+0BFC0`, возврат 1001DC87). Остальные совпадения …DC87 в других модулях случайны.
- Когда вызывает ItemMap, в этой ячейке стека лежит какое-то его локальное значение, и иногда его младшие 16 бит случайно равны DC87. Тогда вставка читает мусор и падает.
- Поправка к прошлой оценке: прогон без меток — довод сильнее, чем «слабый». Исключение возникает при рисовании текста метки в каждом кадре, а не при нажатии U. С меткой карта ломалась через 28 и 46 мин, без метки 66 мин без поломки.
- Не проверено: что именно ItemMap держит в этой ячейке (координата, счётчик?). От этого зависит, поможет ли мод «сброс флага»: если значение держится, флаг будет сразу выставляться снова. Проверить можно, дописав в диагностику запись [ebp+64h] из контекста исключения.

### Диагностика 1.2 (собрана, не установлена)

- Что добавлено: при исключении обработчик дополнительно сохраняет EDX, границы стека и 16 слов [ebp+40h..ebp+7Ch]. В лог пишутся строки `slot:`: значение [ebp+64h] (как hex, float и int, плюс куда указывает — стек или модуль) и всё окно, нужная ячейка помечена `*`. Читается только стек текущего потока, перехватов по-прежнему нет.
- Сборка: build\Release\Script_ItemMapDiag.dll, 141 824 байт, SHA-256 2478679BE4A70EA47E2E223C5B463C3131B7793B104922AFBD871F284EE1D242.
- Не установлена: игра была запущена. Ставить после выхода из игры, перед этим сохранить 1.1 в backup\Script_ItemMapDiag.v1.1.dll.
- План проверки: играть с меткой до поломки карты, потом сохранить ItemMapDiag.log до перезапуска.

### Седьмой запуск (16:51–17:43) и установка 1.2

- ItemMapDiag 1.1: строк `!!!` нет, карта не ломалась. Лог и Lastlog сохранены в backup\diag-run7-20261201.
- Вылет 17:43:55 — снова «Failed allocate temp buffer for file data». Доступно 192 МБ виртуальной памяти, у LARGE-кучи неудачных выделений 50 из 50.
- Важное: во всех 4 вылетах (03:33, 22:36, 16:48, 17:43) падает чтение одного и того же файла: G3_World_01/SysDyn_{9A103CC2-4190-4DB3-9618-0419E5445AAD}.lrentdat из Projects_compiled.m17. Мод «Баланс» — путь сборки в пакете: «Моддинг_г3\Файлы\Файлы модов\Баланс». Этот файл — динамический слой всего мира. Распакованный он весит 71 МБ (сжатый 4,4 МБ, zlib), в оригинальном .pak — 76,2 МБ без сжатия; в m00/m09/m16 его версии 70–74 МБ. Значит, сам размер — норма Gothic 3, а не ошибка мода. Но для чтения нужен один свободный кусок не меньше ~71 МБ, и при раздробленной памяти его нет (в 16:48 крупнейший кусок был 36 МБ).
- Когда игра читает этот файл, пока не выяснено. Сохранения в Documents\Gothic3 (G3_World_01_NNNN) пишутся каждые 1–3 мин, поэтому совпадение с ними ничего не доказывает. Нужно спросить пользователя, что он делал в момент вылета (загрузка, переход и т. п.).
- 1.2 установлена: 1.1 (DB0C93CA…) сохранена в backup\Script_ItemMapDiag.v1.1.dll, в scripts лежит 2478679B…, экспорты _ScriptInit@0/_ScriptUnload@0 на месте.

### Восьмой запуск (17:46–18:46): вылет при быстрой загрузке

- Пользователь: вылет сразу после быстрой загрузки сохранения. Lastlog 18:46:30 — опять SysDyn_{9A103CC2…}.lrentdat из Projects_compiled.m17, «Failed allocate temp buffer for file data». Доступно 196 МБ виртуальной памяти, у LARGE-кучи 24 неудачных выделения из 24. memlog: в 18:46:30 всплеск 3815 → 3900 МБ.
- Вывод: этот файл (71 МБ, нужен одним куском) читается при загрузке сохранения, когда мир перестраивается. Через 50–60 мин игры такого куска уже нет. Вероятно, прошлые вылеты тоже пришлись на загрузки.
- Практическое правило: после долгой игры загружать сохранение через перезапуск игры. В свежем процессе свободный кусок больше 1,7 ГБ.
- ItemMapDiag 1.2: карта не ломалась. Одно постороннее C++-исключение в KERNELBASE в 18:08, к ItemMap не относится. Логи — backup\diag-run8-20261201.

### Девятый запуск (18:48–19:00): вылет «на ровном месте» — переполнение стека из-за колёсика мыши

- Отчёт игры не записан (Lastlog от 18:46). Windows сохранила дамп CrashDumps\Gothic3.exe.13852.dmp (19:00:49), копия в backup\diag-run9-20261201 вместе с ItemMapDiag_run9.log и Gothic3_d3d9.log. Память была в норме: 3,0 ГБ занято.
- Исключение: C0000005, чтение 000A0000 в ucrtbase+69397 (`test [eax],eax` — проба стека, _chkstk) в главном потоке, когда DXVK писал в свой лог (d3d9+520F81 → _write). Стек главного потока занят на 0xFE744 из 0x100000 (Gothic3.exe: stack reserve 1 МБ), то есть стек переполнен.
- Чем он заполнен: бесконечная рекурсия в GUI.dll, цикл из 8 звеньев повторился 5356 раз: GUI+D880 (разбор сообщений мыши 0x200–0x20D) → обработчик окна ~GUI+23830 → CFFGUIModule::DefMsgProc (GUI+2CC0) → GUI+14237 → GUI+DDF0 → GUI+E055 → GUI+D8E0 → GUI+141A9 → снова GUI+D880.
- Сообщение 0x20A — WM_MOUSEWHEEL, wParam 00780000 (одно деление вверх), точка в окне (462,215). Начало цепочки: d3d9 (перехват оконной процедуры DXVK) → user32 → Engine+38F0 (WndProc) → Game+13EB6 → Engine+174B6 → Engine+DFBBE → GUI+2AD0 → GUI+1889 → цикл.
- Модов (Script_*) в стеке нет, вставок CP в звеньях цикла тоже нет. Какое окно гоняло сообщение, по дампу не определить: память кучи в него не попала. Карта (ItemMap) открывалась в 18:59:52–55, ошибок у неё нет.
- Нужно узнать у пользователя: что было на экране и крутил ли он колёсико (инвентарь, торговля, меню, карта?).
- Пользователь: в момент вылета был просто мир игры, без открытых окон. Значит, колёсико в мире попадает в окно HUD (интерфейс поверх мира), и сообщение зацикливается. Какое окно — неизвестно.


### Десятый запуск (19:01–19:14): поломка карты с меткой, диагностика 1.2 записала значение

- 19:14:01: 3 исключения за один кадр по GUI+52EA1 (вызовы из ItemMap+034A2 ×2 и +03563), затем ownExc 0→3, DISABLED. Лог: backup\diag-run10-20261201.
- [ebp+64h] = 4305DC87 = float 133.861. Соседние значения тоже float: 43EBD548 = 471.67, 41F00000 = 30.0, 45B50A60 = 5793.3, 3F800000 = 1.0. Это локальные переменные ItemMap при рисовании подписи метки — похоже на экранные координаты (x=133.86, y=471.67). Младшие 16 бит float — это дробная часть, они меняются при малейшем движении камеры. Поэтому совпадение с DC87 случайно, примерно 1 к 65536 на вызов. Все 3 вызова в кадре видят одно и то же значение, поэтому сразу набирается 3 исключения.
- Выводы для исправления:
  (a) Мод «сброс флага» сработает: при движении значение меняется. Но если игрок стоит неподвижно и метка видна, исключения будут повторяться каждый кадр.
  (c) Лучше: свой мод, который в памяти (не в файле) заменяет 16-битную проверку CP на полную: [ebp+64h] == база GUI.dll + 1DC87. В этом запуске GUI.dll загружена по 00C80000, а не по 10000000, поэтому CP и сравнивает только 16 бит. Сначала нужно подтвердить, что законный вызывающий действительно GUI+1DC87: мод будет считать совпадения и писать их в лог.

### Статическая проверка «законного» вызывающего вставки CP (не подтвердилась)

- Вставка GUI+52E6C вызывается только из GUI+CFF0 (D094, D268). CFF0 строит кадр через `push ebp; mov ebp,esp; and esp,-8`, поэтому [ebp+64h] — это 0x60 байт выше её адреса возврата. Прямых вызовов CFF0 нет: это метод vtable (DrawText), его вызывают и GFC (путь ItemMap), и GUI.
- Проверил предполагаемую цепочку GUI+1DC82 → BFC0 → BAE0 → вставка CP GUI+52E1E (`jmp [edi+1Ch]`) → CFF0. При R = слот с 1DC87 ячейка [ebp+64h] получается R-8 или R-0Ch (BAE0 выравнивает стек на 8), но не R. Значит, GUI+1DC87 — НЕ тот вызов, ради которого CP делал проверку. Прежнее предположение неверно.
- Остальные совпадения …DC87 (Engine+7DC85 `call edx`, Game+7DC81, моды) статически не разобрать без долгого подсчёта кадров; к тому же выравнивание `and esp,-8` даёт разброс в 4 байта.
- Вывод: исправление «полной проверкой адреса» нельзя делать, пока законный вызывающий не узнан из работающей игры. Для этого нужна проверка с перехватом входа во вставку: записывать полное значение [ebp+64h] и результат проверки vtable, а поведение оставлять прежним. Это правка кода в памяти (не в файлах), нужно согласие пользователя.

### Диагностика 1.3 (собрана, ждёт выхода из игры) — с разрешения пользователя наблюдает вставку CP

- При запуске сверяет 15 байт GUI.dll+52E6C. Если совпадают, заменяет в памяти первые 7 байт (`pushad; xor ecx,ecx; mov edx,[esp+28h]`) на `jmp InsStub; nop; nop`. Файлы не меняются.
- InsStub: `lock inc` счётчика вызовов; если word [ebp+64h]==DC87 — pushad/pushfd и вызов OnInsMatch(ebp, entry esp); затем те же 3 исходные инструкции и `jmp GUI+52E73`. Проверено по дизассемблеру: OnInsMatch — stdcall, `ret 8`.
- OnInsMatch записывает полное значение [ebp+64h], [ebp+4] (кто вызвал CFF0) и проходит ли вторая проверка CP (vtable & FFFF == 8494). Память читает через VirtualQuery + защищённое чтение; VEH пропускает исключения этого потока во время проверки. До 64 разных пар значений.
- В лог: `cp-check NEW ...` при первом появлении, `cp-check summary` раз в минуту.
- Сборка: 143 360 байт, SHA-256 1FD5ACFCDB16C4B532567E6066232C0D908CEA6107654E1B25BAB63706A77D6E. Не установлена — игра запущена. Перед установкой сохранить 1.2 в backup\Script_ItemMapDiag.v1.2.dll.

### Двенадцатый запуск (19:29–19:34, диагностика 1.3): законный вызывающий подтверждён

- cp-hook встал (GUI.dll по 00D20000). За 5 минут вставка вызвана 2 715 051 раз. Совпадений младших 16 бит было ровно два вида:
  1. [ebp+64h]=00D3DC87 = GUI.dll+1DC87, CFF0 вызвана из GUI+BB83 (через BAE0). Так было 296 756 раз, вторая проверка (vtable 8494) прошла 177 836 раз. Это и есть законный вызывающий — догадка про GUI+1DC87 верна. Мой статический подсчёт смещения ошибся, вероятно из-за выравнивания и кадров, которые я не учёл.
  2. [ebp+64h]=414EDC87 = float 12.9288, CFF0 вызвана из GFC+022D1 (ItemMap). 7 раз, vtable-проверка 0 раз. В 19:33:46 три из них дали AV по GUI+52EA1, и ItemMap выключился.
- Вывод: замена 16-битной проверки на полную ([ebp+64h] == база GUI + 1DC87) сохраняет все законные срабатывания CP и отсекает ложные от ItemMap.
- План мода-исправления: в памяти заменить 7 байт по GUI+52E6C переходом в заглушку: `pushad; xor ecx,ecx; mov edx,[esp+28h]; cmp dword [ebp+64h], GUI+1DC87; je GUI+52E93; jmp GUI+52E7B`. Ветка 52E7B — та же, что при несовпадении (проверка второго вызывающего 7AF3). Перед правкой сверять байты.
- Лог: backup\diag-run12-20261201.

### Мод-исправление Script_ItemMapCPFix 1.0.0 (собран, ждёт выхода из игры)

- Перепроверка перед написанием:
  (1) 5 минут игры — не все окна, поэтому мод отсекает только значения, которые не являются адресом возврата. Проверка: VirtualQuery → MEM_IMAGE, исполняемая страница, перед адресом инструкция call. Неизвестные настоящие адреса оставляют поведение CP прежним и пишутся в лог.
  (2) Вторая 16-битная проверка CP ([ebp+24h]==7AF3) не тронута: сбоев по ней не замечено.
  (3) Диагностика 1.3 правит те же 7 байт, поэтому вместо неё возвращается 1.2 (только чтение).
- Как работает: сверяет 21 байт по GUI+52E6C и 7 байт по GUI+52E93. Заменяет в памяти 7 байт на `jmp Stub; nop; nop`. Stub: те же `pushad; xor ecx,ecx; mov edx,[esp+28h]`. Если младшее слово ≠ DC87 → GUI+52E7B (как раньше). Если == GUI+1DC87 → GUI+52E93 (как раньше). Иначе Decide: адрес возврата → 52E93 с записью в лог, не адрес → 52E7B с записью в лог. Модуль закреплён (PIN), потоков и VEH нет. Лог: ItemMapCPFix.log в папке игры.
- Машинный код проверен dumpbin: адреса переходов совпадают (g_uMatch=GUI+52E93, g_uNoMatch=GUI+52E7B), Decide — `ret 4`, _ScriptInit@0 экспортирован.
- Исходники: G3-setup\ItemMapCPFix. Сборка: 130 560 байт, SHA-256 6EA22087B989162E5717B00DD30E14DFE98F7E1392EE3A167F167A04ADF49D59.
- Установка после выхода из игры: Script_ItemMapDiag 1.3 → backup\Script_ItemMapDiag.v1.3.dll; 1.2 → scripts; Script_ItemMapCPFix.dll → scripts. Удаление: перенести Script_ItemMapCPFix.dll в backup.
- Установлено 2026-12-01 20:08: scripts\Script_ItemMapCPFix.dll (6EA22087…), scripts\Script_ItemMapDiag.dll = 1.2 (2478679B…), 1.3 в backup\Script_ItemMapDiag.v1.3.dll. Проверка: после запуска в ItemMapCPFix.log должна быть строка «now compares the full address»; играть с меткой, ждать строк «prevented a false CP match», а в ItemMapDiag.log не должно быть строк `!!!`.


## 2026-12-01: DialogHotkeys — выбор реплики клавишами 1–9 (новый мод)

Задача пользователя: из-за прокачанного воровства у любого NPC первым пунктом стоит реплика, и каждый раз приходится вести к ней мышь. Нужно выбирать реплику N клавишей N.

### Задумка
- Взять строку N прямо из списка на экране (`gCHUDListCtrlDialog`, vtable ищется по RTTI через `EscEndDialog\mod\EscEndDialogLocate.h`) и выполнить её тем же путём, что щелчок мышью (Game+0x9EE20 → `ExecuteDialogInfo`).
- Объект списка ловить через перехват экспортов GFC.dll `CFFGFCListCtrl::InsertItem(SFFGUIListCtrlItem const&)` / `DeleteAllItems`, отбирая по vtable. Game.dll импортирует обе функции.
- Клавиши читать вводом движка (`eCKeyboard::KeyPressed`), только при `GetActivePage() == gEGamePage_Dialog`, как ExitHotkey в EscEndDialog.

### Диагностическая DLL Script_DialogHotkeysDiag (только лог)
- Исходники: `G3-setup\DialogHotkeys\diag\`. SDK `EscEndDialog\gothic3sdk`, сборка офлайн (зависимости из `EscEndDialog\mod\build\_deps`), Win32/Release без ошибок. Из интернета ничего не скачивалось.
- Перехваты только пишут лог и вызывают оригинал: `CFFGFCListCtrl::InsertItem`/`DeleteAllItems` (запоминает список диалога), `ShowDialogManager`, `ExecuteDialogInfo`, `OnEndInfoManager`. Компонент движка каждый кадр читает клавиши 1–9, NUM 1–9, SPACE, RETURN и при нажатии в диалоге пишет, какую строку выбрал бы мод, все строки списка (порядок на экране) и порядок `GetAvailableInfo`.
- Установлена как НОВЫЙ файл `scripts\Script_DialogHotkeysDiag.dll`, 433 664 байта, SHA-256 102B73D44A1B3B93B7481547B34B1615B6F19E7E3CFF9603E13F17436D04ACD7. Ничего не перезаписано.
- Лог: `<игра>\DialogHotkeys_debug.log` (перезаписывается при каждом запуске).
- Откат: перенести `scripts\Script_DialogHotkeysDiag.dll` в `G3-setup\backup`.
- Следующий шаг (пользователь): проверка в игре, см. чек-лист в чате.

### Результат диагностики (2026-12-01, запуск 20:53:30, лог `DialogHotkeys_debug.log`)
- Все перехваты `ok`. Поиск по RTTI дал те же адреса, что у EscEndDialog (список Game+2D5E14, путь щелчка Game+9EE20).
- Объект списка за весь разговор один (EB37D2E8), его ловит уже `DeleteAllItems` при первом показе меню.
- Порядок строк на экране **совпадает** с `GetAvailableInfo(i)` во всех показанных меню (главное меню кузнеца Skalveram: 3 пункта; подменю обучения: 2 пункта; возврат).
- Щелчок мышью: `GetSelectionMark` перед `ExecuteDialogInfo` равен номеру щёлкнутой строки (строка под курсором).
- Клавиши 1, 2, NUM 1, NUM 7, SPACE доходят до ввода движка при открытом меню реплик (page 6). В торговле page 5, вне диалога page -1.
- Внимание: в подменю учителя строка 0 — платный урок («Как заточить клинок? (10 Оч. обучения, 1500 золота)»). Случайное нажатие стоит дорого, так же как случайный щелчок. Поэтому мод должен срабатывать на отпускание клавиши и только если её нажали уже при показанном меню.
- Пока не известно (спросил пользователя): делала ли игра что-то сама на 1/2 в диалоге (быстрые слоты).
- Ответ пользователя: быстрые слоты в диалоге не работают, то есть игра сама ничего не делает на 1–9. «Съедать» нажатие не нужно.

### DialogHotkeys 1.0.0 (2026-12-01)
- Исходники: `G3-setup\DialogHotkeys\{mod,tests,package}`. Сборка офлайн, как у QuickSleep; Win32/Release без ошибок. Юнит-тест `mod\build\tests\Release\DialogHotkeys_UnitTest.exe`: 21 PASS, 0 FAIL.
- Как работает (только экспорты Game.dll, без адресов и без GFC): перехваты `StartInfoManager`, `ShowDialogManager` (меню показано, номер меню +1), `ExecuteDialogInfo` (любой выбор, мышью/ESC/модом, закрывает меню), `OnEndInfoManager`, `OnProcess` (каждый кадр диалога читает клавиши движка). Клавиша N при отпускании → `ExecuteDialogInfo(GetAvailableInfo(N-1))`, как щелчок мышью.
- Защита (`DialogHotkeysLogic.h`): засчитывается только отпускание клавиши, нажатой при уже показанном и том же меню. Если клавишу держали, пока NPC говорил, или меню сменилось (подменю учителя с платным уроком в строке 1), ничего не происходит. Также не работает при открытом меню игры, меню F10, ожидании скрипта и на странице, отличной от диалога (торговля).
- Настройки `Ini\DialogHotkeys.ini` [Main]: Enabled, DigitKeys (1–9), NumpadKeys (NUM 1–9), все по умолчанию true. Страница F10 'DialogHotkeys' с теми же тремя флажками, «Save» пишет ini.
- Установлено как НОВЫЕ файлы: `scripts\Script_DialogHotkeys.dll` (376 320 байт, SHA-256 F353C493A82FC65C4C9765E87A7E1E736F513EFEDAE4F9736B4EE812B7A31D0F) и `Ini\DialogHotkeys.ini`. Ничего не перезаписано.
- Диагностика убрана: `scripts\Script_DialogHotkeysDiag.dll` → `backup\Script_DialogHotkeysDiag.1.0.dll`. Лог скопирован в `backup\DialogHotkeys_debug.20261201.log`. Оригинал в папке игры занят запущенной игрой; после выхода его можно перенести.
- Игра (Gothic3.exe) была запущена во время установки, поэтому мод заработает после перезапуска.
- Откат: перенести `scripts\Script_DialogHotkeys.dll` и `Ini\DialogHotkeys.ini` в `backup`.
- Не сделано: README/пакет Union+/тексты публикации (по образцу QuickSleep) — после проверки в игре.

### DialogHotkeys 1.0.0 — проверка в игре (2026-12-01, запуск 21:10:18)
- По `DialogHotkeys.log`: 1/2/3 и NUM 1 выбирают нужную строку (кузнец, меню из 10 пунктов). 9 и номера больше числа пунктов ничего не делают. 4 в меню из 4 пунктов выбирает «Закончить». F10: снять и вернуть «Keys 1-9» работает и сохраняется в ini. ESC (EscEndDialog) работает как раньше. Ошибок нет.
- Пользователь: при зажатой «1» и открытии подменю учителя урок при отпускании НЕ купился. Защита работает.
- Итог: мод работает. Осталось: README, пакет Union+, тексты публикации (по образцу QuickSleep).

### DialogHotkeys 1.0.0 — релиз и материалы публикации (2026-12-01)
- `DialogHotkeys\package\`: README/README_RU, DEVELOPMENT/_RU, CHANGELOG, Mod.ini (Category=Interface), StarterTab.ini (3 CheckBox, 5 языков), starter-readme RU/EN/DE/UK/PL, THIRD-PARTY-NOTICES, build-release.ps1 (по образцу QuickSleep).
- `DialogHotkeys\tests\`: Test-DialogHotkeys.ps1 (статический тест; на игре 0 FAIL, 0 WARN, 45 файлов), README.md (чек-лист 12 пунктов).
- Релиз собран без -Author (YOUR_NAME, по решению пользователя): `DialogHotkeys\release\DialogHotkeys-1.0.0\` (48 файлов), `DialogHotkeys-1.0.0.zip`, `DialogHotkeys-1.0.0-manual.zip`. DLL в релизе = установленная (SHA-256 F353C493…). Вкладка Union+ в UTF-16 LE с BOM. Source отдельно собирается (проверено во временной папке).
- publish: make-github-tree.ps1 и repo-root README/README_RU включают DialogHotkeys; дерево пересобрано (88 файлов, старое → backup\gothic3-script-mods.20261201_212426). Тексты: nexus_DialogHotkeys_EN, forum_RU_DialogHotkeys, worldofplayers_DialogHotkeys_DE_EN; «Also by me» в текстах Nexus двух других модов; ПРЕДЛОЖЕНИЕ_Union+ и CHECKLIST_RU дополнены.
- Ничего не опубликовано.

### Тринадцатый запуск (03.12, 19:46–20:17): исправление CP на месте, карта сломалась по другой причине

- ItemMapCPFix.log: в 19:46:43 проверка встала (GUI по 01AA0000, ожидаемый адрес 01ABDC87). Строк «prevented» за 30 мин нет: ложных совпадений не было.
- ItemMapDiag 1.2: в 20:16:40 AV «read 00000020» в d3d9.dll+10E2D7 (DXVK). Кадры: d3d9 … paru_s2+1B8BA → Engine+92598 → Engine+10A2D5, внутри ItemMap. ownExc 0→1, флаг DISABLED не выставлен. В 20:16:44 карта открылась, но без изображения: на скриншоте видны только надписи ItemMap («Category», «Scroll: Zoom map», «RMB: Place waypoint»).
- Gothic3_d3d9.log: «DxvkMemoryAllocator: Memory allocation failed, Size 134217728» (128 МиБ). Видеопамять при этом свободна: heap 0 7891 МиБ, выделено 3845, бюджет 7123. Не хватило 32-битного адресного пространства, чтобы отобразить кусок в 128 МиБ. Плюс 75 «Cannot create texture». Процесс: virtual 3709 МБ, пик 3962.
- Значит, 128 МиБ ×5 в частной памяти (MemMap) — это, видимо, куски DXVK. В строках d3d9.dll из настроек памяти есть: d3d9.textureMemory, d3d9.maxAvailableMemory, d3d9.allowDirectBufferMapping, d3d9.memoryTrackTest, dxvk.enableMemoryDefrag, dxvk.maxMemoryBudget, dxvk.zeroMappedMemory. Настройки размера куска (maxChunkSize) в 3.1.1 нет. Что делает каждая настройка в 3.1.1, без документации не проверить.
- В ItemMapDiag 1.2 есть 20 AV в собственном коде (+050C7, поток логгера): это защищённые чтения LooksLikeReturnAddress, ловятся внутри, на игру не влияют, только засоряют лог.
- Логи: backup\diag-run13-20261203.

### LagoSlavesFix 1.0.0 — фикс квеста «Рабы для Лаго» (2026-12-04)
- Проблема: квест `Sancho_Slaves` не сдаётся. Сдача идёт диалогом истощённого раба `Lago_Slave_03` (FILLER400, Infos.m18: CondPlayerKnows=Emaciated_Ready + CondOwnerNearEntity=FP_Lago_Stollen). Событие `Emaciated_Ready` ставит только Script_Game.dll OnEnterArea (раб входит в Nav_Zone_Lago_Stollen), OnLeaveArea снимает. У пользователя событие не срабатывало. Консольной команды для GameEvent нет.
- Мод: `G3-setup\LagoSlavesFix\mod` (SDK EscEndDialog, офлайн-сборка). Хук экспорта StartInfoManager: при начале диалога с Lago_Slave_03 и квесте в статусе Running ставит Emaciated_Ready до построения списка реплик. Условие «рядом с FP_Lago_Stollen» остаётся игровым. Лог: `LagoSlavesFix.log` (статус квеста, расстояние раба до штольни).
- Установлено: `scripts\Script_LagoSlavesFix.dll` (новый файл, ничего не перезаписано), SHA-256 4382CE5D…. Импорты проверены по Game/Script/SharedBase.dll — все есть.
- Откат: перенести `scripts\Script_LagoSlavesFix.dll` в `backup`. После сдачи квеста мод можно убрать.
- В игре не проверено.

### LagoSlavesFix 1.1.0 (2026-12-04)
- Проверка 1.0.0 в игре: флаг ставился («Emaciated_Ready SET»), но реплика сдачи не появлялась. Раб в момент разговора стоял в 37.8 и 26.3 м от `FP_Lago_Stollen`, а диалог требует «владелец рядом с FP_Lago_Stollen».
- 1.1.0: при разговоре с рабом (квест Running) у всех инфо с Owner=Lago_Slave_03 и Quest=Sancho_Slaves условие CondOwnerNearEntity очищается в памяти. Файлы не меняются, после перезапуска условие вернётся. В лог пишутся имена инфо, у которых условие снято.
- 1.0.0 → `backup\Script_LagoSlavesFix.1.0.0.dll`, лог → `backup\LagoSlavesFix.1.0.0.20261204.log`. Установлена 1.1.0. Импорты проверены.

### LagoSlavesFix 1.1.0 — проверка и удаление (2026-12-05)
- Квест «Рабы для Лаго» сдан (пользователь). Лог 09:47:33: флаг уже стоял, раб в 17.3 м от FP_Lago_Stollen; условие «рядом» снято у FILLER400 и FILLER887 (вторая реплика тоже его требовала).
- Мод больше не нужен: `scripts\Script_LagoSlavesFix.dll` → `backup\Script_LagoSlavesFix.1.1.0.dll`. Игра была запущена: DLL ещё загружена до выхода из игры. Лог скопирован в `backup\LagoSlavesFix.1.1.0.20261205.log`; оригинал `LagoSlavesFix.log` в папке игры занят игрой — перенести после выхода.
- Исходники остаются в `G3-setup\LagoSlavesFix\mod`.

### AutoSteal 1.0.0 — автолут QuickLoot обворовывает спящих (2026-12-05)
- Разбор Script_QuickLoot.dll: ручной квиклут обворовывает NPC в ZS_Sleep/ZS_MagicSleep при QuickLootSteal + Perk_MasterThief + AniState==Sneak + не в бою: GeneratePlunderInvFromTreasureSets (если ещё не сгенерирован) → TransferAllTo(герой). Автолут (O, функция 0x10001f50, радиус 750 см + LOS) делает то же только для IsDead/IsDown; спящие там только «не свидетели» (0x10001670). Флаг вкл/выкл автолута — байт 0x10068830.
- Мод: G3-setup\AutoSteal\mod (SDK EscEndDialog, офлайн-сборка). Хук экспорта gCSession::Process, раз в 0,5 с: герой крадётся + Perk_MasterThief + автолут QuickLoot включён (флаг ищется шаблоном cmp/mov/sete, ровно 1 совпадение) → всем спящим NPC в радиусе 300 см с прямой видимостью делает те же два вызова. Без проверки «в бою».
- Настройки: Ini\AutoSteal.ini [Main] Enabled / Radius / RequireSneak / RequireMasterThief / FollowQuickLootToggle. Лог: AutoSteal.log.
- Установлено: scripts\Script_AutoSteal.dll (новый файл), SHA-256 07326CBA…; Ini\AutoSteal.ini (новый). Импорты проверены по Script/SharedBase.dll — все есть. Копия: G3-setup\AutoSteal\release.
- Откат: перенести scripts\Script_AutoSteal.dll в ackup.
- В игре не проверено.
- Проверка перед игрой (2026-12-05): Script.dll PSInventory::TransferAllTo переносит и надетые вещи (без проверки слота) — у живого спящего NPC сняло бы броню/оружие. Заменено своим переносом по стекам: TransferAmountTo, пропуск GetSlotFromStack!=None, merchandise, категорий None/Spellbook/Skill (как у TransferAllTo). Спутники (Party.GetPartyLeader()==герой) не обворовываются.
- Флаг автолута QuickLoot (0x10068830) в .bss, пишется только хоткеем → после каждого запуска игры выключен, пока не нажать O (иконка). Это поведение самого QuickLoot; AutoLootingEnabled (0x10068824) лишь разрешает хоткей.
- Пробный запуск (черновик 2): install: ok, флаг найден. В лог добавлена диагностика state: (вкл/выкл автолута, крадётся, перк, число спящих в радиусе).
- Установлено: scripts\Script_AutoSteal.dll SHA-256 1F80DE61…; черновики в ackup\Script_AutoSteal.1.0.0-draft1/2.dll. Импорты проверены. Итоговая версия в игре не проверена.
- Сверка с QuickLoot (2026-12-05): набор вещей = как у PSInventory::TransferAllTo (обёртки GetAmount +0x3c, IsStackMerchandise +0x50==2, GetCategory→GetStackCategory совпадают с её проверками; перенос тем же TransferItemsTo, тип Normal). Game.dll TransferItemsTo снимает надетый стек со слота (UnlinkStackFromSlot) и переносит — QuickLoot раздевает NPC; у нас по умолчанию надетое пропускается, TakeEquipped=true = ровно как QuickLoot.
- Добавлены условия QuickLoot, которых не было: настройка QuickLootSteal (байт +0x63a6e) и флаг «герой в бою» (+0x68828) — читаются из памяти QuickLoot (шаблон проверки кражи: cmp [steal]; je; push "Perk_MasterThief" … cmp eax,3; jne; cmp [combat]). Если QuickLoot загружен, но шаблоны не найдены — мод ничего не крадёт.
- Установлено: SHA-256 B7544736…; предыдущая — ackup\Script_AutoSteal.1.0.0-draft3.dll. В игре не проверено.
- Тест пользователя (2026-12-05 23:11, версия draft4): мод сработал — 
obbed Gembak at 2.5 m: 1 stack(s) taken (5 болтов). Остальное: декорации категории None (QuickLoot тоже не берёт) и надетые арбалет/топор (draft4 пропускал надетое). Пользователь воспринял как «не работает» и попросил «в точности как QuickLoot, но автоматически».
- AutoSteal 1.0.0 (итог): мод хукает саму функцию автолута QuickLoot (не экспорт; Script_QuickLoot.dll+0x1f50, ищется по прологу 55 8B EC 81 EC .. 80 3D <флаг в бою> 00 53 56 57, ровно 1 совпадение; ecx = фокус или 0, 
et). После каждого вызова автолута (не чаще 200 мс) — ручная кража QuickLoot по всем спящим (ZS_Sleep/ZS_MagicSleep без учёта регистра, не мёртв/не оглушён) в 7,5 м с IsFreeLOS(...,true): условия QuickLootSteal, не в бою, Sneak, Perk_MasterThief; вызовы IsValid → GeneratePlunderInvFromTreasureSets (если не сгенерирован) → TransferAllTo(герой). Надетое берётся, спутники не исключаются (как у QuickLoot). Все условия автолута (пауза, меню, консоль, прыжок/плавание/PS_Interact, AllowInCombat/AllowWithItemInHands/AllowWhenTransformed, O) наследуются. Ini: только Enabled, Debug (F11 — телепорт к спящему, дамп инвентаря ближайшего NPC).
- Установлено: scripts\Script_AutoSteal.dll SHA-256 49BFE75A…, Ini\AutoSteal.ini с Debug=true (на время теста). Предыдущие: ackup\Script_AutoSteal.1.0.0-draft5.dll, ackup\AutoSteal.ini.draft5.
- ВАЖНО, настройки игры: движок при старте переименовывает Documents\gothic3\UserOptions.ini → __UserOptions.ini и обратно при открытии главного меню (защита от вылетов). Если при старте нет UserOptions.ini — берёт из __UserOptions.ini только ExtendedContent и делает AutoDetection (сброс: сложность Medium, клавиши по умолчанию). Мои принудительные закрытия игры оставили файл как __UserOptions.ini → запуск 23:08 прошёл со сброшенными настройками (тест пользователя тоже). Восстановлено: оригинал (4627 байт, Hard, 2560x1600, WindowMode=2) скопирован из ackup\__UserOptions.ini.before-autosteal-test в UserOptions.ini; автосгенерированный — в ackup\UserOptions.ini.autodetected-2026-12-05. Игру больше не убивать — только выход через меню.
- Тест в игре (2026-12-05 23:20, финальная версия 49BFE75A…): install: QuickLoot autoloot hooked - ready; при включённом O + подкрадывании обворованы Dimitar, Gembak, Agenak, Kulak (до 7 м). У всех остались только категория None (It_Meat, It_Fake*, Fist) и у Agenak торговое золото It_Gold x2550 merchandise=1 — ровно то, что пропускает TransferAllTo QuickLoot. Gembak лишился надетых It_Crossbow_Orc, It_Axe_OrcSword_01 и Bolt x5 (как при ручной краже QuickLoot). Без подкрадывания кража прекратилась (sneaking NO). Лог теста: G3-setup\AutoSteal\test-2026-12-05-AutoSteal.log. Debug выключен.
- После выхода через меню (2026-12-05): Documents\gothic3\UserOptions.ini на месте, байт в байт совпадает с оригиналом (Hard, 2560x1600, WindowMode=2, 44 секции клавиш). Настройки восстановлены полностью.

## 2026-12-05 AutoSteal: KeepTimeMultiplier
- TimeMultiplier сам гасит ускорение (байт on=0) при открытом меню, любой странице или инфо (gCInfoManager_PS+0x14). AutoSteal теперь перехватывает его update (найден по шаблону A0 f 84 C0 74 xx 32 C0 A2 f) и включает обратно после инфо/диалога или в течение 3 с после кражи; меню/страницы и F не трогает. В лог пишет причину выключения.
- Установлено: scripts\Script_AutoSteal.dll (SHA-256 4728A09587E86735985524D92ED5B209F8320A20F5CCBA15DBDEC54AA2E38400), Ini\AutoSteal.ini (+KeepTimeMultiplier=true). Старые DLL, ini и лог перенесены в backup (*.before-keeptm, AutoSteal.log.2026-12-05-2335).


## 2026-12-06 AutoSteal 1.0.0: тест KeepTimeMultiplier и подготовка к публикации
- Тест в игре (лог: G3-setup\AutoSteal\test-2026-12-06-KeepTimeMultiplier.log): при краже ускорение гасил квестовый триггер TR_PlayerLootHammerSmith (инфо World_MCP), мод сразу включил его обратно; диалоги/реплики — возврат, инвентарь — остаётся выключенным.
- Добавлено: страница F10 «AutoSteal» (Enabled, KeepTimeMultiplier), убрано неверное поле type из лога.
- Пакет: AutoSteal\package (README/RU, DEVELOPMENT/RU, CHANGELOG, StarterTab, Mod.ini Category=Gameplay, starter-readme ×5, build-release.ps1), tests\Test-AutoSteal.ps1 (0 FAIL) + чек-лист. Релиз: AutoSteal\release\AutoSteal-1.0.0(.zip, -manual.zip), автор YOUR_NAME.
- publish: AutoSteal в make-github-tree.ps1, repo README/RU, тексты nexus_AutoSteal_EN, worldofplayers_AutoSteal_DE_EN, forum_RU_AutoSteal, предложение Union+, CHECKLIST_RU. Старое дерево GitHub -> backup\gothic3-script-mods.20261206_210012.
- Установлена DLL из релиза (SHA-256 DCA101B9716101AF74FE06DA17A4628219D8696E852A9821361372999C686F76) — НЕТ: игра была запущена, ставить после выхода.
- 2026-12-06: установлена DLL из релиза AutoSteal-1.0.0 (SHA-256 DCA101B9716101AF74FE06DA17A4628219D8696E852A9821361372999C686F76, с F10); тестовая сборка -> backup\Script_AutoSteal.dll.keeptm-test-20261206; полный лог теста -> AutoSteal\test-2026-12-06-KeepTimeMultiplier-full.log. Test-AutoSteal.ps1: 0 FAIL.


## 2026-12-07 Баланс силы: LearningThresholdTweaks только для STR
- Причина: режим ABM «LP за квесты» (лимит 150, по сохранению получено 135) + порог AB 250 → 10 LP за +5 STR; оружие 550–1000 STR недостижимо (потолок ≈540–575 с зельями и украшениями).
- Установлено: scripts\Script_LearningThresholdTweaks.dll из Union+ v1.8.2\Mods\Script_LearningThresholdTweaks (SHA-256 B06D98C39626B026A14A56B4B63D2C85F4589804F78245DCB0AEE5794D137E6F). Раньше ini лежал, а DLL не было — мод был выключен.
- Ini\LearningThresholdTweaks.ini: Mode=Hardcore; STR=0 (порог снят), DEX=250, INT=250 (как в AB), HP/MP/SP/ALC/THF/SMT=0 (прежние Union+ значения 250,500,500 / 10 / 60 / 10 удорожали бы их). Оригинал -> backup\LearningThresholdTweaks.ini.before-str-only-20261207.
- learnpoints.ini не трогали (10 LP за уровень).
- Откат: удалить scripts\Script_LearningThresholdTweaks.dll (перенести в backup).
- Ожидание: у учителя +5 силы = 5 LP вместо 10. В игре не проверено.

## 2026-12-07 Сила ступени 2 (TotalRebalance): 2 LP → 1 LP за единицу

- Причина: LTT не влияет на цену — Асару учит силу перками TR, цена в LP хранится в шаблонах `gCSkill_PS.LearnPoints`.
- Правка на месте в `Data\Templates.m34`: TR_Characteristic_Skills_Perk_STR2_01A/01B 2→1, STR2_02A/02B 10→5 (перепаковано zlib-9, длина записи в каталоге обновлена, остальные записи не изменены — проверено сравнением).
- Золото не менялось (100 / 500). Ступень 1 (STR1_*) уже была 1/5 LP.
- Бэкап: `G3-setup\backup\Templates.m34.before-str2-lp-20261207` (SHA-256 c8f06d57…9405).
- Откат: вернуть бэкап на место `Data\Templates.m34` (при закрытой игре).
- В игре не проверено.

## 2026-12-07 Вылеты: нехватка адресного пространства — снижение потребления памяти

- Причина: краш-логи игры `Documents\gothic3\ge3logN.log` — за 29.11–07.12 их 32, из них 23 — `FATAL ERROR ... SysDyn_{9A103CC2-…}.lrentdat --> Failed allocate buffer for file data`: у 32-битного Gothic3.exe (LAA уже включён) свободно 80–260 МБ из 4095 МБ. Ещё 4 — ACCESS_VIOLATION в `GetAniStateByAction` (Script_Game.dll+0xAA2DD → Script.dll Entity::AttachTo, удалённая сущность, в бою) — пока не трогали.
- `Ini\ge3.ini`: `Render.MeshLoDQuality` и `Render.ImageLoDQuality` UltraHigh → High.
- `Documents\gothic3\UserOptions.ini`: `ObjectDetails` 4 → 3, `VegetationViewRange` 4 → 3 (в меню — на одну ступень ниже).
- Ярлык `Desktop\Gothic3.exe.lnk`: теперь `cmd /c set "VK_LOADER_DRIVERS_DISABLE=*amd-vulkan*" && start "" Gothic3.exe` (свёрнутое окно). Загрузчик Vulkan 1.4.357 не грузит в процесс игры драйвер встроенной AMD 860M (`amdvlk32.dll`, ~89 МБ только образ); DXVK и так рисует на RTX 5070. Действует только при запуске через этот ярлык.
- Бэкапы: `backup\ge3.ini.before-memory-20261207`, `backup\UserOptions.ini.before-memory-20261207`, `backup\Gothic3.exe.lnk.before-memory-20261207`.
- Откат: вернуть три файла из бэкапа на место (при закрытой игре).
- Проверка: после запуска в `Gothic3_d3d9.log` должна остаться одна строка `Found device: NVIDIA…` (без AMD); новых `ge3log` с `Failed allocate` быть не должно. В игре не проверено.

## 2026-12-07 Поправка: ярлык с VK_LOADER_DRIVERS_DISABLE не работает — откат

- В системе выключен UAC (`EnableLUA=0`), все процессы «повышенные»; загрузчик Vulkan тогда игнорирует `VK_LOADER_DRIVERS_DISABLE/SELECT` (проверено 32-битной пробой с `VK_LOADER_DEBUG`: «running with elevated permissions … will be ignored»). `amdvlk32.dll` грузится всё равно (он же — неявный слой `VK_LAYER_AMD_switchable_graphics`; `DISABLE_LAYER_AMD_SWITCHABLE_GRAPHICS_1=1` снимает только слой, не драйвер).
- Ярлык `Desktop\Gothic3.exe.lnk` возвращён из `backup\Gothic3.exe.lnk.before-memory-20261207` (снова прямо на Gothic3.exe). Изменения ge3.ini / UserOptions.ini остаются.

## 2026-12-07 Script_StaleEntityGuard 1.0.0 — защита от вылетов на удалённых сущностях

- Причина: 4 вылета ACCESS_VIOLATION (ge3log 24, 25, 29, 31): движок в бою вызывает скриптовый колбэк `GetCombatMoveLength` (Script_Game.dll+AA270); без «other» он берёт `gCScriptProcessingUnit::GetOtherEntity()` — уже удалённую сущность — и `Entity::AttachTo` (Script.dll+13E80) делает виртуальный вызов по мусорной vtable (EIP 0/5/случайный).
- Что делает мод: только в памяти подменяет импорт `Entity::AttachTo` в Script_Game.dll (IAT Script_Game+E436C, через него идут все 577 скриптовых функций). Перед вызовом проверяет указатель: читается ли память, лежит ли vtable в Engine.dll/Game.dll (иначе — в любом загруженном модуле), указывает ли слот A0h в код. Если нет — передаёт NULL (как «нет сущности»), скрипт продолжает работу. Каждое срабатывание пишется в `StaleEntityGuard.log` (первые 50, потом каждое 100-е). DLL закреплена в памяти (pin).
- Исходники: `G3-setup\StaleEntityGuard` (CMake + gothic3sdk из EscEndDialog). Установлено: `scripts\Script_StaleEntityGuard.dll` (SHA-256 51411250d6c60443…5325c7), копия `backup\Script_StaleEntityGuard.1.0.0.dll`.
- Проверено: загрузка в игре 18:12 — лог «import … now checks entities», ложных срабатываний при старте нет. Сам вылет в бою не воспроизводился (случайный).
- Откат: перенести `scripts\Script_StaleEntityGuard.dll` в backup.

## 2026-12-07 18:32 Вылет — снова нехватка памяти; дальности ge3.ini возвращены к CP 1.75

- ge3log32 (18:32, через 16 мин после старта 18:16): `FATAL ERROR ... LTM_Mesh_Object_Ruin_Castle_Ivy.xcmsh --> Failed allocate temp buffer for file data`. Кучи движка: SMALL 850 МБ + MID 986 МБ, у LARGE крупнейший свободный кусок 0,9 МБ, неудачных выделений 24/24. StaleEntityGuard ни разу не сработал (к этому вылету отношения не имеет).
- Снижение LoD и детализации на одну ступень не помогло: при VegetationViewRange=3 действовало `fViewDistance_High=12000` — больше, чем «очень высокая» в CP (7500). Главный рычаг из разбора 01.12 (п. 1 «Что влияет») так и не применили.
- `Ini\ge3.ini`, возвращены значения CP 1.75 (`ge3_cp_1_75_backup.ini`): fFarClippingPlane High/Medium/Low 17000/14000/10000 → 10000/8000/6000; LowPolyMesh 140000/100000/100000 → 100000/50000/25000; VegetationViewRange VeryHigh/High/Medium 17000/12000/5500 → 7500/6500/5000; Render.PrefetchGridCellSize 14000 → 10000; Entity.ROI 5000 → 4000; ObjectDetails: RangedBaseLoDOffset VeryHigh 1200→800, High 800→400, Medium 500→100, Low −600→−200, ProcessingRangeFadeOutRange_High 700→300. Mesh/ImageLoDQuality=High остаются.
- Бэкап: `backup\ge3.ini.before-cp-distances-20261207`. Откат: вернуть его на место при закрытой игре.
- Не трогали: paru.ini `Game.MaxSaveGameSize=320`, TextureQuality=3.
- В игре не проверено. Видимая дальность прорисовки станет как в CP 1.75 по умолчанию.

## 2026-12-07 18:40 Вылет: AV в Game.dll+1838AC (регенерация от зелий CP) — StaleEntityGuard 1.1.0

- ge3log33 (18:40, через 6 мин после старта 18:35): `EXCEPTION_ACCESS_VIOLATION at Game.dll+1838AC` (чтение 00000092). Память в порядке: свободно 1005 МБ, SMALL 720 / MID 470 МБ — вдвое меньше, чем при вылете 18:32, то есть возврат дальностей CP сработал.
- Разбор: Game+1838A0 = `gCAttribute::SetValue`, падает его виртуальный вызов [vtable+7Ch]: «атрибут» — не атрибут ([ecx]=16h). Вызывающий — вставка Community Patch в Game.dll (Game+7BCAE, из `gCNPCAdmin::TickNPCs` для игрока): постепенная регенерация от зелий, 6 слотов по 18h в Gothic3.exe 427D00h (HP/MP/SP; превью на полосках HUD — вставка в GUI.dll+1A81C). Слот берёт атрибут из массива игрока по индексу; если ключ совпал — вызывает SetValue (Game+7BD1F). В старых 33 логах такого вылета не было.
- Исправление: в `Script_StaleEntityGuard` добавлена защита 2 (версия 1.1.0). В памяти `call SetValue` по Game+7BD1F (после сверки байтов 50 E8 … 83 C3 18) направлен на Guard2: SetValue вызывается, только если vtable объекта и слот 7Ch лежат в Game.dll, иначе один тик регенерации пропускается и пишется в лог со всеми полями слота.
- Установлено: `scripts\Script_StaleEntityGuard.dll` 1.1.0 (SHA-256 88444E59…0844), копия `backup\Script_StaleEntityGuard.1.1.0.dll`; 1.0.0 — `backup\Script_StaleEntityGuard.1.0.0.dll`.
- Проверено: запуск 18:44 — обе строки установки в StaleEntityGuard.log. Сам вылет не воспроизводился.
- Откат: вернуть 1.0.0 из backup или убрать DLL из scripts.

### 2026-12-07 дополнение: Templates.n19
- После первой правки цена в игре не изменилась. В Data есть второй набор архивов `.nod`/`.n00`–`.n19` (копии `.m11`–`.m34`), он грузится после `.m##`.
- Та же правка применена к `Data\Templates.n19` (4 шаблона STR2, остальные 7036 записей не изменены).
- Бэкап: `G3-setup\backup\Templates.n19.before-str2-lp-20261207` (SHA-256 d3fee34d…68cf6). Откат — вернуть оба бэкапа (m34 и n19).
- Других архивов с Perk_STR2 нет. В игре не проверено.
- 2026-12-07: проверено в игре — Асару показывает Сила +1 = 1 LP.

## 2026-12-08 Новый мод ResistanceHUD 1.0.0 — сопротивления цели под полоской HP

- Что делает: под полоской здоровья цели (окно 0x4FA2) рисует строку уязвимостей, например «Огонь ×1.5  Лёд: иммун  Дроб. ×0.5». Типы с ×1 не показываются (ShowNormal). Цвета: зелёный — уязвима, оранжевый — сопротивляется, красный — иммунитет.
- Откуда числа: Script_NewBalance.dll хранит таблицу `map<строка, int[7]>` (131 запись: SwampGolem, FireDemon, OrcWarriorArmor…). Функция поиска NewBalance+0x29E10 (fastcall: Entity, gEDamageType) ищет ключ внутри `gCNPC_PS::RoleDescription` цели; не нашла → 1. Уровни в AssessHit: 0 → ×0, 1 → ×1, 2 → ×1.5, 3 → ×0.5, 4 → ×1.25, 5 → ×0.75. Мод вызывает ту же функцию (находит её по байтовой сигнатуре; нет совпадения — мод пассивен).
- Отрисовка как в StatBarValues: хук `CFFGFCWnd::OnPaint` (GFC.dll), окно 0x5035, шрифт через `eCGUIAdmin::CreateFont` (RUSSIAN_CHARSET). Всё внутри __try; после 3 исключений мод выключается до перезапуска (лог), чтобы не задеть «рубильник» ItemMap.
- Исходники: `G3-setup\ResistanceHUD` (mod, tests). Юнит-тест: 189 проверок, 0 провалов, сигнатура в установленном NewBalance найдена 1 раз; все импорты DLL есть в игровых модулях.
- Установлено: `scripts\Script_ResistanceHUD.dll` (SHA-256 43ea1629…2dc2f5), `Ini\ResistanceHUD.ini` (новые файлы, ничего не перезаписано). Копия: `backup\Script_ResistanceHUD.1.0.0.dll`.
- В игре не проверено (игра была запущена во время установки, мод загрузится при следующем старте). Проверить: `ResistanceHUD.log` — строки `lookup: found`, `install: ok`, `focus: … levels …`.
- Исправление того же дня: «у големов иммунитет к дробящему» — ошибка моего ручного разбора таблицы. Функция поиска NewBalance переставляет первые два столбца (дробящий → столбец 1, рубящий → столбец 0), поэтому у големов дробящий ×1.5, рубящий — иммунитет, у скелетов дробящий ×1.5, рубящий ×0.5, как в обычной игре (пользователь подтвердил). Мод передаёт функции тип урона, поэтому показывает верно; DLL не менялась, исправлены комментарий и тест.
- Откат: перенести `scripts\Script_ResistanceHUD.dll` (и при желании `Ini\ResistanceHUD.ini`) в backup.

### 2026-12-08 ResistanceHUD 1.0.1 (диагностика)
- 1.0.0 в игре не рисовала: в логе lookup/install/menu в порядке, но ни одной строки font/focus — Draw выходил на ранней проверке.
- 1.0.1: лог причин выхода из Draw (пауза, диалог, нет полоски 0x4FA2, цель не NPC…), счётчик вызовов OnPaint и окна 0x5035; проверка IsWindowVisible полоски больше не обязательна (StatBarValues её не делает), только пишется в лог.
- Установлено: `scripts\Script_ResistanceHUD.dll` 1.0.1 (SHA-256 cb4ed444…8a6de0). Копии: `backup\Script_ResistanceHUD.1.0.0.dll`, `backup\Script_ResistanceHUD.1.0.1.dll`, лог запуска 1.0.0 — `backup\ResistanceHUD.1.0.0-run.log`.
- Лог 1.0.1 (18:04): отрисовка работает — `draw: drawn`, цели читаются: Anktos NomWarriorArmor 5 5 5 5 5 1, Diego DiegoArmor 5 5 5 5 1 1, Georg «Paladin;RebPaladinArmor» 3 3 3 1 1 1, Angar 5 5 5 1 1 1; мирные NPC без роли (Ursula, Luca) — все ×1, строки нет (так задумано).
- Причина «не работает» в 1.0.0: `IsWindowVisible()` у полоски цели 0x4FA2 всегда false, даже когда она на экране. В 1.0.1 проверка убрана.
- 2026-12-08: пользователь подтвердил в игре — строка сопротивлений видна под полоской HP цели.

### 2026-12-08 ResistanceHUD 1.0.2
- Если у цели все типы урона ×1 (и ShowNormal выключен) — пишется «Стандартные сопротивления» / «Standard resistances» (светло-серым).
- Подпись третьего типа (Missile) «Стрелы» → «Проник.»: в игре он называется «Проникающий урон» (Strings.mod, HUD) — луки, арбалеты, копья. Функция NewBalance со списком кинжалов (+0x29C10) — не тип урона, а проверка парирования.
- Юнит-тест: 193 проверки, 0 провалов. Установлено `scripts\Script_ResistanceHUD.dll` 1.0.2 (SHA-256 828df91a…b5a493); копия `backup\Script_ResistanceHUD.1.0.2.dll`, лог 1.0.1 — `backup\ResistanceHUD.1.0.1-run.log`. В `Ini\ResistanceHUD.ini` обновлён только комментарий к ShowNormal.

## 2026-12-08 18:34 — исправленный сейв: рыцарь vs Гробок
- Новый файл `Documents\gothic3\G3_World_01_0481.g3savcpx(dat)` = копия 0477 (18:26, до драки), изменён 1 байт: у Knight_Erant_Nordmar (CSPGkEuzpbaYfRLY) PoliticalAlignment 10 → 2 (Nrd), смещение 70830643 в распакованных данных. Имя в заголовке .g3savcpx 0477→0481.
- Причина: мод ARP дал рыцарю фракцию 10 (вне enum 0–9), он видел огра Гробока (Nrd) как врага. Исходные сейвы не тронуты.
- 18:45: 0481 не появлялся в меню даже после перезапуска. В заголовке .g3savcpx по смещению 0x41 — 16-байтный ID сейва (в данных его нет); у копии он совпадал с 0477 → вероятно, меню схлопывает сейвы с одинаковым ID. Записан новый случайный ID; время в заголовке (0x29, FILETIME UTC) = 17:35 UTC.

### 2026-12-08 KnightFactionFix 1.0.0
- Сейв 0481 игра не показала (даже с новым ID и временем в заголовке) — подход с правкой сейва отложен, файл 0481 лежит в Documents\gothic3 (не удалён).
- Уточнение: фракция рыцаря 10 = gEPoliticalAlignment_Citizen (есть в SDK), не «несуществующая».
- Установлено `scripts\Script_KnightFactionFix.dll` 1.0.0 (SHA-256 57def7b696e1cc82…). Хук gCSession::Process, раз в 2 с: Knight_Erant_Nordmar.NPC.PoliticalAlignment → Nrd (2), если не Nrd. Лог KnightFactionFix.log. Исходники G3-setup\KnightFactionFix\mod. После сохранения с фиксом DLL можно убрать в backup.
- 18:44 проверено в игре: рыцарь и Гробок не дерутся; в QuickSave 18:44 у рыцаря PoliticalAlignment=2, цели нет.
- 18:46 DLL перенесена: `backup\Script_KnightFactionFix.1.0.0.dll`, копия лога — `backup\KnightFactionFix.1.0.0-run.log` (сам KnightFactionFix.log занят игрой, остаётся в папке игры до её закрытия). В scripts её больше нет.

### 2026-12-09 ResistanceHUD 1.1.0 — показ по клавише
- Новые настройки `[Main]`: `ShowMode` = always / hold (пока держишь клавишу) / toggle (клавиша включает и выключает) и `ShowKey` (имя клавиши движка, по умолчанию LEFT ALT; неизвестное имя → LEFT ALT с записью в лог). В F10: «When» (0/1/2) и «Key» (захват клавиши). Клавиша опрашивается через `eCKeyboard::KeyPressed` на каждом кадре HUD.
- У пользователя в `Ini\ResistanceHUD.ini` выставлено ShowMode=hold, ShowKey=LEFT ALT (в шаблоне пакета — always).
- Юнит-тест: 257 проверок, 0 провалов; импорты сверены с полной таблицей экспорта (pefile читает только 8192 экспорта, у Engine.dll их 16224).
- Установлено `scripts\Script_ResistanceHUD.dll` 1.1.0 (SHA-256 b1992eb6…6d583d); копия `backup\Script_ResistanceHUD.1.1.0.dll`, лог 1.0.2 — `backup\ResistanceHUD.1.0.2-run.log`. В игре не проверено.

## 2026-12-09 16:13 Вылет при загрузке сохранения — Script_MemReserve 1.0.0 (аварийный резерв адресов)

- ge3log34 (16:13, после ~58 мин игры с 15:15, при быстрой загрузке): снова `SysDyn_{9A103CC2-…}.lrentdat --> Failed allocate buffer for file data`. Свободно 144 МБ, у LARGE крупнейший кусок 3 МБ, неудачных выделений 26/26. Дальности CP уже стоят — помогают, но за час память всё равно дробится.
- Путь выделения (разобран): FileSystem.dll+1FDA → `bCMemoryAdmin::Malloc` (SharedBase+C9A0 → 1FF00 → 1FC40); блоки > 3FFF0h — `HeapAlloc(GetProcessHeap())` (SharedBase+1FCFF), при отказе `HeapCompact` и ещё одна попытка, затем NULL → FATAL в FileSystem.dll+20EB.
- Мод `Script_MemReserve` 1.0.0 (исходники `G3-setup\MemReserve`): при старте резервирует 96 МБ адресов сверху (MEM_RESERVE|MEM_TOP_DOWN, ОЗУ не тратится). Импорты `HeapAlloc` и `VirtualAlloc` в SharedBase.dll перенаправлены: если большое выделение (≥1 МБ, новый адрес) не удалось — резерв освобождается и запрос повторяется (под общим замком, чтобы фоновый поток не перехватил дыру). Фоновый поток раз в 2 с снова занимает 96 МБ, когда такой кусок появляется. Всё пишется в `MemReserve.log`.
- Установлено: `scripts\Script_MemReserve.dll` (SHA-256 81662133…FC6A61), копия `backup\Script_MemReserve.1.0.0.dll`. Игра в этот момент была запущена (с 16:14) — мод подключится со следующего запуска. В игре не проверено.
- Откат: убрать DLL из scripts в backup.

## 2026-12-09 17:30 QuestMarkers: разведка и диагностика Script_QuestMarkersDiag 1.0.0
- Цель пользователя: видеть на карте, кому сдавать выполненные квесты, и где можно взять новые. Разведка и план: `G3-setup\QuestMarkers\research.md`.
- Решения пользователя: сначала диагностика; на карте зелёные «можно сдать», жёлтые и «можно взять» включаются отдельно; сразу карта (своё окно); строка «квест — NPC — город — опыт»; значок над NPC рядом; «!» у квестодателей в конце.
- Диагностика (исходники `G3-setup\QuestMarkersDiag`): только чтение, один перехват `gCSession::Process`, как у KnightFactionFix. Раз в 1 с пишет смену статусов квестов (в диалоге или вне его). Раз в 15 с, вне диалогов, делает снимок: кандидаты на сдачу, `IsAvailable`, найден ли NPC, координаты и расстояние, квесты «можно взять», время работы. После 20 исключений `IsAvailable` больше не вызывается. Лог `QuestMarkersDiag.log`, прошлый запуск сохраняется в `QuestMarkersDiag.prev.log`.
- Сборка офлайн (зависимости из `EscEndDialog\mod\build\_deps`), без ошибок; все 35 импортов найдены в DLL игры.
- Установлено НОВЫМ файлом `scripts\Script_QuestMarkersDiag.dll` (389 120 байт, SHA-256 3dc29f85…d5dc09da), копия `backup\Script_QuestMarkersDiag.1.0.0.dll`. В игре не проверено.
- Откат: убрать DLL из scripts в backup.

## 2026-12-10 CompanionGuard 1.0.0 — напарники крепче, сильнее и не умирают
- Причина: NewBalance в AssessHit умножает урон NPC↔NPC на NPCDamageReductionMultiplicator (0.5) в обе стороны и не учитывает броню NPC (NPCProtectionMultiplier=0). Напарники быстро умирают и почти не наносят урона. Ini-параметр симметричный, поэтому одним ini это не решить.
- Решение пользователя: крепче + сильнее + бессмертие, только напарники (PartyMemberType Party, лидер — игрок), призванные не затрагиваются.
- Как работает: (1) место NewBalance+0x20DB5 (movd/cvtdq2ps/mulss [множитель]/cvttss2si, 19 байт) ищется по сигнатуре из 0x35 байт и заменяется на jmp в заглушку мода. Множитель NewBalance сохраняется, плюс DamageDealt (бьёт напарник) или DamageTaken (бьют напарника). Жертва = [esp+80h], атакующий = [esp+128h]. (2) Скриптовая функция CanBeKilled (Script_Game) перехвачена: для напарников возвращает 0. Тогда AssessHit ограничивает удар 30 HP и не даёт последнему удару довести HP до 0 (это встроенная логика игры для неубиваемых NPC, NewBalance+0x100221A2).
- Обе установки происходят на первом кадре (gCSession::Process). Раз в 1 с наблюдатель пишет в лог, кто вошёл в отряд, и предупреждает, если у напарника HP≤0, то есть смерть пришла не через AssessHit (горение/яд). Раз в 60 с пишется статистика.
- Настройки `Ini\CompanionGuard.ini` [Main]: Enabled=true, Immortal=true, DamageTaken=0.50, DamageDealt=2.00. Те же настройки на странице CompanionGuard в F10.
- Исходники `G3-setup\CompanionGuard\mod`, сборка офлайн (FETCHCONTENT_SOURCE_DIR_* → EscEndDialog\mod\build\_deps, включая DL_ASMJIT и DISTORM). Все 38 импортов найдены.
- Установлено НОВЫМ файлом `scripts\Script_CompanionGuard.dll` (SHA-256 9a07981e…328784), копия `backup\Script_CompanionGuard.1.0.0.dll`, новый `Ini\CompanionGuard.ini`. Игра была запущена: мод подключится при следующем запуске. В игре не проверено.
- Откат: убрать DLL из scripts в backup.

### 2026-12-10 CompanionGuard 1.0.1 — проверка до запуска
- Без запуска игры проверено: сигнатура находится в установленном Script_NewBalance.dll ровно 1 раз (+0x20D93, место врезки +0x20DB5, возврат +0x20DC8, адрес множителя 0x1009EA9C). CanBeKilled зарегистрирована в Script_Game (функция +0x2DA00, обычный пролог push ebp/mov ebp,esp — перехват возможен). Script_G3Fixes и Script_Statuses CanBeKilled только вызывают (Statuses — перед смертельным уроном от статусов), поэтому бессмертие распространяется и на этот урон.
- Исправлено после ревью кода: в наблюдателе имя напарника бралось из временной строки (висячий указатель) — теперь строка хранится до записи в лог. CanBeKilled теперь сначала вызывает оригинал, и в статистику идут только случаи, где игра разрешала убить, а мод запретил.
- Установлено `scripts\Script_CompanionGuard.dll` 1.0.1 (SHA-256 4a3cc8d7…fad09), копии `backup\Script_CompanionGuard.1.0.0.dll` и `.1.0.1.dll`. Импорты 38/38. В игре не проверено (игра запущена со старым набором DLL).

### 2026-12-10 17:00 QuestMarkers 1.0.0 — карта квестов (клавиша J)
- Установлено `scripts\Script_QuestMarkers.dll` 1.0.0 (SHA-256 a51f1072…4f32cda7), копия `backup\Script_QuestMarkers.1.0.0.dll`. Импорты 82/82 есть в DLL игры.
- Новые файлы: `Data\_compiledImage\QuestMarkers\QM_*.png` (9 своих картинок, генератор `QuestMarkers\mod\make_icons.py`), `Ini\QuestMarkers.ini`.
- Диагностика `scripts\Script_QuestMarkersDiag.dll` перенесена в `backup\Script_QuestMarkersDiag.dll` (та же 1.0.0, что и `backup\Script_QuestMarkersDiag.1.0.0.dll`).
- Хуки: CFFGFCWnd::OnPaint, gCSession::OnMouse, eCGUIManager::OnMouse, gCCameraAI_PS::OnAction (те же, что у ItemMap). Пауза/курсор как у карты U. Карта: G3WorldMap.jpg из ItemMap, иначе G3_Map_World.tga игры (границы из шаблона It_Map_World: X −236416…121239, Z 171128…−186527).
- В игре не проверено: игра была запущена со старым набором DLL. Лог: `QuestMarkers.log`.

### 2026-12-10 17:05 QuestMarkers 1.0.1 — исправлена раскладка окна
- Скриншот 1.0.0: карта рисовалась в полосе ~850×90 сверху, компас поверх. Причина: размер экрана брался у окна с ID −1, а не у `GetDesktopWindow()`; не было перерисовки после окон 0x7561/0x4F9E/0x4FA4 (как у ItemMap). Данные при этом верные (40 к сдаче, русские названия).
- Загруженная 1.0.0 перенесена в `backup\Script_QuestMarkers.1.0.0.replaced.dll`, установлена 1.0.1, копия `backup\Script_QuestMarkers.1.0.1.dll`. Нужен перезапуск игры.

### 2026-12-10 17:30 QuestMarkers 1.0.2 — память и мягкая защита
- Память: перед загрузкой G3WorldMap.jpg мод проверяет свободное адресное пространство игры; меньше MinFreeMB (Ini, по умолчанию 600) — берётся маленькая карта игры G3_Map_World.tga. Сколько стоила загрузка (свободно и самый большой кусок до/после), пишется в QuestMarkers.log строкой "memory:". Открытый вопрос: отдаёт ли движок вторую копию картинки ItemMap или уже загруженную.
- Защита: ошибка закрывает окно и снимает паузу; мод выключается только после 3 ошибок подряд (сброс при обычном закрытии или после 600 чистых кадров).
- В логе 1.0.0 в 17:01:38 (при выходе из игры, окно закрыто) — 3 ошибки 0xC0000005, мод выключился. Теперь при неготовом движке (IsEngineCreated/IsInitialised) хук ничего не делает.
- Установлена 1.0.2 (SHA-256 6965f068…), копии backup\Script_QuestMarkers.1.0.1.replaced.dll, .1.0.2-pre.dll (промежуточная сборка, не запускалась), .1.0.2.dll. Импорты 82/82. В Ini\QuestMarkers.ini добавлен MinFreeMB=600. В игре не проверено.

### 2026-12-10 17:45 QuestMarkers 1.1.0 — курсор, компас, уменьшенная карта
- Скриншот 1.0.2: выделение строки далеко от курсора. Причина: интерфейс в единицах 1228×768 (Script_FontScale), а указатель в пикселях экрана. Пересчёт как в ItemMap: gui = указатель × размер интерфейса / разрешение движка (GetSetupEngineDesc +0x24/+0x28).
- Компас был поверх карты: теперь карта перерисовывается после каждого окна, нарисованного позже неё (до 4 раз за кадр), ID этих окон пишутся в лог.
- Замер 1.0.2: полная G3WorldMap.jpg стоила −125 МБ адресного пространства (движок делает свою копию). Теперь по умолчанию MapImage=auto берёт Data\_compiledImage\QuestMarkers\QM_WorldMap.jpg 2048×2048 — мод делает её сам (WIC, фоновый поток) из G3WorldMap.jpg пользователя при старте игры, если её нет; используется со следующего запуска. Полная карта — только MapImage=itemmap.
- Установлена 1.1.0 (SHA-256 dc9d3992…), копии backup\Script_QuestMarkers.1.0.2.replaced.dll, .1.1.0.dll; промежуточная 1.0.3 не устанавливалась. Импорты игры 85/85. В игре не проверено.

### 2026-12-10 18:00 QuestMarkers 1.1.1 — исправления по ревью кода
- Ошибка: прокрутка списка колесом вверх за начало давала отрицательный номер строки, и подсветка читала g_arrLines[-3] (память за массивом). Теперь прокрутка ограничивается сразу, LineAt проверяет i >= 0.
- Пауза (Game.dll: Pause/Resume ставят/снимают один бит [this+0xD0], не счётчик): при закрытии карты пауза, курсор и управление теперь возвращаются через 2 кадра и только когда нет открытого меню/страницы — иначе Esc, открывший меню игры, снимал бы паузу под меню и прятал курсор меню. Пока карта открыта и кто-то снял паузу (например карта U поверх нашей), пауза ставится снова. При ошибке — возврат сразу.
- Лог пишется одной строкой за вызов (поток уменьшенной карты пишет туда же). Подсказка не выходит за верх/лево экрана. Кольцо выделения сбрасывается при каждом открытии.
- Проверено и в порядке: WritePrivateProfileStringA не портит UTF-8 комментарии ini (тест на копии).
- Установлена 1.1.1 (SHA-256 40efb4f6…), копии backup\Script_QuestMarkers.1.1.0.replaced.dll, .1.1.1.dll. Импорты 85/85. В игре не проверено.

### 2026-12-10 18:30 QuestMarkers 1.2.0 — группировка по месту, правильный счёт кадров
- Лог 1.1.1: уменьшенная карта QM_WorldMap.jpg сделана за 109 мс, но в той же сессии не загрузилась (игра собирает список картинок при старте) — показана карта игры; со следующего запуска будет уменьшенная. Курсор: разрешение 2560×1600, интерфейс 1228×768, пересчёт работает.
- Найдено: окон с ID −1 несколько за кадр (контейнеры), поэтому ввод шёл несколько раз за кадр, а окна HUD (0x4F9C…0x5041) рисовались поверх карты. Теперь начало кадра = вызов OnPaint больше чем через 1 мс после конца предыдущего; карта рисуется после последнего окна кадра (+ до 2 перерисовок, если окон больше).
- Группировка по месту (GroupByPlace=true в Ini, переключатель в легенде): значки, которые слились бы на экране, — одна группа с числом квестов; подсказка показывает всех NPC группы и их квесты; щелчок по группе приближает её ×2.
- Установлена 1.2.0 (SHA-256 82425ac4…), копии backup\Script_QuestMarkers.1.1.1.replaced.dll, .1.2.0.dll. Импорты 85/85. В игре не проверено.

### 2026-12-10 18:45 QuestMarkers 1.2.1 — плавнее масштаб
- Шаг колеса 1.25 → 1.1 за щелчок (настраивается: ZoomStep в Ini\QuestMarkers.ini, 1.02–2.0). Щелчок колеса больше не считается дважды (событие с дельтой и событие «+/−» приходят оба — берётся одно). Первые 5 прокруток пишутся в лог строкой "wheel:". Щелчок по группе приближает ×1.6 вместо ×2.
- Установлена 1.2.1 (SHA-256 8b63fa40…), копии backup\Script_QuestMarkers.1.2.0.replaced.dll, .1.2.1.dll. Импорты 85/85. В игре не проверено.

### 2026-12-10 19:00 QuestMarkers 1.2.2 — HUD не рисуется под картой
- Скриншот с компасом и полоской выносливости поверх карты был ещё с 1.1.1 (игра не перезапускалась, лог от 17:15). Компас — окно HUD самой игры.
- Пока карта открыта, OnPaint окон с ID ≠ −1 не вызывается вовсе (HUD игры и рисование других модов поверх него); их ID пишутся в лог строкой "hud: window 0x… hidden". Отключается HideHud=false в Ini.
- Хук OnPaint теперь ставится при первом gCSession::Process, когда все Script_*.dll уже загружены: он самый внешний, поэтому пропуск действительно отключает и чужие хуки. Ошибки нашего кода по-прежнему ловит наш __try, до защиты ItemMap они не доходят.
- Установлена 1.2.2 (SHA-256 e84fbdb5…), копии backup\Script_QuestMarkers.1.2.1.replaced.dll, .1.2.2.dll. Импорты 85/85. В игре не проверено; проверить, что курсор не пропадает.

### 2026-12-10 19:10 QuestMarkers 1.2.3 — медленнее прокрутка списка
- Список прокручивается на 1 строку за щелчок колеса (было 3, а в 1.1.1 щелчок ещё и считался дважды = 6). Настройка ScrollLines=1 в Ini\QuestMarkers.ini (1–10).
- Установлена 1.2.3 (SHA-256 bdf59911…), копии backup\Script_QuestMarkers.1.2.2.replaced.dll, .1.2.3.dll. Импорты 85/85. В игре не проверено (запущена ещё 1.1.1).

### 2026-12-10 19:30 QuestMarkers 1.3.0 — цели квестов на карте
- Новый слой «Цели квестов» (сиреневый прицел, QM_Target.png в Data\_compiledImage\QuestMarkers): для идущих квестов берутся DeliveryEntities (кого найти/убить/победить) и DestinationEntity (куда привести). Квесты «принести предметы» и «доложить» пропускаются (цели — шаблоны предметов или тот, кому докладывать). Мёртвые, убранные из мира и выполненные по счётчику цели не показываются. NPC, который уже отмечен как «кому сдать» для этого квеста, целью не дублируется.
- ShowTargets=true в Ini\QuestMarkers.ini, переключатель в легенде. В лог пишутся первые 40 целей строками "  target:" (тип, имя(нужно/счётчик), место назначения) — по ним проверить, правильно ли понят счётчик.
- Установлена 1.3.0 (SHA-256 79f1dcd8…), копии backup\Script_QuestMarkers.1.2.3.replaced.dll, .1.3.0.dll. Импорты 85/85. В игре не проверено.

### 2026-12-10 19:45 QuestMarkers 1.3.1 — диагностика «Победи Ангара на арене» (зелёный после победы, Ангар — спутник)
- Лог 1.1.1: квест показан как «можно сдать» у Ангара (Мора Сул). Причина пока неизвестна: возможно, у Ангара правда есть реплика сдачи, а возможно, игра проверяет условие, которого IsAvailable не видит.
- В лог (первые 2 открытия) пишутся строки "ready-info:" для каждой доступной реплики сдачи: квест, статус, тип, имя реплики, условие, given/permanent, ConditionOwnerNearEntity, число условий party/knows.
- Установлена 1.3.1 (SHA-256 5db95727…), копии backup\Script_QuestMarkers.1.3.0.replaced.dll, .1.3.1.dll. Импорты 85/85.

### 2026-12-10 20:10 QuestMarkers 1.4.0 — правильный «можно сдать», сворачиваемый список, компас
- Лог 1.3.1 (ready-info): Клифф (Norris_BringWeapons, Kliff_BringHimToJavier) и Ангар (Felipe_Arena_Angar) — статус квеста Success (2) = уже решён, XP выдан; оставшиеся реплики с условием Success (10) — разговоры после квеста (Ангар — вступление в отряд, Клифф — меню плавки, permanent). Ошибка была в моде: Success считался «выполнено, но не сдано».
- Теперь: зелёный = идущий квест (Running) + доступная реплика Delivery/PartDelivery (8/9). Жёлтый = идущий квест, NPC для сдачи. Оранжевый переименован в «Выполнен, есть разговор после» (решённый квест + доступная непостоянная реплика 10), по умолчанию выключен. Постоянные реплики (меню) не считаются сдачей, кроме PartDelivery.
- Список слева: только места с числом квестов (ListCollapsed=true), щелчок по месту раскрывает/сворачивает его, в заголовке кнопка «[развернуть всё] / [свернуть всё]».
- Компас (gCHUDStaticCompass в Game.dll) рисуется без базового OnPaint, поэтому 1.2.2 его не скрывал. Теперь у родителей скрытых окон HUD окна 0x4F80–0x505F прячутся ShowWindow(false) на время карты и показываются при закрытии; в лог пишутся строки "hud: hid window 0x… (класс)".
- Установлена 1.4.0 (SHA-256 3520afda…), копии backup\Script_QuestMarkers.1.3.1.replaced.dll, .1.4.0.dll. Импорты 89/89. В игре не проверено.

### 2026-12-10 20:25 QuestMarkers 1.4.1 — реплики внутри веток диалога
- Лог 1.4.0: компас (0x5041 gCHUDStaticCompass) и остальной HUD прячутся — подтверждено скриншотом. Список по местам работает.
- Клифф после сданного «Оружие для повстанцев» показан оранжевым (разговор после). Теперь реплика считается доступной, только если доступна вся цепочка её родительских реплик (Parent): дочерняя реплика предлагается только внутри ветки родителя.
- В лог (первые 2 открытия) пишутся строки "  info:" для зелёных и оранжевых реплик, с именем родителя.
- Установлена 1.4.1 (SHA-256 2d674f99…), копии backup\Script_QuestMarkers.1.4.0.replaced.dll, .1.4.1.dll. Импорты 89/89. В игре не проверено.
- 2026-12-10: 1.4.1 проверена в игре — лишний оранжевый у Клиффа пропал. Лог: ready 12→10, blocked 24→13, take 156→58 (реплики внутри недоступных веток больше не считаются), исключений 0, сбор 18.5 мс.

### 2026-12-10 20:45 QuestMarkers 1.4.2 — проверка по коду игры, что рабочие квесты не пропадают
- Разобран Game.dll: gCInfoManager_PS::GetInfoList (меню диалога) берёт только реплики без родителя (дочерние — только в подменю после выбора родителя), типов Refuse/Important/QuestRunning/News/Info/Parent (Comment никогда), каждая проходит IsAvailable; IsParentInfoAvailable = родитель типа Parent и доступен. Правило 1.4.1 совпадает с игрой; 1.4.2 добавляет: родитель обязан быть типа Parent, реплики-комментарии не считаются сдачей.
- Сравнение 1.3.1 → 1.4.1: из «можно сдать» ушли Tarok_ArenaChamp и Frithjof_ChosenOne (их ветка диалога сейчас недоступна). В лог пишутся строки "hidden (parent branch not available)" с такими репликами — по ним видно, что отсеяно.
- Установлена 1.4.2 (SHA-256 c5c5e9f7…), копии backup\Script_QuestMarkers.1.4.1.replaced.dll, .1.4.2.dll. Импорты 89/89. В игре не проверено.

### 2026-12-10 21:00 QuestMarkers 1.4.3 — откат лишней строгости 1.4.2
- Лог 1.4.2: «можно сдать» 10 → 6. Ушли Sigmor (Bakaresh_Deal), Amul (Bakaresh_Temple_Access), Asam (Ishtar_Access) — их родительские реплики доступны, но не типа Parent; и Shakyor (Shakyor_Stone) — реплика-комментарий (NPC говорит её сам, когда игрок подходит). Это настоящие сдачи, правило 1.4.2 было слишком строгим.
- Вернулось правило 1.4.1 (доступна вся цепочка родителей), строки лога "hidden (parent branch not available)" оставлены. Тарок (Tarok_ArenaChamp) и Фритьоф по-прежнему жёлтые: их реплика сдачи вложена в недоступную ветку.
- Установлена 1.4.3 (SHA-256 c79f1013…), копии backup\Script_QuestMarkers.1.4.2.replaced.dll, .1.4.3.dll. Импорты 89/89.

### 2026-12-10 21:20 QuestMarkers 1.5.0 — показ одного квеста
- Щелчок по отметке одного NPC (или по строке квеста в списке) показывает только его квест(ы): того, кто дал, кому сдавать, цели — независимо от включённых слоёв; карта приближается так, чтобы были видны все отметки квеста. Сверху карты плашка «Показан только квест: «…» [показать все]» — щелчок по ней возвращает всё. Переключение слоя в легенде и новое открытие карты тоже возвращают всё. Щелчок по группе нескольких NPC по-прежнему приближает.
- Записи сравниваются по имени квеста (strQuestKey), а не по переводу заголовка.
- Установлена 1.5.0 (SHA-256 d14c511c…), копии backup\Script_QuestMarkers.1.4.3.replaced.dll, .1.5.0.dll. Импорты 89/89. В игре не проверено.

### 2026-12-10 21:35 QuestMarkers 1.5.1 — ПКМ: назад из показа одного квеста
- Правая кнопка мыши возвращает все квесты и тот масштаб/место карты, что были до первого щелчка по квесту. Пока карта открыта, ПКМ не передаётся игре (gCSession::OnMouse). Плашка: «[показать все — ПКМ]». Переключение слоя в легенде снимает выбор квеста, не двигая карту.
- Установлена 1.5.1 (SHA-256 30898c87…), копии backup\Script_QuestMarkers.1.5.0.replaced.dll, .1.5.1.dll. Импорты 89/89. В игре не проверено.

### 2026-12-10 22:00 QuestMarkers 1.6.0 — промежуточные шаги и цели «доложить»
- Рэдж, «Кочевники и разбойники» (Knut_Partner, тип Report): реплика Delivery FILLER701 была зелёной, но после оплаты квест не закрылся — дальше «найди Синикара», которого на карте не было.
- Зелёный теперь только если сценарий реплики (gCInfo_PS::InfoScript, команды Say/Give/GiveXP/RunQuest/CloseQuest…) содержит CloseQuest этого квеста. Реплика Delivery без CloseQuest — промежуточный шаг, NPC остаётся жёлтым. Исключение: квесты «принести предметы» (HasItems) — их закрывает сама игра при сдаче вещей, они остаются зелёными. Сценарий читается через виртуальный GetObject свойства +0x100, как в gCInfo_PS::Execute.
- Цели квестов типа Report больше не пропускаются (Синикар). В лог (первые 2 открытия) пишутся строки "    script (closes N): команды".
- Установлена 1.6.0 (SHA-256 ebf40962…), копии backup\Script_QuestMarkers.1.5.1.replaced.dll, .1.6.0.dll. Импорты 89/89. В игре не проверено.

### 2026-12-10 22:15 QuestMarkers 1.6.1 — откат правила CloseQuest
- Лог 1.6.0: «можно сдать» 8 → 2. Ни в одной реплике сдачи нет команды CloseQuest — там SetGameEvent, SetGuardStatus, Give, SetTradeEnabled или пусто; квест закрывает движок, когда выбрана реплика Delivery. Правило 1.6.0 убрано, сценарий только пишется в лог.
- «Кочевники и разбойники» (Knut_Partner): оплата у Рэджа запустила новый квест Knut_FindSinikar — у Синикара реплика сдачи FILLER695 (SetGameEvent Sinikar_ready), он зелёный в квесте «найди Синикара». Сам Knut_Partner идёт дальше: Кнут и Атерас жёлтые (кому доложить). Целей (DeliveryEntities) у квестов Кнута нет.
- Цели квестов «доложить» (1.6.0) оставлены. Установлена 1.6.1 (SHA-256 316c1813…), копии backup\Script_QuestMarkers.1.6.0.replaced.dll, .1.6.1.dll. Импорты 91/91.

### 2026-12-10 DevAutoLoad 1.0.0 и отключение заставки — ускорение тестов модов
- Ini\logo.ini опустошён (был `G3_Logo.bik`; Engine.dll читает из него список роликов при старте). Оригинал: backup\devautoload\logo.ini.orig. Вернуть заставку — скопировать его обратно.
- Новый мод scripts\Script_DevAutoLoad.dll 1.0.0 (SHA-256 D89BCFCF…), исходники G3-setup\DevAutoLoad\mod, копии в backup\devautoload. Хук eCApplication::Process; как только главное меню подключено к gCHUDFileManager (+4 != 0) DelayFrames кадров подряд, вызывает неэкспортируемый gCHUDFileManager::LoadGame(fm, имя) — ту же функцию, что быстрая загрузка (F9). Функция ищется по строке «gCHUDFileManager::LoadGame -> Main menu is not attached.», getter — по вызовам «call; push eax; call LoadGame» (Game.dll+0xA9A10 / +0xA92D0).
- Ini\DevAutoLoad.ini: Enabled, Save=Latest (новейший *.g3sav* в папке сохранений) / QuickSave / имя, DelayFrames=30, BypassKey=Shift (удерживать — остаться в меню). Лог DevAutoLoad.log. В игре не проверено.

### 2026-12-10 DevAutoLoad 1.0.1 — сейвы ищутся в Documents\gothic3
- 1.0.0 в игре: функция найдена, меню подключено уже на 1-м кадре, но «no saves in <игра>\Save» — gCGameApp::GetSaveGameFolder() возвращает «Save», а игра сохраняет в Documents\gothic3. Теперь ищется в обеих папках, берётся самый новый.
- Если LoadGame отказала (она отказывает до любых изменений), повтор через 60 кадров, до 5 попыток.
- Установлена 1.0.1 (SHA-256 68671DBD…) при запущенной игре: загруженная 1.0.0 перенесена в backup\devautoload\Script_DevAutoLoad.1.0.0.replaced.dll (Windows позволяет переместить загруженную DLL), копия backup\devautoload\Script_DevAutoLoad.1.0.1.dll. В игре не проверено.
- Проверено в игре (18:22): первая попытка, 'G3_World_01_0554' из Documents\gothic3, LoadGame ok за 8.6 с. От первого кадра до сейва ~9 с.

### 2026-12-10 22:30 QuestMarkers 1.6.2 — отметка игрока под отметками квестов
- Скриншот «Подмога — Синикар» (жёлтый): Синикар идёт рядом с игроком, его значок закрывала отметка игрока (рисовалась поверх). Теперь отметка игрока рисуется первой и чуть крупнее — NPC рядом виден, игрок виден вокруг него.
- Установлена 1.6.2 (SHA-256 f65436a7…), копии backup\Script_QuestMarkers.1.6.1.replaced.dll, .1.6.2.dll. Импорты 91/91.

### 2026-12-10 22:45 QuestMarkers 1.6.3 — разговоры по идущему квесту, диагностика целей
- Синикар дал квест «найди раба», раба на карте нет; персонаж, с которым можно поговорить по этому квесту (добавлен другим модом), тоже не отмечен.
- Реплики с условием «квест идёт» (Running, 7) раньше не собирались совсем. Теперь доступные (с учётом ветки диалога) показываются жёлтым у своего NPC; в лог — строки "  talk:".
- Цели: в лог (первые 2 открытия, до 300 квестов) для каждого идущего квеста пишется строка "  target: <имя> '<заголовок>' type N: цель(нужно/счётчик результат)" — shown / NOT FOUND / dead / done; квесты на предметы — "(items, not shown)". По ней видно, почему раба нет.
- Установлена 1.6.3 (SHA-256 be253f8d…), копии backup\Script_QuestMarkers.1.6.2.replaced.dll, .1.6.3.dll. Импорты 91/91. В игре не проверено.

### 2026-12-10 23:00 QuestMarkers 1.6.4 — результат поиска в строках "talk:"
- Лог 1.6.3: «Подмога» (Sinikar_Slaves, тип Report) — в данных квеста цель только Синикар (кому доложить); раба как цели нет. Зато найдена реплика FILLER710 по этому квесту у Мурака (условие «квест идёт») — это тот, кого нужно найти; с 1.6.3 он отмечается жёлтым, если найден в мире.
- 1.6.4: в строке "talk:" пишется результат (shown / NOT FOUND / dead). Установлена (SHA-256 02ed9b1e…), копии backup\Script_QuestMarkers.1.6.3.replaced.dll, .1.6.4.dll.

### 2026-12-10 23:10 QuestMarkers 1.6.5 — показ одного квеста сохраняется при закрытии карты
- Баг: после выхода из карты при следующем открытии сбрасывался режим «показан только квест». Open() очищал фокус. Теперь фокус сохраняется; заголовок пересобирается по новым отметкам; если у квеста отметок не осталось (решён) — фокус снимается и вид возвращается. ПКМ по-прежнему возвращает ко всем.
- Установлена 1.6.5 (SHA-256 21c4b561…), копии backup\Script_QuestMarkers.1.6.4.replaced.dll, .1.6.5.dll.

### 2026-12-10 23:30 QuestMarkers 1.6.6 — реплики, открывающиеся после разговора по квесту
- «Подмога»: раб и второй персонаж (добавлен другим модом, в журнал не пишет) — разные. У реплики такого NPC нет поля Quest, но может быть условие ConditionPlayerKnows (игрок уже слышал реплику X). Если X — реплика идущего квеста, NPC отмечается жёлтым по этому квесту; в лог "  linked talk:".
- Для диагностики в лог пишутся остальные доступные реплики с таким условием: "  open talk: info … owner … knows: …" (до 150).
- Установлена 1.6.6 (SHA-256 ffba190f…), копии backup\Script_QuestMarkers.1.6.5.replaced.dll, .1.6.6.dll. Импорты проверены.

### 2026-12-10 23:45 QuestMarkers 1.6.7 — убрана диагностика 1.6.6, дававшая исключения
- Лог 1.6.6: связей через ConditionPlayerKnows для «Подмоги» нет ("linked talk:" пусто; Sinikar_ready нигде не используется). Персонаж из другого мода к квесту так не привязан — нужно его имя.
- Диагностика "open talk:" вызывала IsAvailable для всех реплик без квеста: 3 исключения за открытие; после 20 мод отключает IsAvailable на всю сессию. Убрана; связь по PlayerKnows оставлена (проверяются только связанные реплики).
- Установлена 1.6.7 (SHA-256 feeb4ff2…), копии backup\Script_QuestMarkers.1.6.6.replaced.dll, .1.6.7.dll.

### 2026-12-10 23:55 QuestMarkers 1.6.8 — диагностика условий реплик сдачи
- «Доступ в Иштар» (Ishtar_Access): у Асама зелёная метка (реплика FILLERX2149, Delivery, ветка FILLER455), но в Иштар не пускают — не хватает репутации. По логу IsAvailable реплику пропускает.
- В лог для каждой реплики сдачи пишется строка "    conds:" — тип, цена в золоте, репутация (группа/отношение/количество), предметы, PAL, навыки, одежда, knows/knowsnot, второй NPC. По ней видно, чем реплика ограничена на самом деле.
- Установлена 1.6.8 (SHA-256 88fec88d…), копии backup\Script_QuestMarkers.1.6.7.replaced.dll, .1.6.8.dll.

### 2026-12-11 00:10 QuestMarkers 1.6.9 — сдача за проверкой репутации не зелёная
- Лог 1.6.8: у FILLERX2150 (Амуль) и FILLERX2149 (Асам) нет своих условий. В Data\Infos.pak: FILLER430 (Амуль, Bakaresh_Temple_Access) — условие 24 EnclaveFriend, скрипт Say/Say/SetGuardStatus(Raid|Inactive), CondPlayerKnows Amul_Tempel; FILLERX2150 (фанатский патч) — её дочерняя реплика сдачи. gCInfo_PS::IsAvailable условие EnclaveFriend не проверяет.
- Теперь если в цепочке родителей есть ещё не выбранная реплика EnclaveFriend/PoliticalFriend (24/25), сдача не считается доступной — NPC жёлтый. Когда репутации хватит и реплика будет выбрана, станет зелёным.
- Установлена 1.6.9 (SHA-256 2bec2773…), копии backup\Script_QuestMarkers.1.6.8.replaced.dll, .1.6.9.dll.

### 2026-12-10 19:05–19:09 CompanionGuard 1.0.1 — первая проверка в игре
- По логу: врезка в NewBalance+0x20DB5 и перехват CanBeKilled встали с первого кадра; множитель NPC↔NPC из ini = 0.50. Напарник Georg (HP 5200). За 4 мин: 60 ударов напарника (×2), 78 ударов по нему (×0.5), 64 раза CanBeKilled→0. HP опускалось до 1236/5200, смертей и строк WARNING нет, исключений нет.
- Строки «joined/left» повторяются при смене указателя сущности (вероятно, загрузка сейва или перезагрузка NPC) — это шум в логе, на работу не влияет.

### 2026-12-10 CompanionGuard 1.1.0 — напарник всё же умер
- Пользователь: напарник умер в бою, загружен сейв. В логе 1.0.1 WARNING нет: наблюдатель не увидел HP≤0, вероятно, мёртвого сразу убрало из отряда.
- Найдено: NewBalance+0x10022240 — при Alternative Balancing (EngineSetup+0x1EA) и сложности Hard урон стрел ×1.2 ПОСЛЕ ограничения CanBeKilled, удар может стать смертельным. Кроме того, смерть ставят IsDeadlyDamage→ZS_RagDollDead, SetTask(ZS_Dead/ZS_PiercedDead) в Script_Game/Statuses/Chszonszcze, Entity::Kill.
- 1.1.0: IsDeadlyDamage→0 для напарников (нокаут вместо смерти), хук PSRoutine::SetTask (смертельные состояния → ZS_Unconscious), хук Entity::Kill (нокаут). Каждый случай пишется в лог строкой «guard:». Наблюдатель теперь различает напарников по имени, пишет нокаут, подъём, состояние смерти и уход из отряда.
- Собрано без ошибок, копия `backup\Script_CompanionGuard.1.1.0.dll`. В игре не проверено.
- 2026-12-11: игра закрыта пользователем, установлено `scripts\Script_CompanionGuard.dll` 1.1.0 (SHA-256 0144843e…3a3fe4). Импорты 41/41 найдены. В игре не проверено.

### 2026-12-11 16:00 QuestMarkers 1.7.0 — горячая перезагрузка (режим разработки)
- Мод разделён: scripts\Script_QuestMarkers.dll теперь dev-загрузчик (G3-setup\QuestMarkers\mod\QuestMarkersLoader.cpp) — ставит все перехваты и передаёт вызовы в ядро. Ядро — scripts\QuestMarkersDev\QuestMarkers.core.dll (тот же Script_QuestMarkers.cpp с QM_CORE, без перехватов). Загружается копия QuestMarkers.core.loaded.dll; раз в секунду загрузчик смотрит дату ядра и при изменении (файл старше 1,5 с) закрывает карту, удаляет картинки, выгружает старое ядро и грузит новое.
- Сборка цели QuestMarkersCore сама копирует ядро в scripts\QuestMarkersDev\ (новая папка, создана сборкой). Шрифты GUI при перезагрузке остаются (несколько id на перезагрузку).
- Для публикации — обычная цель Script_QuestMarkers (одна DLL, как раньше): backup\Script_QuestMarkers.1.7.0.dll. Установленный загрузчик: SHA-256 c68133cf…, копия backup\Script_QuestMarkers.devloader.1.7.0.dll; ядро 2c16a43c…; 1.6.9 → backup\Script_QuestMarkers.1.6.9.replaced.dll. Импорты: ядро 76/76, загрузчик 21/21, одна DLL 91/91. Вернуть обычный режим: положить одну DLL вместо загрузчика. В игре не проверено.

### 2026-12-11 QuestMarkersDiag 1.1.0 — исправления по ревью и модульный тест
- Исходники 1.0.0 сохранены в `backup\QuestMarkersDiag-src-1.0.0\`.
- Исправлено: при загрузке сейва (мир пропал или поток стоял больше 3 с) состояние сбрасывается, и разница со старым сейвом больше не пишется как смена статусов; диалог проверяется каждый кадр, смена сразу после диалога пишется как «right after a dialog», а не «OUTSIDE dialog»; строка лога больше не может выйти за буфер (`SafeAppend`); все чтения движка идут через `Safe*` с копированием строк в буферы; отдельные пределы исключений (20 в IsAvailable — она отключается, 50 всего — диагностика останавливается); правила кандидатов как в QuestMarkers 1.7 (Running-разговоры считаются как «talk-only», постоянные Delivery не считаются, у «можно взять» фильтр «уже сказано»); подпись строки без координат строится отдельно, а не вырезается из текста.
- Логика без движка вынесена в `QuestMarkersDiag\QuestMarkersDiagLogic.h`; тест `tests\QuestMarkersDiagLogicTest.cpp` → `build\tests\Release\QuestMarkersDiag_LogicTest.exe` (и `ctest -C Release`): 67 проверок, 0 FAIL. Описание — `QuestMarkersDiag\tests\README.md`.
- Собрано без ошибок и предупреждений, копия `backup\Script_QuestMarkersDiag.1.1.0.dll` (391 680 байт, SHA-256 d6b38b37…ec76df30). В `scripts\` не установлено, в игре не проверено.
- 2026-12-11: игра закрыта, установлено НОВЫМ файлом `scripts\Script_QuestMarkersDiag.dll` 1.1.0 (SHA-256 d6b38b37…ec76df30). Импорты 35/35 найдены (Engine 4, Game 7, SharedBase 24). В игре не проверено — чек-лист в `QuestMarkersDiag\tests\README.md`. Убрать: перенести DLL в `backup\`.

## 2026-12-11 16:01 — QuestMarkers 1.8.0: «к себе»
- Карта: Пробел, средняя кнопка мыши или кнопка «[к себе — Пробел]» внизу справа — центр на игроке, масштаб не меньше 4 (ближний вид сохраняется), кольцо вокруг игрока на 2,5 с.
- Логика вынесена в `QuestMarkers/mod/QuestMarkersLogic.h`, тест `tests/QuestMarkersLogicTest.cpp` (ctest): 18 проверок, 0 FAIL.
- Установлено горячей перезагрузкой: собрано только ядро → `scripts\QuestMarkersDev\QuestMarkers.core.dll`, в логе `core 1.8.0 active (load #2)`; игра не перезапускалась.
- Бэкап: `backup\Script_QuestMarkers.1.8.0.dll` (одна DLL для публикации), `backup\QuestMarkers.core.1.8.0.dll`.

## 2026-12-11 16:28 — QuestMarkers 1.9.0: метки в мире, действия, вещи
- Метки в мире (карта закрыта, ничего не открыто): значок над NPC, ниже — что сделать и расстояние. Слои карты в радиусе `WorldRadius` (60 м); квест, выбранный на карте, — на любом расстоянии, за экраном прижат к краю. Переключатель «Метки в мире» в легенде, `WorldMarkers` / `WorldRadius` в Ini.
- Проекция: `eCCameraBase::WorldToScreen` = D3D вид×проекция, пиксели + глубина 0..1 (сверено с матрицами по логу); `GetZAxis` не направление взгляда — не используется.
- Действия у каждой метки: «убить / победить / поговорить с / привести / найти …» по типу квеста (список, подсказка, мир).
- Вещи для квестов «собрать» (HasItems): экземпляры шаблона из сцены (`eCSceneAdmin::GetEntitiesByName`, лежащие = enabled+pickable), 15 ближайших на вещь, «найти <имя>». Щелчок по строке списка — эта метка ведётся в мире.
- Данные в мире обновляются раз в 30 с и после каждого диалога/меню (сбор 24 мс).
- `Ini\QuestMarkers.ini`: добавлены WorldMarkers/WorldRadius (старый файл: `backup\QuestMarkers.ini.before-1.9.0`).
- Тесты: 59 проверок, 0 FAIL. Установлено горячей перезагрузкой. Бэкап: `backup\Script_QuestMarkers.1.9.0.dll`, `backup\QuestMarkers.core.1.9.0.dll`.
- 16:40: поиск вещей по части имени пробовали и откатили (сбор 614 мс). Лог: недостающего It_FiremageCup в мире нет как сущности — он в сундуке/инвентаре; благословлённые кубки — выключенные сущности на алтаре.

## 2026-12-11 — QuestMarkers 1.9.1
- Метки в мире: своё преобразование по матрице вида (qml::PlaceFromView) вместо WorldToScreen для меток у края — метка больше не прыгает с левого края на правый, когда цель проходит сбоку от камеры.
- Текст меток в мире крупнее, с обводкой: новый ключ WorldTextSize (% от шрифта карты, по умолчанию 120) в Ini\QuestMarkers.ini.
- Выключенные NPC (ещё не появились по сюжету, напр. FarmerRanger в пещере) в мире не показываются.
- Вещи квестов HasItems, которых нет на земле, ищутся в сундуках и у NPC (обход графов сцены + gCInventory_PS::FindStackIndex), подпись «забрать X у Y» / «найти X (Сундук)». Сбор 25 → 55 мс, при открытии карты и в мире не чаще раза в 2 мин.
- Тесты: 70 проверок, 0 FAIL. Копии: backup\Script_QuestMarkers.1.9.1.dll, backup\QuestMarkers.core.1.9.1.dll. В игре работает через загрузчик (горячая перезагрузка, load #11).
- 1.9.1 доп.: вещи у торговцев → «купить X у Y», добыча → «победить Y и забрать X»; служебные наборы сокровищ без имени (Plunder_*, RandomTrader_*, TS_Trophy_*) не показываются. 12-й огненный кубок — у Масила. Тесты 73/0 FAIL. Копии в backup обновлены.
- Проверено пользователем: метки в мире 1.9.1 работают.

## 2026-12-11 — QuestMarkers 1.9.2
- Над NPC в мире только значки (крупнее); текст «что сделать + расстояние» — у того, на кого смотришь (ближайший к центру экрана). Ключ WorldText=look|never|always. Тесты 79/0 FAIL. Копии: backup\Script_QuestMarkers.1.9.2.dll, backup\QuestMarkers.core.1.9.2.dll.
- 1.9.2 доп.: значки проверены пользователем. Выключенные NPC скрываются только ближе 150 м (19 «выключенных» разом, вкл. город MoraSul — вероятно, просто не подгружены издалека).

### 2026-12-11 17:11 CompanionGuard 1.2.0 — погиб спутник, которого мод не считал напарником
- Лог 1.1.0: все 4 хука встали; в отряде виден только Georg (тип Party), он жив. Погибший спутник в логе не появлялся → у него другой PartyMemberType (или игрок не лидер).
- 1.2.0: защищаются типы Party, Mob, Slave (наёмники, квестовые спутники, рабы); Summoned и Controlled — нет. Наблюдатель пишет каждого члена отряда с типом и «protected/not protected». Любая смерть NPC, которого ведёт игрок или который в состоянии Follow, но не защищён, пишется строкой `guard: NOT PROTECTED`.
- Логика вынесена в `mod\CompanionGuardLogic.h`, тест `tests\CompanionGuardLogicTest.cpp` (ctest): 25 проверок, 0 FAIL. Импорты 42/42. Ручной чек-лист: `CompanionGuard\tests\README.md`.
- Собрано: `backup\Script_CompanionGuard.1.2.0.dll` (SHA-256 dc88d562…16cf20). НЕ установлено: игра запущена (DLL занята).
- 2026-12-11: погибли Лестер и Ангар. В QuickSave (17:11) у них gCParty_PS.PartyMemberType = 3 (Slave), а лидер = PC_Hero (054d6e4a…). У Георга тип 1 (Party). Ещё в сейве: один Mob без лидера и 33 Summoned. Записи NPC опознаны по Voice/RoleDescription (Lester / AngarArmor). Лишние спутники от перка сборки оформлены как Slave, поэтому 1.1.0 их не защищала. 1.2.0 защищает Slave, но игра запущена (DLL занята), версия 1.2.0 ещё не установлена.
- 2026-12-11: игра закрыта, установлено `scripts\Script_CompanionGuard.dll` 1.2.0 (SHA-256 dc88d562…16cf20). В игре не проверено.
- 2026-12-11 17:23–17:28: проверено в игре. Защищены Angar и Lester (Slave), Georg (Party). Около 4 мин боя: 194 удара напарников, 224 удара по ним, ни одной смерти, строк NOT PROTECTED нет. Запись в 17:23:34–41 «left/in the party» — кратковременная, вероятно загрузка сейва.

## 2026-12-11 — QuestMarkers 1.10.0
- Поиск на карте: строка под заголовком (щелчок → ввод, рус/англ по раскладке Windows через ToUnicodeEx), фильтр квестов по названию/NPC/действию/месту, все слова запроса, ё=е. Enter/щелчок — конец ввода, Esc/ПКМ — сброс. Тесты 91/0 FAIL. Копии: backup\Script_QuestMarkers.1.10.0.dll, backup\QuestMarkers.core.1.10.0.dll.
- 1.10.0 доп.: поиск проверен пользователем ('куб', 'маги' работают). Лог причины закрытия карты (window: closing - ...). Разговоры/сдача, принадлежащие не-NPC (HolyFire_Tester — священный огонь, освящает кубки и сам закрывает квесты Карлена/Конрада), ищутся по имени в сцене, подпись «использовать: <имя>». Тесты 93/0 FAIL.
- 1.10.0 доп. 2: метки «отдать <вещь>: <NPC>» для диалогов без квеста, где игрок отдаёт предмет (Give(player|npc|item), не золото), доступных сейчас; раздел «Отдать вещи». Случай: 12 освящённых кубков рыцарям (Венцель, Роланд, Хавьер, Маркус, Тордир, Круз, Оливье, Фритьоф...). Тесты 100/0 FAIL.
- 1.10.0 доп. 3: «Отдать» только если предмет реально в сумке игрока (меха Кетилю, грибы Августино и т.п. появлялись без предметов: 23 метки). Тесты 100/0 FAIL.
- 1.10.0 доп. 4: «Отдать вещи» — одна строка/фокус на NPC (ключ give:item:npc), строка «Тордир — отдать Освященный кубок Огня». Тесты 102/0 FAIL.
- 1.10.0 доп. 4 проверено пользователем: фокус на одном рыцаре работает (карта и мир).
- 1.10.0 доп. 5: Esc больше не сбрасывает поиск (сбрасывал, а игра тем же Esc открывала меню и закрывала карту → поиск пропадал). Сброс — ПКМ. Тесты 102/0 FAIL.
- 1.11.0: Ini\QuestMarkers.find.txt — список шаблонов предметов (It_...), раздел «Ищу предметы» на карте: где лежит / у кого (NPC, сундук, торговец). Код поиска предметов квестов вынесен в AddItemSearch. Добавлен It_Breastplate (нагрудник для «Первоклассных доспехов»). Тесты 108/0 FAIL.
- 1.11.0 доп.: рецепты в поиске подписаны «Рецепт: …» (фокус-имя рецепта = имя изделия); диагностика «unmarked:» — выполняемые квесты без единой метки (жалоба: квест мода «Старое знакомство»). Тесты 112/0 FAIL (2 FAIL по '_'|32 исправлены до установки релизной DLL).

## 2026-12-11 — StaleEntityGuard 1.2.0 (вылет при убийстве призраков в Нордмаре)
- ge3log37/39/40 (19:29, 20:33, 20:34): AV EIP 00000000 / 0005000B. Цепочка: PSFocus::GetFocusEntity() (Script.dll+55F0) → Entity ctor (+13C70) → Entity::AttachTo → call [vtable+A0h] на удалённом призраке (vtable 1008D194 — освобождённая память). Вызов внутри Script.dll, поэтому IAT-перехват 1.1.0 (только Script_Game.dll) не срабатывал. Фокус спрашивают многие моды (ResistanceHUD, StatBarValues, QuickLoot, NewBalance, Statuses, G3Fixes).
- 1.2.0: Guard 3 — патч в памяти Script.dll AttachTo+20h (13 байт → jmp Guard3), проверка vtable/слота, мёртвая сущность → путь «нет сущности» (+14037). Лог пишет вызывающих со стека. Логика в StaleEntityGuardLogic.h, тесты 22/0 FAIL (включая проверку байтов установленного Script.dll).
- Установлено scripts\Script_StaleEntityGuard.dll 1.2.0 (SHA-256 977cfa9463e4da35…), копия backup\Script_StaleEntityGuard.1.2.0.dll; 1.1.0 в backup. В игре не проверено.
- 1.2.0 в игре: защита загрузилась (inline guard OK), срабатываний не было. Новый вылет ge3log41 (20:42) — другой: gCProjectile_PS::Shoot → Game+151E30 целится в удалённого призрака, GetPropertySet(VisualAnimation) = FFFFFFFF → GetActor → AV Engine+888A0. Цель снаряду задают Script_Game / Script_NewBalance (PSProjectile::SetTarget).
- 1.3.0: Guard 4 — патч Game+151E70 (8 байт → jmp Guard4): мусорный визуал цели → штатная ветка движка «нет визуала» (+151F87, прицел по позиции цели). Тесты 37/0 FAIL (включая байты установленных Script.dll и Game.dll). Установлено scripts\Script_StaleEntityGuard.dll 1.3.0 (SHA-256 f68f16cfd48e96aa…), копия backup\Script_StaleEntityGuard.1.3.0.dll. В игре не проверено.
- 1.3.0 в игре (20:46): защита №3 сработала 12 раз (фокус на мёртвом призраке DFAD2810 запрашивали Script_Statuses+10435 и Script_StatBarValues+18BA). Затем вылет ge3log42: HUD gCHUDPage (Game+A5AD9) → GetPropertySet(3Ch) на том же мёртвом призраке = FFFFFFFF → поиск в хеш-таблице Game+163594 (map 0xA7) → AV.
- Корень всех трёх: eCEntityProxy::GetEntity (Engine+5370) отдаёт закешированный указатель удалённой сущности.
- 1.4.0: Guard 5 — патч Engine+5381 (7 байт → jmp Guard5): vtable в Engine/Game — быстрый путь; иначе проверка, удалённая сущность → GetEntity возвращает NULL. Тесты 49/0 FAIL (включая байты Script.dll, Game.dll, Engine.dll). Собрано: backup\Script_StaleEntityGuard.1.4.0.dll (SHA-256 de182c0e7c87f3b6…). НЕ установлено: игра запущена (DLL занята).
- 2026-12-11: игра закрыта, установлено scripts\Script_StaleEntityGuard.dll 1.4.0 (SHA-256 de182c0e7c87f3b6…). В игре не проверено.
- 2026-12-11 20:51: первый запуск с 1.4.0 — окно R6025 «pure virtual function call» при старте (FPS 0.1), дамп CrashDumps\Gothic3.exe.16428.dmp. Исключение 40000015 (abort) из CRT Game.dll; на стеке eCApplication::DoRender и gCAmbientModule::UpdateClimate. Загружены только скрипты до G3Fixes (последние: Statuses, NewBalance, G3Fixes); Script_StaleEntityGuard.dll в процесс НЕ загружен, его лог не перезаписан → 1.4.0 не причастен. Разовый сбой при запуске; при повторе — разбирать дальше.
- 2026-12-11 20:54–21:00: повторный запуск OK. 1.4.0 работает в игре (VERIFIED): >5000 раз GetEntity вернул NULL вместо удалённой сущности — gCProjectile_PS::GetDirection (Game+151E47, снаряд в мёртвого призрака), gCFocus_PS::GetFocusEntity (Game+6E169, тысячи раз в секунду), gCScriptProcessingUnit::GetTargetEntity (Game+16F0D1). Игра не вылетела.
- 2026-12-12 11:46: QuestMarkers 1.12.0 — у целей квестов свои значки по типу: убить (череп), победить/арена/поединок (мечи), прогнать (бегущий), привести/сопроводить (двое), куда привести/дойти (флаг), найти и поговорить (облачко), предмет (камень), ограбить (мешок), освободить (замок), заклинание (искры); прочее — старый прицел. Цвет фона прежний (фиолетовый). Новые файлы: Data\_compiledImage\QuestMarkers\QM_T_*.png (10 шт., новые, ничего не перезаписано). Ядро загружено на горячую (load #2). Тесты 137/0 FAIL, ctest 100%. Бэкап: backup\Script_QuestMarkers.1.12.0.dll, backup\QuestMarkers.core.1.12.0.dll. В игре не проверено.
- 2026-12-12 11:47: 1.12.0 в логе: типы целей определились (kill 48, place 5, talk 21, item 57, plunder 2, free 12, spell 11), но новые QM_T_*.png игра не видит до перезапуска (файловая система игры читается при старте) — пока рисуется старый прицел.
- 2026-12-12 11:48: после перезапуска: images: 20 icons ok, ядро 1.12.0 load #1, исключений нет. Внешний вид значков пользователь ещё не подтвердил.
- 2026-12-12: 1.12.0 значки целей проверены пользователем на карте (VERIFIED).
- 2026-12-12 11:52: 1.12.0 доп.: в легенде карты под строкой «Цели квестов» — значки видов целей с подписью и числом («убить 48»), только существующие виды, в несколько рядов; строки легенды ниже сдвинуты, щелчки пересчитаны (qml::LegendRowOf/LegendItemAt/FlowRows). Тесты 157/0 FAIL, ctest 100%. Ядро загружено на горячую (load #2). Бэкапы 1.12.0 обновлены. В игре не проверено.
- 2026-12-12 11:56: QuestMarkers 1.12.1 — группы целей в легенде: галочка ☑/☐ скрывает/показывает группу (сохраняется в ini: HideTargets=kill,item…), щелчок по значку/подписи — показать только эту группу (плашка сверху, ПКМ/щелчок по плашке/повторный щелчок — назад; при этом слой «Цели» может быть выключен). Работает и для меток в мире (в пределах радиуса). Тесты 175/0 FAIL, ctest 100%. Ядро на горячую (load #3). Бэкап: backup\Script_QuestMarkers.1.12.1.dll, backup\QuestMarkers.core.1.12.1.dll. Шаблон mod\QuestMarkers.ini: описан ключ HideTargets. В игре не проверено.
- 2026-12-12 11:58: 1.12.1 проверено по логу: выбор групп kill/item/plunder/place/free/spell и выход из режима работают, скрытие plunder/free работает, HideTargets=free сохранён в Ini\QuestMarkers.ini, исключений нет.
- 2026-12-12 12:27: QuestMarkers 1.12.2 — разговор после выполненного квеста типа Parent (меню, gEInfoType 4) больше не даёт оранжевую метку: Augustino_04 «о грибах» — меню трёх повторяемых обменов (_06/_07/_08), а не награда. Дети-меню получают свои метки сами (обмены отсеиваются как торговля). В лог добавлен разбор команд разговоров после квеста. Тесты 179/0 FAIL, ctest 100%. Ядро на горячую (load #5): blocked 2 → 1. Бэкап: backup\Script_QuestMarkers.1.12.2.dll, backup\QuestMarkers.core.1.12.2.dll.
- 2026-12-12 12:33: QuestMarkers 1.13.1 (поверх 1.13.0 из сессии-ответвления) — цель «найти и поговорить с X» (Report) показывается, только если у X есть доступный разговор по этому квесту (не проведённый или повторяемый, ветка открыта). Повод: скрытые служебные квесты AsaruRuinTeleport и NomadsLiveInBraga — у Асару только тренировка. В логе цели помечаются «no talk with it». Тесты 199/0 FAIL, ctest 100%. Ядро на горячую (load #7). Бэкап: backup\Script_QuestMarkers.1.13.1.dll, backup\QuestMarkers.core.1.13.1.dll. В игре не проверено.
- 2026-12-12 12:35: QuestMarkers 1.13.2 — правило 1.13.1 было слишком жёстким: скрыло 40 целей «поговорить», включая настоящие квесты (Война за Нордмар → Ли, Клятвопреступник → Торн): обычные Report-квесты засчитываются любым разговором, своей реплики у NPC нет. Теперь без разговора скрываются только цели квестов без названия в журнале (служебные: AsaruRuinTeleport, NomadsLiveInBraga, NomadsLiveInLago, TraderArmin_Report_Chest). Тесты 200/0 FAIL, ctest 100%. Ядро на горячую (load #8). Бэкап 1.13.2.
- 2026-12-12 12:36: 1.13.2 проверено по логу: скрыты ровно 4 цели служебных квестов (Асару ×2, Шакьор, TraderArmin), целей 156 → 152, «поговорить» 21 → 17, исключений нет.
- 2026-12-12: проверка автотестов QuestMarkers мутациями: было 71/94 поймано, найдено 13 дыр (граничные значения, вертикаль PlaceFromView, группа «прочее» = 0, PlayerGivesItem принимал начало слова как совпадение — в тестах); добавлено 24 проверки (224/0 FAIL, ctest 100%), стало 84/94, 10 оставшихся эквивалентны. Стенд: QuestMarkers\mod\tests\mutation.py (сборка в build\mutation). Код мода не менялся.
- 2026-12-12 12:49: QuestMarkers 1.13.3 — счётчики легенды (слои и значки целей, плашка «только цели») считают только квесты текущего вида: в обычном без скрытых, в виде «Скрытые квесты» только скрытые. Повод: скрытый Hamil_SolveSecret (Немрок, награда) давал «Выполнен, есть разговор после (1)». Строка collect в логе по-прежнему считает всё. Тесты 231/0 FAIL (включая проверки из сессии мутаций), ctest 100%. Ядро на горячую (load #2). Бэкап 1.13.3. В игре не проверено.
- 2026-12-12: 1.13.3 проверено пользователем: счётчик «Выполнен, есть разговор после» = 0 при скрытом Hamil_SolveSecret (VERIFIED).
- 2026-12-12: в G3-setup\QuestMarkers\mod заведён локальный git (ветка main, коммит ec09f7a = 1.13.3; build/ и логи в .gitignore; автор local author только для этой папки; никуда не отправляется).
- 2026-12-12 12:55: QuestMarkers 1.13.4 — фокус на квесте учитывает слои и группы целей (карта, список, мир): при выключенном «В процессе» и фокусе на цели «убить» жёлтые «поговорить» этого квеста больше не показываются. Если у квеста ничего не проходит фильтры — показывается весь (фокус не бывает пустым). Скрытые квесты в мире по-прежнему не видны. Тесты 237/0 FAIL, ctest 100%, ядро на горячую (load #3), бэкап 1.13.4, git-коммит. В игре не проверено.
- 2026-12-12: 1.13.4 проверено пользователем: при фокусе на цели саблезубов видна только цель (VERIFIED).
- 2026-12-12 13:04: QuestMarkers 1.13.5 — «взять квест» больше не ставится на реплику-меню (тип Parent), если под ней нет ни одной реплики того же квеста. Повод: «Согласие рудоплавов» у Ларсона — меню переплавки TR_Larson_SmeltingMainParent_01 с Quest=Ingvar_OreSmith в данных, внутри только переплавка. По данным всех слоёв Infos таких меню-предложений 2: Ларсон (убран) и Kirk_FindTempleKey (оставлен, под ним реплика квеста). Лог: offer: ... no marker — только Ларсон. Тесты 240/0 FAIL, ctest 100%, ядро на горячую (load #4), бэкап, git. В игре не проверено.
- 2026-12-12: 1.13.5 проверено пользователем: Ларсон пропал с карты (VERIFIED).
- 2026-12-12 13:11: QuestMarkers 1.13.6 (диагностика, поведение карты не менялось) — в лог пишутся «general offer:» = обычные реплики (cond General) с квестом, который ещё не взят. Повод: «рыцарь даёт квесты, а на карте их нет». По данным ARP у Knight_Erant_Nordmar единственный свой квест ARP_Knight_Erant_Normar_Goto_Mine (Activator, после ARP_Knight_Nordmar_3_B = печь освобождена), остальные квесты ARP у Knight_Erant (Кап Дун) и Knight_Erant_Desert (Варант) и стартуют обычными репликами без RunQuest. В текущей игре 13 general offer, из них 4 у квестов без реплики-предложения: Hanson_DeerPlateau, NPC_Hunter_Help_01, PD_Help_Ned, Zapotek_TreatInog. Тесты 240/0 FAIL, бэкап, git.
- 2026-12-12 13:13: QuestMarkers 1.13.7 — квесты, выдаваемые обычной репликой (cond General, без реплики-предложения в данных, напр. ARP-рыцари), теперь в «Можно взять». Лог: +4 метки (Хансон «Убей оленей на плато», охотник «Тролль», Джек «Помощь штурмана», Запотек «Иног»), take 31 → 35, исключений 0. Тесты 245/0 FAIL, ctest 100%, бэкап, git. В игре не проверено.
- 2026-12-12: 1.13.7 проверено пользователем: Хансон выдаёт «Убей оленей на плато» через обычную реплику (VERIFIED) — подтверждает, что движок сам запускает квест из реплики cond General.
- 2026-12-12 13:18: QuestMarkers 1.13.8 — обычная реплика выдаёт квест, если у квеста нет реплики-предложения, ДОСТУПНОЙ сейчас (было: нет в данных). Повод: Hanson_BringFur «Отнеси шкуры» — его Activator-реплика требует Hanson_Outdoor и недоступна, а квест Хансон выдаёт обычной репликой. Лог: take 34 → 39, новые: 4 камня барьера Ванграда (Karrypto_Report_MagicBarrier), Осмунд «Найди шаманов орков». Тесты 245/0 FAIL, бэкап, git. В игре не проверено.
- 2026-12-12 13:35: QuestMarkers 1.13.9 — обычные реплики (cond General) идущего квеста показываются жёлтыми «поговорить» так же, как реплики cond Running. Повод: Штефан «Проблемы в долине: Тролль» (NPC_Hunter_Help_01, мод из Infos.m22, тип Report с целью = сам Штефан): шаги «купить бочку пива у трактирщика Монтеры / шнапса у Флинта» — General-реплики, на карте был только Штефан. Лог: строки «general talk:». Тесты 245/0 FAIL, бэкап, git. Ждёт проверки в игре (после загрузки ядра сбора ещё не было).
- 2026-12-12: 1.13.9 по логу: «general talk» ровно 3 — трактирщик Монтеры и Флинт (Штефан, бочки), Хамлар (PD_Litle_Island); running 106 → 109, исключений 0.
- 2026-12-12 13:40: QuestMarkers 1.13.10 — в лог пишется переключение слоёв легенды («legend: layer ShowRunning on/off»). Повод: при проверке 1.13.9 поиск «трол» в 13:38:31 был при выключенном «В процессе» (match shown-kind 0), слой включён щелчком в 13:38:38 (время записи QuestMarkers.ini), без следа в логе. Тесты 245/0 FAIL, бэкап, git.
- 2026-12-12: 1.13.9/1.13.10 проверено пользователем: в квесте Штефана видны Даниэль (трактирщик Монтеры) и Флинт (VERIFIED).
- 2026-12-12 14:04: QuestMarkers 1.13.11 — щелчок по строке списка показывает только эту строку (её NPC) на карте, в списке и в мире; повторный щелчок по ней — весь квест; ПКМ — всё. Плашка: «только: поговорить с X  [весь квест — щелчок по строке, все — ПКМ]». Лог: «focus: line …» / «focus: whole quest …». Повод: «Сила предков» — щелчок по Ратгару показывал и Керта с Крушаром. Тесты 251/0 FAIL, ctest 100%, ядро на горячую (load #2), бэкап, git. В игре не проверено.
- 2026-12-12: 1.13.11 проверено пользователем: щелчок по Ратгару показывает только его (VERIFIED).
- 2026-12-12 14:40: QuestMarkers 1.13.12 (диагностика) — для квеста в фокусе в лог пишутся пропущенные разговоры «focus talk skipped (already chosen / not available)» + условия. Повод: «Освободи плавильную печь» — помощники (Лиск, Грим, Морт, Йорн, Йенсгар, Ли, Торальд — реплики cond Running в Infos) не видны на карте. Тесты 251/0 FAIL, бэкап, git.
- 2026-12-12 14:50: QuestMarkers 1.13.13 (временная диагностика: все пропущенные реплики идущих квестов при первом сборе) → 1.13.14 (снова только для квеста в фокусе). Итог по «Освободи плавильную печь»: Лиск, Морт, Йенсгар, Йорн, Торальд, Грим, Ровольд — разговоры уже выбраны (already chosen), поэтому меток нет; Ли (SKALVERAM3545) недоступен — нужно событие Hoshi_Raus; ARP-рыцарь 3_A теперь тоже недоступен. Ошибки мода нет. В 1.13.12 фокусная диагностика молчала: при сборе фокус был пуст (сброс фокуса после горячей перезагрузки ядра). Тесты 251/0 FAIL, бэкап, git.
- 2026-12-12 14:46: QuestMarkers 1.13.15 — серые записи «уже поговорил с X» (✔, QM_Done.png) для разговоров идущего квеста, которые игрок уже выбрал: только для квеста в фокусе (карта, список, подсказка), не в мире, не в счётчиках, слои их не скрывают. Добавляются последними (живая запись того же NPC важнее). Новый файл Data\_compiledImage\QuestMarkers\QM_Done.png — до перезапуска игры вместо него жёлтый значок. Лог: «collect: N already-talked entries». Тесты 255/0 FAIL, ctest 100%, ядро на горячую (load #6), бэкап, git. В игре не проверено.
- 2026-12-12: 1.13.15 проверено пользователем по скриншоту: в фокусе «Освободи плавильную печь» серым видны Морт, Йенсгар, Йорн, Торальд, Грим; Ровольд остаётся жёлтым (живая запись важнее). Значок ✔ — после перезапуска игры.
- 2026-12-12 14:51: QuestMarkers 1.13.16 — «уже поговорил» показывается и в мире (только квест в фокусе, серый текст, значок ✔; живая метка того же NPC важнее). Повод: Торальд не отмечен в мире. После перезапуска игры в 14:50 «images: 21 icons ok» — серый значок QM_Done загружен. Тесты 256/0 FAIL, бэкап, git. В игре не проверено.
- 2026-12-12: 1.13.16 проверено пользователем: Торальд («уже поговорил») виден в мире (VERIFIED).
- 2026-12-12 15:45: QuestMarkers 1.13.17 (диагностика трофеев) — для предмета квеста, которого нет ни на земле, ни в инвентарях: наборы сокровищ (gCTreasureSet_PS) с этим предметом и существа, у которых этот набор в TreasureSet1..5. Итог: It_SnowTroll_Bone (Петар) → набор TS_Trophy_SnowTroll (распределение 2 = Trophy) → 5 снежных троллей (Troll_Snow, слот 1), ближайший 460 м; 9411 существ проверено. It_WhiteDeer_Fur — 0 наборов. Карта не менялась. Тесты 256/0 FAIL, бэкап, git.
- 2026-12-12 15:48: QuestMarkers 1.13.18 — метки «убить → трофей»: если предмета квеста нет нигде, мод находит набор сокровищ (Trophy/Plunder) с ним и живых существ, у которых он в TreasureSet1..5; до 5 ближайших — цели с черепом «убить Снежный тролль и снять Кость…». Мёртвые/выключенные не отмечаются. Сбор: целей 126→131, исключений 0. Тесты 265/0 FAIL, бэкап, git. Ждёт проверки в игре.
- 2026-12-12 15:52: QuestMarkers 1.13.18 ПРОВЕРЕНО в игре: снежные тролли с черепом видны на карте у квеста Петара.
- 2026-12-12: Ini\QuestMarkers.find.txt: добавлена строка It_Sword_RawOre (чистая рудная болванка) по просьбе.
- 2026-12-12: find.txt: It_Sword_RawOre заменён на It_Sword_PureOre (чистая рудная болванка для Доспехов Титана).
- 2026-12-12 16:10: QuestMarkers 1.13.19 — «Ищу предметы»: (1) источники-трофеи/добыча ищутся всегда, даже если предмет у кого-то есть; (2) NPC, которые выдают предмет в ещё не пройденном разговоре (Give npc→player, не повторяемый), — метка «получить X у Y», с пометкой «(разговор пока недоступен)», если реплика ещё не в меню. Чистая рудная болванка: Королевский сундук + Керт (награда Kerth_FreeNordmar); лут-набор только TS_Treasure_FaringChest (сундук). Тесты 281/0 FAIL. Замечание: промежуточная сборка с 1 упавшим тестом (ошибка в самом тесте) успела загрузиться горячо на ~30 с (load #3) — сборка ядра сама копирует его в игру. Бэкап, git.
- 2026-12-12 16:13: QuestMarkers 1.13.19 ПРОВЕРЕНО по логу и скриншоту (3 строки чистой болванки). 1.13.20 — в «Ищу предметы» действие без повторного названия предмета: «лежит: Королевский сундук», «получить у Керт (разговор пока недоступен)», «купить у …», «убить … (трофей)». Тесты 292/0 FAIL (до сборки ядра). Бэкап, git.
- 2026-12-12 16:14: QuestMarkers 1.13.20 ПРОВЕРЕНО (скриншот): «лежит: Королевский сундук», «получить у Герман» (NPC_Goldsmith), «получить у Керт».
- 2026-12-12 publish prep: ResistanceHUD\package\ResistanceHUD.ini (Russian-only comments) -> backup\ResistanceHUD.package.ini.ru-only.20261212, replaced by an EN+RU file
- 2026-12-12 DevAutoLoad renamed to AutoLoad (user request): G3-setup\DevAutoLoad -> G3-setup\AutoLoad; old build -> backup\DevAutoLoad.build.20261212, old release -> backup\DevAutoLoad.release.20261212
- 2026-12-12 publish\CHECKLIST_RU.md (old, 4 mods) -> backup\CHECKLIST_RU.20261212.md; new checklist for 10 mods
- 2026-12-12 installed AutoLoad 1.1.0 (renamed DevAutoLoad): scripts\Script_DevAutoLoad.dll -> backup\Script_DevAutoLoad.1.0.1.dll; Ini\DevAutoLoad.ini copied to backup\DevAutoLoad.1.0.1.ini and moved to Ini\AutoLoad.ini (same settings); scripts\Script_AutoLoad.dll from the release
- 2026-12-12 20:36 QuestMarkers README (EN+RU) marked WIP (repo commit a6a8447); release 1.13.20 repackaged (same DLL): old folder + both zips -> backup\QuestMarkers-1.13.20*.20261212_203629; Test-Release 172/0 FAIL; QuestMarkers-1.13.20.zip replaced in GitHub release v2026.12 (manual.zip unchanged, byte-identical)
- 2026-12-12 20:38 QuestMarkers starter-readme EN/RU/DE/PL/UK: WIP line added (originals -> backup\QuestMarkers.starter-readme.20261212_pre-wip); release repackaged, previous output -> backup\QuestMarkers-1.13.20*.20261212_203810; Test-Release 172/0 FAIL; repo commit d7606a3; QuestMarkers-1.13.20.zip (947730 B) replaced in release v2026.12
- 2026-12-12 20:45 Note "installing through Union+ (UnionStarter) not tested" added to 72 texts (10 mods README EN/RU, 50 starter-readme, root README EN/RU); originals -> backup\union-note.20261212_pre; Test-Release.ps1 +3 checks (30 FAIL on old releases, 1144/0 FAIL after); all 10 releases repackaged (same DLLs), old output -> backup\<Mod>-<ver>*.20261212_2042xx; 4 manual zips (AutoSteal, DialogHotkeys, EscEndDialog, QuickSleep) had identical content, published copies restored from backup; commit 253c13c; 10 main zips replaced in release v2026.12
- 2026-12-12 21:20 Clean-clone build test (per README) in G3-setup\publish\cleanbuild-test: 10/10 mods build, all tests pass (ctest 3/3 + 9 test exes; LocateTest needs Game.dll). In %TEMP% Bitdefender removed 7 of 9 test exes (DLLs untouched). ResistanceHUD\mod\CMakeLists.txt: /EHsc for the unit test (original -> backup\ResistanceHUD.CMakeLists.20261212_pre-ehsc.txt); release not rebuilt (test-only change).
- 2026-12-12 G3-setup\publish\cleanbuild-test (clean-clone build check) -> backup\cleanbuild-test.20261212
- 2026-12-12 21:30 GitHub repo ferrum-dev/gothic3-script-mods made PUBLIC (user request); checked anonymously: release v2026.12 downloadable
- 2026-12-12 GitHub repo renamed gothic3-script-mods -> gothic3-ferrum-mods (user choice); local clone folder publish\github\gothic3-script-mods -> publish\github\gothic3-ferrum-mods, origin URL updated; make-github-tree.ps1 and CHECKLIST_RU.md updated (originals -> backup\*.20261212_pre-rename.*)
- 2026-12-12 .gitattributes (repo-root + clone): *.h linguist-language=C++ so GitHub stops listing Version.h as C (original -> backup\gitattributes.20261212_pre-linguist.txt)
- 2026-12-12 22:36: QuestMarkers 1.13.21 — диагностика: при открытии карты все квесты (ключ, статус, тип, папка, русское название) пишутся в QuestMarkers.quests.txt (в корне игры). 1.13.22 — реплика идущего квеста, где игрок отдаёт предмет (Оуэн берёт длинную кирку, квест Orrif_Report_PickAxe «Кирка для старателя»), теперь фиолетовая цель «отдать X (NPC)» со значком предмета, а не жёлтая «в процессе». Тесты 295/0 FAIL (до сборки ядра). Бэкап, git.
- 2026-12-12: QuestMarkers 1.13.22 ПРОВЕРЕНО в игре: Оуэн (кирка) фиолетовый.
- 2026-12-13 12:26: QuestMarkers 1.13.23 — безымянные подквесты (нет названия в журнале), чьи реплики пишут AddQuestLog другого идущего квеста, показываются внутри него: «Работа на ферме» (Brant_Report_Workers) ← Brant_BringNpc_Worker_01..03 (Лентяй, Бездельник, Лодырь), «Старик в беде» ← Elder_FollowNpc_KapDun. Предложение подквеста внутри идущего квеста = фиолетовая цель «поговорить с …». Лог: umbrella: 4 подквеста, исключений 0. Тесты 300/0 FAIL (до сборки ядра). Бэкап, git.
- 2026-12-13: QuestMarkers 1.13.23 ПРОВЕРЕНО в игре: работники видны в «Работе на ферме».
- 2026-12-13 12:31: QuestMarkers 1.13.24 — цель «найти и поговорить» (Report) у квеста с названием: если у NPC сейчас нет ни одного доступного разговора и он не торгует/не учит/не может присоединиться (gCDialog_PS), цель серая «<NPC>: пока не о чем говорить», видна только в фокусе квеста. Хавьер (CNQ FaringAttackPreparation) — серый; Петар, Роланд (торговля/обучение) — обычные. Ещё серые: Farmon, Otis/Mason/Daryl, Brontobb, KapotthCow, Kirk, NPC_Hunter. Тесты 309/0 FAIL (до сборки ядра). Бэкап, git.
- 2026-12-13 12:34: QuestMarkers 1.13.25 — серые цели «пока не о чем говорить» (1.13.24) видны всегда (флаг bLater), а не только в фокусе: Хавьер пропал с карты, потому что горячая перезагрузка сбросила фокус. Серый текст в списке/подсказке/мире, не считаются в легенде. Тесты 311/0 FAIL (до сборки ядра). Бэкап, git.
- 2026-12-13 12:35: QuestMarkers 1.13.26 — значок «пока не о чем говорить»: серый кружок с песочными часами QM_Later.png (новый файл, создан мной, скопирован в Data\_compiledImage\QuestMarkers\). Пока картинка не загружена (нужен перезапуск игры) — прежний значок цели. Тесты 315/0 FAIL (до сборки ядра). Бэкап, git.
- 2026-12-13 12:40: QuestMarkers 1.13.26 ПРОВЕРЕНО: images 22 icons ok после перезапуска. 1.13.27 — разговор по идущему квесту с NPC, который не выдавал квест (нет у него реплики Open/Activator этого квеста), = фиолетовая цель «поговорить с …» (значок разговора); квестодатель остаётся жёлтым. Патро («След войны», квест Рукварда). Сбор: в процессе 93→82, целей 96→107, исключений 0. Тесты 318/0 FAIL (до сборки ядра). Бэкап, git.
- 2026-12-13 12:42: QuestMarkers 1.13.28 — реплики сдачи идущего квеста, которые ещё недоступны (Патро: прощание после «След войны»), подписаны «потом: вернуться к …» и добавляются ПОСЛЕ разговоров и целей: раньше они шли первыми и (одна запись на квест+NPC) перекрывали живые шаги у того же NPC — Лавия (сопровождение) и др. Сбор: в процессе 77→57, целей 100→131, исключений 0. Тесты 319/0 FAIL (до сборки ядра). Бэкап, git.
- 2026-12-13: QuestMarkers 1.13.27/1.13.28 ПРОВЕРЕНО (скриншот «След войны»): Патро и Руквард «потом: вернуться к …» (жёлтые), Лавия «поговорить с» и Гнат «привести к» (фиолетовые).
- 2026-12-13 13:05: QuestMarkers 1.13.28 ПРОВЕРЕНО (скриншот: Лавия, Гнат, Патро, Руквард). 1.13.29 — DestinationEntity квеста: «привести к/дойти до» только для BringNpc/FollowNpc; у ограблений (тип 11) — «ограбить <сундук>» со значком ограбления; у остальных (убить и т.п.: «Убей Махмуда» → Сатурас) — жёлтое «потом: вернуться к …». Раньше везде было «привести к». Тесты 324/0 FAIL (до сборки ядра), исключений 0. Бэкап, git.
- 2026-12-14 14:41: QuestMarkers 1.13.30 (игра была закрыта — загрузится при запуске): число на значке карты, если у NPC/в точке больше одной строки (Кайор: 3 квеста; стая волков «Останки охотника» = один значок с числом — метки ближе 1/3 значка сливаются и без «Группировать»); убитая цель «убить» пропадает из мира сразу (проверка IsDead каждые 200 мс) + быстрый пересбор через ≥2 с после смерти цели или изменения инвентаря игрока (раньше раз в 30 с); сущность без места (анклав MoraSul в 0 0 0 = центр карты) ставится в медиану NPC её региона; реплика идущего квеста, ждущая предметов (Сенинда: календула для «Больной верблюд»), — ищем эти предметы (лежит/у кого). Тесты 332/0 FAIL. Бэкап, git.
- 2026-12-14 14:44: QuestMarkers 1.13.30 загружен при запуске (22 иконки, календула: 5 растений найдено, исключений 0). 1.13.31: строки типов в легенде (убить, поговорить, предмет…) фильтруют ВСЕ квесты (идущий квест на убийство = «убить»), а не только цели; щелчок по названию типа — только этот тип; щелчок по метке квеста в фокусе = только эта цель, второй щелчок = весь квест; записи без координат и без региона (TR_CounterNPC) убраны с карты. Тесты 340/0 FAIL. Бэкап, git.
- 2026-12-14 14:50: QuestMarkers 1.13.31 ПРОВЕРЕНО по логу (фильтр типов, клик по метке Сенинды; быстрый пересбор при сборе календулы). 1.13.32 — реплика идущего квеста, ждущая предметов, = два шага: «собрать X (n/m)» (где лежит/у кого; количество — ID2 команды Give, наличие — стопка в инвентаре игрока; собрано — шаг пропадает) и серое «потом: отдать X n/m (NPC)» с песочными часами, пока реплика недоступна. Тесты 345/0 FAIL, исключений 0. Бэкап, git.
- 2026-12-14 14:52: QuestMarkers 1.13.32 работает по логу (исключений 0). 1.13.33: предметы реплик без шаблона в игре пропускаются (Грок: 40 реплик с камнями _03.._40, которых нет); лог «talk needs items» ограничен; число на значке карты с тёмной обводкой. Тесты 346/0 FAIL. Бэкап, git.
- 2026-12-14: QuestMarkers 1.13.33 ПРОВЕРЕНО: числа на значках карты с обводкой читаются.
- 2026-12-14 14:54: QuestMarkers 1.13.32 ПРОВЕРЕНО (скриншот: «собрать Ящик с товарами (0/5)» ×3, песочные часы у Акорвы), повторный щелчок по метке работает. 1.13.34: цель «найти и поговорить с Койлек», у которого все реплики квеста ждут предметов, становится серым шагом «потом: отдать … (NPC)» (целей 52→49). Тесты 347/0 FAIL, исключений 0. Бэкап, git.
- 2026-12-14: QuestMarkers 1.13.34 ПРОВЕРЕНО: у Койлека серый шаг «потом: отдать».
- 2026-12-14 15:08: QuestMarkers 1.13.35 (по итогам проверки): IsAvailable отключается только при 20 его собственных исключениях за минуту (раньше — любые 20 за сессию); sprintf_s в логах заменён на обрезающий AppendF (переполнение роняло игру мимо __try); GetLastError малой карты читается до DeleteFileW; убран мусор в AddItemSearch. Тесты 368/0 FAIL (+21: 4 пробела мутационного теста, AppendF, AvailGate). Ядро подхватилось (загрузка #7), исключений 0. Бэкап, git.
- 2026-12-14 15:16: QuestMarkers 1.13.36: (1) доступный разговор по квесту у того, кто его дал, — фиолетовое «поговорить», а не жёлтое «в процессе» (Джордж, «Останки охотника»); (2) цель «доложить», у которой есть свой разговор квеста, но он закрыт, — серое «потом: поговорить с …», а не фиолетовая цель без диалога (Роланд: VangardBarrierNotFree ждёт освобождения всех городов); (3) щелчок по названию слоя легенды = только этот слой (☑ по-прежнему вкл/выкл), повторный щелчок/ПКМ/баннер — все; (4) цели «убить» с общим именем: найденная мертва → метки на ближайших живых (до 5, не больше оставшихся; олени Хансона 9/11). Тесты 380/0 FAIL. Ядро загружено (#8), в логе: Roland «own talk later», Hanson_Deer «living ones shown», исключений 0. Бэкап, git.
- 2026-12-14 15:18: QuestMarkers 1.13.37: замер Collect по частям (строка «profile» в логе). Сбор в мире 96–155 мс: разбор скриптов всех реплик ~50–70 мс (find talks 29–42 мс — кто выдаёт искомые предметы; give talks 18–35 мс — что игрок может отдать), подготовка/наборы реплик ~27 мс, цели 19 мс, IsAvailable 7800 вызовов = 19–24 мс. Тесты 383/0 FAIL. Бэкап, git.
- 2026-12-14 15:21: QuestMarkers 1.13.38: скрипты реплик читаются один раз за сессию (23049 реплик за 19 мс, заново только при другом списке реплик — загрузка сохранения), поиск «кто выдаёт предмет» через индекс. Сбор при открытии карты 175→108 мс (find talks 42→0, give talks 35→13); счётчики меток те же (52 цели, 24 в процессе). Тесты 392/0 FAIL. Бэкап, git.
- 2026-12-14 QuestMarkers 1.13.39–1.13.42: предмет в инвентаре NPC без выдающего разговора = «украсть или отнять X у NPC» (иконка мешка), с разговором = «получить … (разговор)», закрытый разговор = серое «потом»; разговор, где игрок сам сдаёт предмет, выдачей не считается (камень друида у Рунака); число заданий на метках в мире (как на карте). Бэкап: backup\QuestMarkers.core.1.13.42.dll, Script_QuestMarkers.1.13.42.dll
- 2026-12-14 QuestMarkers 1.13.43: в списке «Ищу предметы» закрытый пока разговор-источник (Герман, «Чистая рудная болванка») теперь серый с песочными часами и подписью «потом: получить у …». Бэкап: backup\QuestMarkers.core.1.13.43.dll, Script_QuestMarkers.1.13.43.dll
- 2026-12-14 QuestMarkers 1.13.44: щелчок по группе меток одного квеста (Роланд + Хавьер) фокусирует квест, а не только приближает (на максимальном приближении — всегда фокус); в лог пишутся условия показанных разговоров квеста в фокусе (диагностика Вогреда). Бэкап: backup\QuestMarkers.core.1.13.44.dll, Script_QuestMarkers.1.13.44.dll
- 2026-12-14 QuestMarkers 1.13.45: в 16:19 (1.13.43) мод выключился после 3 ошибок доступа в отрисовке, место неизвестно; теперь строка исключения в логе называет стадию (collect after <раздел>, world draw, map draw, map input). Бэкап: backup\QuestMarkers.core.1.13.45.dll, Script_QuestMarkers.1.13.45.dll
- 2026-12-14 QuestMarkers 1.13.46: разговор квеста, которому нужны предметы (CondItems), считается недоступным, пока их нет в инвентаре, даже если игра отвечает «доступен» (Вогред, «Редкий трофей»: шкура белого оленя) — вместо фиолетового «поговорить» будет «собрать» + серое «потом: отдать». Бэкап: backup\QuestMarkers.core.1.13.46.dll, Script_QuestMarkers.1.13.46.dll
- 2026-12-14 QuestMarkers 1.13.47: если предмет для разговора нигде не найден, существо из условий разговора (CondSecondaryNPC, без своих разговоров) становится целью «убить X и снять Y» (Вогред: белый олень → шкура). Бэкап: backup\QuestMarkers.core.1.13.47.dll, Script_QuestMarkers.1.13.47.dll
- 2026-12-14 publish: репозиторий gothic3-ferrum-mods обновлён до QuestMarkers 1.13.47 (код, тесты, QM_Later.png, README RU/EN, CHANGELOG, версия в корневом README) + записи AutoLoad про Shift; релиз QuestMarkers-1.13.47 собран (Test-Release 178/0 FAIL); чистая сборка из дерева репозитория прошла и перенесена в backup\cleanbuild-qm.20261214
- 2026-12-14 publish: в релизе v2026.12 архивы QuestMarkers 1.13.20 заменены на 1.13.47 (обычный и manual); скачанный анонимно архив совпадает с локальным по SHA-256, в релизе по-прежнему 20 архивов
- 2026-12-14 publish: правки оформления репозитория gothic3-ferrum-mods (коммит 192447b): в корневых README пометка WIP у QuestMarkers и уточнение про пакет Union+, общий THIRD-PARTY-NOTICES.txt (publish\repo-root, make-github-tree.ps1 больше не копирует его из EscEndDialog), фраза в CHANGELOG QuestMarkers. Новый тег v2026.12.14 → 192447b, релиз (20 архивов) перенесён на него с описанием и таблицей версий; старый тег v2026.12 оставлен. На GitHub: Projects выключены, homepage = releases/latest. Бэкап текстов: backup\repo-texts.20261214
- 2026-12-16 настройка Claude Code (код модов не менялся): создан CLAUDE.md в папке игры и навык .claude\skills\mod-release; заметки памяти сокращены (копия в backup\memory-20261216); в G3-setup заведён локальный git (без backup, build, release, SDK и QuestMarkers\mod). Проверено: ctest QuestMarkersLogic и CompanionGuardLogic прошли.
- 2026-12-16 добавлены навыки .claude\skills\crash и mod-check, раздел «Навыки» в CLAUDE.md (копия прежнего в backup). Код модов не менялся.
- 2026-12-16 исправления по независимой проверке: add_test в DialogHotkeys, QuickSleep, ResistanceHUD, EscEndDialog (ctest: 6 тестов, 0 FAIL; DLL не пересобирались); уточнены CLAUDE.md, навыки mod-release и mod-check, заметка QuestMarkers. Копии: backup\review-fixes-20261216.
- 2026-12-16 добавлены модульные тесты там, где их не было: AutoLoad (31), AutoSteal (32), ItemMapCPFix (13), MemReserve (22) — всего 98 проверок, 0 FAIL; Test-AutoSteal.ps1 и Test-ItemMapCPFix.ps1 тоже 0 FAIL. Логика вынесена в <Мод>Logic.h (поведение не менялось), новые файлы добавлены в build-release.ps1 трёх модов. Версии не менялись, DLL в scripts не устанавливались, в игре не проверялось. Копия прежних исходников: backup\tests-20261216.
- 2026-12-16 QuestMarkers 1.13.48: «Жрецы ужаса» (Кронос, Бакареш) не было в «Можно взять»: реплика-предложение CronosAddQuest (Activator) требует CondPlayerKnows=CronosWorry, а это событие ставит обычная реплика того же NPC в том же разговоре (CronosTellInformation → CronosWorry → предложение). Теперь недоступное предложение показывается, если всё недостающее ставят (SetGameEvent или имя реплики) реплики этого NPC, доступные сейчас или открывающиеся так же (до 4 шагов), и у предложения нет других условий (предметы, репутация, навык, спутник, место) и не задето KnowsNot. Знания игрока читаются из gCPlayerMemory_PS::PlayerKnows. В мире «можно взять» 13 → 20, исключений 0. Тесты 432/0 FAIL. Ядро установлено горячей перезагрузкой; бэкап прежнего ядра: backup\QuestMarkers.core.1.13.47.dll.
- 2026-12-16 QuestMarkers 1.13.49: проверка 7 новых «можно взять» из 1.13.48 по данным игры. Верны: Освальд, Элрик, Нора (Гота: «привет» ставит событие → предложение), Эмет (Ишртар), Свен (3 шага: WhoIsSven → SvenAboutBolts → SvenAboutQuest), Алхасар (ARP, записи в архиве сжаты — проверено только в игре). Ложная: Кан («Уничтожь последнее сопротивление морра») — первая реплика SKALVERAM31009 с условием PoliticalFriend, движок считает её доступной без репутации. Теперь такая невыбранная реплика не открывает цепочку (как для родителей в 1.6.8); в логе перечисляются все реплики цепочки. «Можно взять» 20 → 19, исключений 0. Тесты 436/0 FAIL. Бэкап: backup\QuestMarkers.core.1.13.48.dll.
- 2026-12-16 QuestMarkers 1.13.50: ежедневные циклы показываются серыми с подписью «повторяется: …» и не входят в счётчики слоёв (просьба пользователя: Геберт, дуэль каждый день). Цикл — это замкнутая цепочка перезапусков квестов повторяемыми (Permanent) репликами NPC (RunQuest/OpenQuest), где хотя бы одна реплика имеет условие Overtime. По данным игры под правило попадают только Геберт (Gebert_Report_Arena ↔ Gebert_Arena_04), поставки Бранта и еда для Лореты. Первый вариант правила («квест запускает любая повторяемая реплика») задевал восстания в городах (их заново открывает World_MCP) и реванши стражи и Ван Дорна — отброшен до коммита. Тесты 446/0 FAIL. Бэкап: backup\QuestMarkers.core.1.13.49.dll.
- 2026-12-16 QuestMarkers 1.13.50 проверен по логу при открытой карте: серыми стали только gebert_report_arena и loreta_report_food (Брант сейчас не активен).
- 2026-12-16 QuestMarkers 1.13.51: первый сбор меток в мире после загрузки ядра (горячая перезагрузка после сборки или запуск игры) пишет полный лог, как при открытии карты (chain offer, repeat, target, quests.txt). Теперь проверять изменения можно без открытия карты. Цена: один сбор ~160 мс вместо ~60 мс, один раз после загрузки. Проверено: в 19:27:45 сразу после загрузки 1.13.51 в логе были строки chain offer и repeat. Тесты 447/0 FAIL. Бэкап: backup\QuestMarkers.core.1.13.50.dll.
- 2026-12-17 код-ревью репозитория (код не менялся): проверены коммит 83e77ff (логика AutoLoad, AutoSteal, ItemMapCPFix, MemReserve вынесена в <Мод>Logic.h) и QuestMarkers 1.13.48–1.13.51. Ошибок в логике не найдено; ctest по 12 модам — 1071 проверка, 0 FAIL (тесты не пересобирались). Замечания: DLL этих четырёх модов в build\Release собраны из нового кода 16.12, отличаются от установленных и в игре не проверялись, а версии не подняты — релиз из них вышел бы под старым номером; в AutoSteal порог в FindTimeMultiplierUpdate изменён с 15 на 16 байт (исправлено чтение за концом секции, в журнале сказано «поведение не менялось»); 83e77ff переписал концы строк во всём log.md, .gitattributes нет, 13 файлов со смешанными концами строк; DialogHotkeys печатает только «0 FAIL» без числа проверок; в QuestMarkers метка «повторяется» назначается после переноса записей в зонтичный квест.
- 2026-12-17 по итогам ревью подняты версии модов, переработанных 16.12: AutoLoad 1.1.0 → 1.1.1, AutoSteal 1.0.0 → 1.0.1, ItemMapCPFix 1.0.0 → 1.0.1, MemReserve 1.0.0 → 1.0.1 (Version.h или строка версии в .cpp, записи в CHANGELOG трёх модов; у MemReserve CHANGELOG нет). Пересобраны: 98 модульных проверок, 0 FAIL; Test-ItemMapCPFix.ps1 — 5 проверок, 0 FAIL; Test-AutoSteal.ps1 после установки — 0 FAIL, 0 WARN. Установлены в scripts при закрытой игре (SHA-256: AutoLoad A57374D3…, AutoSteal F1B8ADC9…, ItemMapCPFix 220CFAA7…, MemReserve 8E20D591…); прежние DLL — backup\Script_<Мод>.<старая версия>.dll, прежние исходные файлы — backup\version-bump-20261217. В игре ещё не проверены. Релизные архивы не пересобирались.
- 2026-12-17 19:35–19:38 проверено в игре (запуск 19:34): AutoLoad 1.1.1 загрузил новейшее сохранение (10,7 с); MemReserve 1.0.1 взял запас 96 МБ и перехватил HeapAlloc/VirtualAlloc; ItemMapCPFix 1.0.1 поставил патч, карта U открывается (ItemMapDiag: should work); AutoSteal 1.0.1 ограбил спящих NPC_Blaine (6 из 6) и NPC_Rolet (4 из 10), TimeMultiplier включается обратно после диалогов и кражи, при открытой странице без диалога остаётся выключенным. Все четыре версии работают.
- 2026-12-17 релизные архивы: AutoLoad-1.1.1 (zip 3704FA8F…, manual F52E1F64…), AutoSteal-1.0.1 (zip 756093EE…, manual 954906AF…), ItemMapCPFix-1.0.1 (zip D3E8078C…, manual E64657B0…). Test-Release: 107 + 114 + 93 = 314 проверок, 0 FAIL. DLL в архивах совпадают с установленными и проверенными в игре. MemReserve отдельным архивом не публикуется.
- 2026-12-17 publish: репозиторий gothic3-ferrum-mods — коммит 4636d24 (AutoLoad 1.1.1, AutoSteal 1.0.1, ItemMapCPFix 1.0.1, unreleased/MemReserve: Logic.h и модульные тесты; add_test для DialogHotkeys, EscEndDialog, QuickSleep, ResistanceHUD; версии в корневых README; dev-history). QuestMarkers в репозитории оставлен на 1.13.47, чтобы тег соответствовал архивам. Новый тег v2026.12.17; в релизе заменены 6 архивов (AutoLoad 1.1.0→1.1.1, AutoSteal 1.0.0→1.0.1, ItemMapCPFix 1.0.0→1.0.1), релиз перенесён на v2026.12.17 с заметками publish\release-notes-v2026.12.17.md (скрипт publish\push-20261217.ps1). Проверено: анонимно скачанные 6 архивов совпадают с локальными по SHA-256, latest = v2026.12.17, 20 архивов. Копия клона до изменений: backup\gothic3-ferrum-mods.20261217_pre.
- 2026-12-17 QuestMarkers 1.13.51 к релизу: CHANGELOG дописан (1.13.48–1.13.51; копия прежнего в backup\release-20261217). Тесты 447/0 FAIL, ctest 1/1. Собран Script_QuestMarkers.dll, архивы QuestMarkers-1.13.51.zip (1 041 119 Б, SHA-256 0043C8E6EDD9DD6C59DFEEC940CC63771B3058288381B2157315A2B693FB3C73) и -manual.zip (409 912 Б, 783D6C26FB6509486F004F95964A2BF9FDBAF83B6D2B912F22A53F1FD5A0CD68). Test-Release 178/0 FAIL. В игре 1.13.48–1.13.51 проверены 16.12 (ядро, горячая перезагрузка).
- 2026-12-17 publish: QuestMarkers 1.13.51 выпущен. Клон: коммит 37040dc, тег v2026.12.17.2 (второй релиз за день); в релизе QuestMarkers-1.13.47 заменён на 1.13.51 (zip и -manual), релиз перенесён на v2026.12.17.2 с заметками publish\release-notes-v2026.12.17.2.md (скрипт publish\push-20261217-2.ps1). Проверено: анонимно скачанные архивы совпадают по SHA-256, releases/latest → v2026.12.17.2, 20 архивов. Копия клона до изменений: backup\gothic3-ferrum-mods.20261217_pre2. По ошибке перезаписанная копия backup\release-20261217\repo-root восстановлена из git (1d1ebec~1).
- 2026-12-17 QuestMarkers 1.13.52 (по замечаниям ревью): 1) проверка ежедневных циклов шла по ключу квеста уже после переноса записей подквеста в зонтичный квест, поэтому перенесённая запись из цикла не становилась серой; теперь у записи хранится собственный ключ (strSubQuestKey), проверка — qml::RepeatCycleKey по обоим ключам. 2) Убрана тождественная qml::WorldCollectQuiet: Collect(g_bEverCollected). Тесты 452/0 FAIL, ctest 1/1. Ядро собрано в 19:47:12, бэкап прежнего: backup\QuestMarkers.core.1.13.51.dll. В игре не проверено: игра закрылась в 19:47:11, за секунду до копирования ядра.
- 2026-12-17 19:47:11 закрытие игры (не вылет: нет ge3log, нет записи WER; DXVK «Restoring display mode»). В ту же секунду 5 перехваченных AV (read 00000200, Engine.dll+11F751) в отрисовке Script_ResistanceHUD.dll+02872/+02A24 — ResistanceHUD читает уже разрушенный объект при закрытии; из-за общей цепочки отрисовки QuestMarkers (3 исключения подряд) выключил себя до перезапуска. С изменением 1.13.52 не связано.
- 2026-12-17 пользователь подтвердил: в 19:47 игру закрыл сам. Исключения ResistanceHUD — при штатном выходе; QuestMarkers 1.13.52 проверить в игре при следующем запуске.
- 2026-12-17 20:06 QuestMarkers 1.13.52 проверен в игре: ядро 1.13.52 загружено (load #1), AutoLoad загрузил Autosave_Slot_0001 за 10,75 с; первый сбор в мире записал полный лог: repeat — те же gebert_report_arena и loreta_report_food, счётчики как в 1.13.51 (ready 0, blocked 4, running 5, targets 32, take 13; 61 NPC), exceptions 0. В текущем сохранении нет подквестов цикла под зонтичным квестом, поэтому видимой разницы нет — новое правило покрыто тестами.
- 2026-12-17 publish: QuestMarkers 1.13.52 выпущен. Архивы: QuestMarkers-1.13.52.zip (1 042 085 Б, 2F25FFFAEAD2DD1C4857883C83EB66F56A4EB39CD9F51084B4C29B871E549A57) и -manual.zip (410 148 Б, 4A5AF05997E40C3EE689A972E4A3A34933524DF3166F457C6D96C51722E93C52), тесты 452/0, Test-Release 178/0. Тег v2026.12.17.3, релиз перенесён на него (скрипт publish\push-20261217-3.ps1); анонимная проверка SHA-256 совпала, 20 архивов. Копия клона: backup\gothic3-ferrum-mods.20261217_pre3.
- 2026-12-17 ResistanceHUD 1.1.1: причина исключений при закрытии игры (19:47:11) — eCApplication::GetKeyboard() возвращает указатель [app+594h], при закрытии он нулевой; Draw опрашивал клавишу показа (KeyPressed читает [this+200h] → AV read 00000200 в Engine.dll+11F751) раньше всех проверок. Теперь AppKeyboard() читает указатель через volatile, при нуле Draw выходит («game closing (no keyboard)»); то же в KeyNameOf и ResolveShowKey. Новый тест tests\Test-ResistanceHUD.ps1 (в ctest как ResistanceHudDllCheck) проверяет в собранной DLL, что после каждого вызова GetKeyboard стоит проверка на ноль: установленная 1.1.0 — 4 FAIL из 8, новая — 8/0 FAIL. Логика 255/0 FAIL, ctest 2/2. Не установлено: игра запущена.
- 2026-12-17 20:14 ResistanceHUD 1.1.1 установлен (игра закрыта через меню; SHA-256 DBBCD31F57416C9F91E58C11E084E0A5679C8630FEB328DB1AA3BDFEDCA6E9F2). Перед этим выход в 20:13:58 со старой 1.1.0 снова дал paint exception в ResistanceHUD и выключение QuestMarkers — ошибка воспроизводится при каждом выходе. Копия 1.1.0: backup\Script_ResistanceHUD.1.1.0.dll.
- 2026-12-17 20:18 проверка ResistanceHUD 1.1.1 в игре (запуск и выход через меню): в ResistanceHUD.log при выходе «draw: game closing (no keyboard)» ×2, исключений 0 — исправлено. Но QuestMarkers в 20:18:00 снова 3 исключения и выключение: ItemMapDiag показал ту же причину в ядре QuestMarkers (Engine.dll+11F751 KeyPressed, кадры QuestMarkers.core.loaded.dll+23DDB/+240A2).
- 2026-12-17 QuestMarkers 1.13.53: AppKeyboard() с проверкой на ноль в KeyCode, KeyDown, ScanDown. Тест mod\tests\Test-KeyboardNullCheck.ps1 (ctest QuestMarkersKeyboardNullCheck, на Script_QuestMarkers.dll): 1.13.52 — 11 FAIL из 15, 1.13.53 — 20/0 FAIL (16 вызовов GetKeyboard). Логика 452/0, ctest 2/2. Ядро установлено (игра закрыта), бэкап backup\QuestMarkers.core.1.13.52.dll; коммит 7b33ce0. DialogHotkeys и EscEndDialog тоже вызывают GetKeyboard, но из обработки кадра движка и внутри __try; ошибок при выходе в их логах нет — не менялись.
- 2026-12-17 20:21 проверка в игре (запуск и выход через меню): ResistanceHUD 1.1.1 «game closing (no keyboard)» ×2, QuestMarkers 1.13.53 (ядро загружено, сбор exceptions 0), при выходе исключений нет ни в ResistanceHUD, ни в QuestMarkers, ни в ItemMapDiag — исправлено.
- 2026-12-17 publish: ResistanceHUD 1.1.1 и QuestMarkers 1.13.53 выпущены. Архивы: ResistanceHUD-1.1.1.zip (485 375 Б, C4AC3914EEB53DCA4BD2CC63D582294E97AD40AF392E691C5A3EAC9CCA30C8E0), -manual (205 638 Б, 5715CC5D80A6F2D8C56B2CFF65526066BF5AE5E13AD02C57D0B3A0A97B46178F), Test-Release 113/0; QuestMarkers-1.13.53.zip (1 043 328 Б, 3756235DCC8F535532457D23318DEB31A6BD591B24651DB59B6D2B946D9E4331), -manual (410 332 Б, D0BA1D11DF1C2A58D1ABF3B86FC336A21F862B95A642C3984DD0167F6795DDDF), Test-Release 178/0. Клон 9189efb, тег v2026.12.17.4, релиз перенесён (скрипт publish\push-20261217-4.ps1); анонимная проверка SHA-256 всех 4 совпала, latest → v2026.12.17.4, 20 архивов. Копия клона: backup\gothic3-ferrum-mods.20261217_pre4.
- 2026-12-17 CLAUDE.md: в порядок сборки QuestMarkers добавлен шаг --target Script_QuestMarkers перед ctest (её проверяет QuestMarkersKeyboardNullCheck). Копия: backup\release-20261217\CLAUDE.md.bak.

- 17.12.2026: code review коммитов ResistanceHUD 1.1.1 (1f0294b) и QuestMarkers 1.13.53 (7b33ce0). Новых багов в изменениях нет. Найдено: в QuestMarkers HandleInput GetMouse без проверки на null (было и раньше); ResolveKeys/ResolveShowKey без клавиатуры пишут ложное «не имя клавиши» и подменяют клавишу; в тестах DLL узкие regex (cmp с памятью, ret в конце строки), не проверяется core-DLL, счёт IAT только по ?-именам. Код не менялся.
- 17.12.2026: исправлены находки ревью. QuestMarkers 1.13.54 (git 3b8f1dd): проверка GetMouse на null в HandleInput; ResolveKeys без клавиатуры не подменяет Hotkey на J, а повторяет попытку из Frame; core проверяется тестом DLL до копирования в игру. ResistanceHUD 1.1.2: то же для ResolveShowKey (повтор из Draw). Тест DLL у обоих: cmp с памятью, jcc через 1–2 инструкции, остановка на ret/jmp/int 3, счёт IAT по всем импортам, FAIL при DLL старше исходника. Тесты: ResistanceHUD 255 модульных + 9 DLL, 0 FAIL; QuestMarkers 452 модульных + 21 DLL (релиз и core), 0 FAIL. Контрольная проверка: на DLL 1.1.0 тест даёт 4 FAIL. Установлено: scripts\Script_ResistanceHUD.dll 1.1.2, core QuestMarkers 1.13.54. Копии — backup\review-fix-2026-12-17. Релиз не делался.
- 17.12.2026 20:34: в игре загружены core QuestMarkers 1.13.54 и ResistanceHUD 1.1.2; клавиши подключились сразу (J=36, Space=57, LEFT ALT=56), исключений нет. Ждём проверку выхода через меню.
- 17.12.2026 20:35: проверено в игре. Карта открыта на J и закрыта по Esc, затем выход через меню. В QuestMarkers.log и ResistanceHUD.log нет «paint: exception»; ResistanceHUD при закрытии дважды записал «game closing (no keyboard)», как и задумано. Нового ge3log нет (последний ge3log50 от 16.12). QuestMarkers 1.13.54 и ResistanceHUD 1.1.2 проверены.
- 17.12.2026: релизные архивы QuestMarkers 1.13.54 (1 044 262 / 410 362 Б) и ResistanceHUD 1.1.2 (486 165 / 205 743 Б); Test-Release 178 и 113 проверок, 0 FAIL. Версии в корневых README обновлены.
- 17.12.2026: выпущен релиз v2026.12.17.5 (QuestMarkers 1.13.54, ResistanceHUD 1.1.2). Коммит клона 9f90311, тег v2026.12.17.5, релиз перенесён на него (latest), 20 архивов; SHA-256 четырёх новых архивов совпали с локальными (анонимный API GitHub). Копия клона до обновления — backup\clone-before-v2026.12.17.5. Скрипт publish\push-20261217-5.ps1.
- 17.12.2026: сверка состояния. git G3-setup и QuestMarkers\mod чистые. Установленные DLL совпадают со сборками (SHA-256), кроме намеренных: QuestMarkers — в игре dev-загрузчик и ядро 1.13.54 (совпадает с build\dev); ItemMapDiag — оставлена 1.2 (1.3 в backup). ctest 12 модов, 16 тестов, 0 FAIL; Test-*.ps1 7 скриптов, 0 FAIL (2 WARN — известные общие хуки с DialogHotkeys).

## 2026-12-19 — ревью всех модов и публичного репозитория (после прохождения)

- Код, документы и установленные файлы не менялись. Игра не запущена.
- Сборка всех 15 модов: 0 ошибок (QuestMarkers — только `QuestMarkersLogicTest` и `Script_QuestMarkers`, core не собирался). ctest: 0 FAIL у всех модов с тестами (AutoLoad 31, AutoSteal 32, CompanionGuard 25, EscEndDialog 3 теста, ItemMapCPFix 13, MemReserve 22, QuestMarkersDiag 67, QuickSleep 62, ResistanceHUD 255 + 9, StaleEntityGuard 49, QuestMarkers 452 + 21, DialogHotkeys 0 FAIL). Test-*.ps1: 6 скриптов, 0 FAIL, 2 WARN (DialogHotkeys нет в списке своих модов у Test-EscEndDialog и Test-QuickSleep). Test-Release: 2577 проверок, 0 FAIL.
- DialogHotkeys, EscEndDialog, QuickSleep и StaleEntityGuard при сборке перелинковались: от установленных DLL отличаются только 15–16 байт заголовка (метка времени и отладочный GUID). Остальные установленные DLL совпадают со сборкой побайтно. QuestMarkers в игре — dev-загрузчик и core 1.13.54, оба совпадают с `build\dev`. ItemMapDiag в игре 1.2, исходник 1.3 (намеренно).
- Мутационная проверка (копии в `backup\mutation-20261219`, скрипт в scratchpad): 23 ручные поломки в 10 модах, тесты поймали 20. Выжили S3 (StaleEntityGuard JudgeVisual FFFFFFFF — равнозначна: вызывающий код уже даёт bRead=false), I1 и I2 (ItemMapCPFix `IsReturnAddress`: варианты call и «не образ» не проверяются). QuestMarkers `tests\mutation.py`: 209 мутантов, 183 убиты, 26 выжили (в основном границы `<`/`<=` и равнозначные).
- Публичный репозиторий: клон совпадает с origin/main (9f90311), тег v2026.12.17.5 указывает на него, все 20 архивов релиза совпадают с локальными по SHA-256. Личных путей и почты в файлах и авторах коммитов нет. Исходники в репозитории совпадают с G3-setup, кроме путей к SDK в CMakeLists (`../../`, ожидаемо). Версии в README, CHANGELOG, Version.h и заметках памяти совпадают; ключи ini пакетов совпадают с кодом.
- Замечания (все низкой важности): CompanionGuard `LogPartyMemberOnce` после 32 имён пишет новых участников каждую секунду; StaleEntityGuard Guard5 читает `[edi]` без защиты; ItemMapDiag 1.3 ставит переход по тому же адресу GUI+52E6C, что и ItemMapCPFix, а комментарий в начале файла говорит «no hooks, no patches»; AutoSteal Debug: F11 срабатывает и вне окна игры; `publish\CHECKLIST_RU.md` устарел; в `release\` лежат распакованные папки старых версий.

## 2026-12-19 — исправление находок ревью

- Копии всех изменяемых файлов (24 + 2) — `backup\review-fix-2026-12-19\` с исходными путями.
- CompanionGuard 1.2.1: таблица имён участников отряда вынесена в `CompanionGuardLogic.h` (`SSeenNames`, `NoteSeen`). После 32 имён одна строка «new members are no longer logged», дальше тишина (1.2.0 писал каждого нового раз в секунду). Тесты 33/0 FAIL (было 25).
- StaleEntityGuard 1.4.1: Guard5 вынесен в `StaleEntityGuardProxyStub.h`. Указатель ниже 64 КБ (`cmp edi, 10000h / jb slow`) уходит в защищённую проверку CheckProxyEntity (ReadVtable под __try) и не читается в заглушке. Тест запускает сам Guard5 на поддельных сущностях: быстрый путь Engine/Game, медленный путь, NULL, разрешение по GUID, малые указатели. Тесты 58/0 FAIL (было 49). `build-release.ps1` и CMakeLists знают новый заголовок.
- AutoSteal 1.0.2: F11 (только Debug=true) срабатывает, лишь когда на переднем плане окно процесса игры (`HotkeyForUs`, `WindowProcessId` в `AutoStealLogic.h`). Тесты 39/0 FAIL (было 32).
- ItemMapCPFix (только тест, DLL не менялась): `IsReturnAddress` проверяется на всех четырёх видах call (байты в коде теста) и на исполняемой памяти вне образа (VirtualAlloc). Тесты 21/0 FAIL (было 13).
- QuestMarkers (только тест, git QuestMarkers\mod 57a9adc): TypeShown для последней строки и типов вне таблицы, Nearest ровно при max и при отрицательном max. Тесты 456/0 FAIL. Core не собирался.
- Test-EscEndDialog.ps1 и Test-QuickSleep.ps1: DialogHotkeys в списке своих модов — 0 FAIL, 0 WARN.
- ItemMapDiag: шапка исходника описывает переход 1.3 на GUI+52E6C. `publish\repo-root\diagnostics\README.md`: предупреждение не ставить вместе с ItemMapCPFix (RU и EN).
- `publish\CHECKLIST_RU.md` переписан под текущее состояние (репозиторий, релиз v2026.12.17.5, версии, порядок выпуска). Старые версии из `release\` (31 папка и архив, в том числе Script_AutoSteal.dll от 05.12) перенесены в `backup\cleanup-20261219\<Мод>\release\`. В каждой папке release осталась только последняя версия.
- Полная сборка 15 модов: 0 ошибок и 0 предупреждений. ctest 12 модов, 0 FAIL: AutoLoad 31, AutoSteal 39, CompanionGuard 33, DialogHotkeys 21, EscEndDialog 47 (3 теста), ItemMapCPFix 21, MemReserve 22, QuestMarkersDiag 67, QuickSleep 62, ResistanceHUD 255 + 9, StaleEntityGuard 58, QuestMarkers 456 + 21. Test-*.ps1: 6 скриптов, 0 FAIL, 0 WARN.
- Мутации: новые S4, S5, S7 (Guard5), C5, C6 (NoteSeen), I1–I5 (IsReturnAddress), A3, A4 (F11) пойманы. S6 (Guard5 без `xor eax, eax` перед выходом NULL) выжил и равнозначен: туда попадают только при eax = 0.
- Установлено (игра закрыта): scripts\Script_CompanionGuard.dll 1.2.1, Script_StaleEntityGuard.dll 1.4.1, Script_AutoSteal.dll 1.0.2. Копии прежних: backup\Script_CompanionGuard.1.2.0.installed-20261219.dll, backup\Script_StaleEntityGuard.1.4.0.installed-20261219.dll, backup\Script_AutoSteal.1.0.1.dll. В игре не проверено, релиз не делался.
- QuestMarkers tests\mutation.py после новых тестов: 209 мутантов, 184 пойманы, 25 выжили (было 183/26). TypeShown на границе теперь ловится. Nearest `>` → `>=` выживает и равнозначен: resize до того же размера.
- 2026-12-19 15:32–15:34 проверка в игре (игра запущена, сохранение загрузил AutoLoad). StaleEntityGuard 1.4.1: все пять защит установлены, в том числе `proxy guard: eCEntityProxy::GetEntity (Engine.dll+05370) now returns NULL`. Срабатываний нет, вылетов нет (последний ge3log50 от 16.12). CompanionGuard 1.2.1: NewBalance пропатчен, четыре перехвата бессмертия на месте. В логе семь спутников по одной строке `party: member` (Gorn, Lee, Olivier, Thorus, Thorald, Jorn, Mort; Lee — тип Party, остальные — Slave), все protected. Jorn в бою упал до HP 0, был оглушён (ZS_Unconscious) и встал с HP 30. AutoSteal 1.0.2: QuickLoot и TimeMultiplier перехвачены, спящий NPC_Marsden ограблен на 7,1 м. Debug=0, поэтому F11 не проверялась. QuestMarkers core 1.13.54: exceptions 0. ItemMapDiag 1.2: исключений нет, карта U открывается.
- 2026-12-19 publish: CompanionGuard 1.2.1, StaleEntityGuard 1.4.1, AutoSteal 1.0.2 выпущены. Архивы:
  - CompanionGuard-1.2.1.zip: 484 998 Б, A6670B848E4AA047FE8E04BB52D5A7CEDBFFFBE1A6593F299235E75566132706. -manual.zip: 208 070 Б, 73429FDD38DF211C90295EE2C7C04823DDB60C646930992F0AB9FEBA1E6E68E9.
  - StaleEntityGuard-1.4.1.zip: 226 550 Б, 6CA9C5CFA34713499B6D7C2D94DC118A137C0E378522C0C789CC87496585A120. -manual.zip: 78 598 Б, 6E24B5243FB8D098460A97121103C5E71045486EA77ABEA13F77570DFCABF202.
  - AutoSteal-1.0.2.zip: 498 543 Б, 3B985268B91E4C3D76B3107912C1B62AE62A32F1EFB2DE0FBDF4CD9D6505FD35. -manual.zip: 200 390 Б, 77D824067697869F90FA10B627B6A58C1AF433436A36B321EBF6BD0CCFD0BC5A.
  - Test-Release: 109 + 92 + 114 проверок, 0 FAIL. DLL в архивах побайтно равны установленным.
- 2026-12-19 publish, продолжение. Клон: коммит 8b3ca75 (27 файлов), тег v2026.12.19, релиз перенесён на него (latest), скрипт publish\push-20261219.ps1, заметки release-notes-v2026.12.19.md. Проверка через анонимный API (поле digest): 20 архивов, SHA-256 всех совпали с локальными. Копия клона до обновления — backup\clone-before-v2026.12.19. Версии в корневых README и в CHECKLIST_RU.md обновлены. Заменённые версии (CompanionGuard 1.2.0, StaleEntityGuard 1.4.0, AutoSteal 1.0.1) перенесены в backup\cleanup-20261219\<Мод>\release\.
- 2026-12-19 QuestMarkers: пометка WIP убрана (пользователь согласился: игра пройдена, развивать мод не планируется). Вместо неё строка «Ограничения / Limits»: метки вычисляются по данным квестов игры, в необычных квестах возможны неточности. Изменены README EN/RU, starter-readme EN/RU/DE/PL/UK, CHANGELOG, корневые README, навык mod-release. Из EN README убрано «An English interface is planned». Копии — backup\wip-removal-20261219. DLL та же (1.13.54, побайтно равна опубликованной).
  - QuestMarkers-1.13.54.zip пересобран: 1 045 003 Б, 1D68AAA551DDCDA8EB820AA681E3C82D7B0724C1EB71C00C22ED4A6DBEDE2433. Test-Release 178 проверок, 0 FAIL. -manual.zip побайтно равен старому, на GitHub не заменялся. В Union+ ini ActualVersion стала 20261219 (дата сборки).
  - Клон: коммит e85ff26 (11 файлов), тег v2026.12.19.2, релиз перенесён на него (latest), скрипт publish\push-20261219-2.ps1. Проверка через анонимный API: 20 архивов, SHA-256 всех совпали; в README на теге нет WIP.

## 2026-12-19 — перенос рабочей папки
- Игра пройдена, пользователь собирается удалить эту установку и проверить установку через Union+.
- Скопировано <игра>\G3-setup -> C:\Software\Claude Code\Gothic 3\G3-setup (robocopy, 89404 файла, ~8,6 ГБ; расхождение +2741 файл — junction gothic3sdk в publish\buildtest-20261214\EscEndDialog, скопирован как обычная папка). Оригинал не удалён.
- Рядом положены: CLAUDE.md, .claude\skills, game-snapshot-20261219 (список и SHA256 скриптов, Ini, UserOptions.ini), память Claude скопирована в проект C--Software-Claude-Code-Gothic-3.
- Известная проблема: в CMakeLists и тестах путь к игре задан как ../../.. от папки мода. В новом месте это не папка игры. Сборка из старых build-папок (CMakeCache с абсолютными путями) не заработает, нужна перенастройка.

### 2026-12-19: сборка в новом месте
- Правка CMakeLists (AutoLoad, AutoSteal, ItemMapCPFix, StaleEntityGuard, EscEndDialog): каталог игры теперь задаётся -DG3_GAME_DIR или переменной среды G3_GAME_DIR; без него тесты проверяют только логику. Старые build-папки отложены как build.stale-20261219 (у EscEndDialog: CMakeCache.stale и _deps\_stale-20261219).
- Все пять Script_*.dll собрались. Тестовые exe не создаются: LNK1104, файл не удаётся открыть (Bitdefender, исключение пользователя пока не помогло). Проверок выполнено 0, FAIL по существу нет, но и PASS нет. Не коммитил.
- Повторная проверка 2026-12-19: тестовые exe по-прежнему не создаются. Проба: произвольные exe в той же папке создаются, а файл с точным именем тестового exe (например StaleEntityGuardLogicTest.exe) получает «Access denied», хотя его нет на диске. Похоже на блокировку по имени/пути у Bitdefender (карантин). Проверок выполнено 0.
- После перезагрузки блокировка Bitdefender снята. Пять модов (AutoLoad, AutoSteal, ItemMapCPFix, StaleEntityGuard, EscEndDialog) собраны в C:\Software\Claude Code\Gothic 3, ctest: 7 тестов, 0 FAIL, с G3_GAME_DIR на старую установку (реальные Game.dll, GUI.dll, scripts). Test-AutoSteal, Test-EscEndDialog: 0 FAIL, Test-ItemMapCPFix: 5 проверок, 0 FAIL. Остальные моды в новом месте ещё не перенастроены.
- Остальные 11 сборок перенастроены в новом месте и собраны параллельно (4 мода одновременно, --parallel 16, CL_MPCount=16) за 256 с, против десятков минут последовательно. Все build=0. ctest: CompanionGuard 1, DialogHotkeys 1, MemReserve 1, QuestMarkersDiag 1, QuickSleep 1, ResistanceHUD 2, QuestMarkers 2 (собраны LogicTest и Script_QuestMarkers, QuestMarkersCore не трогали) — 0 FAIL. Без тестов (так и задумано): KnightFactionFix, LagoSlavesFix, ItemMapDiag, DialogHotkeys\diag.
- QuestMarkers\mod\CMakeLists.txt: G3_GAME_DIR берётся из переменной среды, по умолчанию пусто (горячая перезагрузка в игру выключена).
- Перенос закончен. Старые build с путями прежней установки (15 папок build.stale-20261219, EscEndDialog\_stale, CMakeCache.stale) перенесены в backup\cleanup-20261219 (2,9 ГБ, 20376 файлов). Сверка со старой G3-setup в папке игры: всё есть в новой копии, git чист. Старую папку можно удалять вместе с игрой.

## 2026-12-19 AlwaysSteal 1.0.0 (мини-мод карманной кражи 100%)
- Мод был безымянным: правка одного байта в `scripts\Script_Game.dll` (28.11, чат «Gothic 3 theft success rate»), в рабочую папку не попадал. Теперь оформлен: `AlwaysSteal\AlwaysSteal.ps1` (Status / Apply / Revert).
- Суть: после сравнения rand(0..99) с 85 + Воровство/2 − min(уровень NPC, 50) переход `jle` (7E) заменяется на `jmp` (EB), смещение 0x3DF38. Поиск по сигнатуре `3B C6 8B 35 ?? ?? ?? ?? 7E 52` (ровно 1 совпадение), иначе отказ; перед правкой копия DLL в `backup`; при запущенном Gothic3.exe не работает.
- Установленная `<игра>\scripts\Script_Game.dll` (SHA-256 D300AE94…) уже содержит патч (байт 0xEB). Файлы игры не менялись.
- Тесты `AlwaysSteal\tests\Test-AlwaysSteal.ps1` (на копии DLL): 7 проверок, 0 FAIL.
- 2026-12-19 AlwaysSteal 1.0.0 как DLL-мод (`AlwaysSteal\`, плоский, образец StaleEntityGuard): `Script_AlwaysSteal.dll` правит в памяти тот же байт (jle→jmp) в загруженном Script_Game.dll, поиск по сигнатуре в секциях кода, ровно 1 совпадение. Тесты: AlwaysStealLogicTest 21 проверка, 0 FAIL (включая реальную Script_Game.dll игры), Test-AlwaysSteal.ps1 0 FAIL, Test-AlwaysStealPatchTool.ps1 7/0 FAIL. Релиз: `AlwaysSteal\release\AlwaysSteal-1.0.0(.zip, -manual.zip)`, Test-Release 94 проверки, 0 FAIL.
- Установлено в игру: `scripts\Script_AlwaysSteal.dll` (SHA-256 28B6BD16…, новый файл). Файловый патч Script_Game.dll снят (Revert, копия в backup\Script_Game.dll.*.bak), чтобы работал мод. Откат: AlwaysSteal.ps1 -Mode Apply и убрать DLL в backup. В игре не проверено: в AlwaysSteal.log должна быть строка «jle -> jmp ... always succeeds».
- 2026-12-19 AlwaysSteal 1.0.0 опубликован: коммит e9ea9ef, тег v2026.12.19.3, релиз перенесён на него, 22 архива; скрипт publish\push-20261219-3.ps1. Скачивание архива сверено по SHA-256.
- 2026-12-19 AlwaysSteal 1.0.1 (черновик): в игре 1.0.0 писал «Script_Game.dll not found - nothing changed»: мод грузится раньше Script_Game.dll (алфавит), LoadLibrary по имени не находит файл в scripts\. Теперь фоновый поток ждёт загрузки Script_Game.dll (до 10 мин) и правит байт. Установлено в игру, 1.0.0 -> backup\Script_AlwaysSteal.1.0.0.dll. Тесты 21/0 FAIL, Test-AlwaysSteal 0 FAIL. Релиз 1.0.0 на GitHub с этой ошибкой (в игре не работает) - выпустить 1.0.1 после проверки по логу.
- 2026-12-19 AlwaysSteal 1.0.1 проверен в игре: AlwaysSteal.log «Script_Game.dll at 3B890000: jle -> jmp at +3DF38 - pickpocketing now always succeeds». Релиз 1.0.1 собран (Test-Release 94/0 FAIL, DLL = установленная 0FC97DAA), дерево и publish\push-20261219-4.ps1 готовы; публикация (тег v2026.12.19.4, замена архивов 1.0.0 в релизе) ждёт запуска.
- 2026-12-19 AlwaysSteal 1.0.1 опубликован: коммит 2ecdb2f, тег v2026.12.19.4, релиз перенесён на него, 22 архива, архивы 1.0.0 заменены; хеш скачанного архива сверен.

## 2026-12-19 — проверка установки через Union+ (UnionStarter) после переустановки игры
- Игра переустановлена в `<игра>` (Union+ 1.8.2). Наших модов в `scripts\` нет. `Script_Game.dll` оригинальный (байт 0x3DF38 = 7E, AlwaysSteal сработает). Переменная G3_GAME_DIR не задана.
- US.ini по сравнению со снимком: нет QP Mini Quests, Better Sound Effects, Two Handed Power Jump Attack; добавлены CM Letters, Achievements; AutoQuickSavesNumber 3 -> 2. `Script_LearningThresholdTweaks.dll` был в старой `scripts\`, в новой его нет (в US.ini и раньше был записан только Ini).
- Из 11 релизных архивов (без -manual) содержимое `Union+\` разложено в лаунчер: `Mods\Script_<Мод>` (11 папок) и `Scripts\<Мод>.ini` (8 вкладок настроек). 148 файлов, сверка с SHA256SUMS.txt архивов: 148 проверок, 0 FAIL. Ничего не перезаписано. Скрипт: scratchpad `Stage-UnionPlus.ps1`.
- Ошибка по ходу: скрипт сначала положил `Script_<Мод>` в корень `Union+ v1.8.2\`, потому что в архиве `Union+\Script_X` лежит рядом с `Union+\Scripts`, а не в `Mods`. Папки перенесены в `Mods\`. Вывод: папку `Union+\` из архива нельзя просто слить с папкой лаунчера; README описывает это верно (два шага).
- Ваши прежние настройки (снимок) отличаются от архивных: QuestMarkers (ShowRunning=true, ShowTake=true, GroupByPlace=false), ResistanceHUD (ShowMode=hold, Language=ru). Остальные 6 ini совпадают.
- В старой игре были ещё MemReserve, ItemMapDiag, QuestMarkersDiag: пакетов для Union+ у них нет.
- Дальше: пользователь отмечает моды в UnionStarter и устанавливает; потом сверка `scripts\`, `Ini\`, US.ini и логов модов.- Итог: пользователь отметил 11 модов в UnionStarter и установил. Лаунчер скопировал в игру все 41 файл из `ScriptFiles\` (хеши совпали), в US.ini записаны все 11 имён и их файлы. Единственное отличие — `Ini\ResistanceHUD.ini` (Language=ru): пользователь сам переключил язык через F10.
- Игра запущена в 17:40:51 (новая игра), закрыта штатно в 17:42:26. Логи всех 11 модов: версии верные, `install: ok`, исключений 0. AlwaysSteal: jle -> jmp в Script_Game.dll; AutoSteal: QuickLoot и TimeMultiplier подхвачены; CompanionGuard: патч NewBalance и 4 хука; EscEndDialog: Game.dll CP 1.75.14 опознан; ItemMapCPFix: GUI.dll пропатчен; StaleEntityGuard: 5 защит; ResistanceHUD: рисует над целью (Диего, орки); QuestMarkers: 23169 реплик, 17 активных заданий, exceptions 0; DialogHotkeys: первый кадр диалога. ge3log нет, событий вылета Gothic3.exe в журнале Windows нет.
- Установка через Union+ (UnionStarter) проверена: работает. Тексты релизов ещё говорят «через Union+ не проверялось».
- UserOptions.ini после переустановки сброшен (громкость, графика, своя раскладка Controls=Custom); прежний лежит в game-snapshot-20261219.

### 2026-12-19: прежние настройки возвращены из снимка
- По просьбе пользователя, при закрытой игре. Текущие файлы сохранены в `backup\restore-settings-20261219\` (11 файлов, хеши сверены). Скрипт: scratchpad `Restore-Settings.ps1`.
- Целиком из `game-snapshot-20261219` (DLL этих модов те же, новых ключей в нынешних файлах нет): `Documents\gothic3\UserOptions.ini` (громкость, яркость, графика, мышь 0.125, своя раскладка), `Ini\ge3.INI`, `dialogueskipper.ini`, `eCDELocator.ini`, `G3Fixes.ini`, `newbalance.ini` (вместе с ключами MissileAttackArmorPen и Vulnerability*), `QuickLoot.ini` (QuickLootSteal=true и др.), `StatBarValues.ini`, `timemultiplier.ini` (x4, клавиша F).
- **ge3.ini важен**: в новой установке снова стояли повышенные дальности (fFarClippingPlane 17000, растительность 17000, Entity.ROI 5000, LoD UltraHigh), а 2026-12-07 их сняли из-за вылетов по нехватке памяти. Теперь снова значения CP 1.75 + LoD High; также TestMode=true и FpS.Max=165, как было.
- Только значения: QuestMarkers (ShowRunning=true, ShowTake=true, GroupByPlace=false), ResistanceHUD (ShowMode=hold; Language=ru пользователь поставил сам через F10). Проверка: изменились только эти строки, без BOM, LF как было.
- Не тронуто: `QuickSaveBackuper.ini` (LastSaveNumber — состояние, не настройка); `LearningThresholdTweaks.ini`: DLL мода сейчас не установлена (раньше стояла та же, что в лаунчере, B06D98C3…), включается в лаунчере как «Learning Threshold Tweaks»; лаунчер при установке положит свой ini, прежние пороги (STR/HP/MP/SP/ALC/THF/SMT = 0, DEX/INT = 250) нужно будет вернуть после.
- Повторная сверка со снимком: отличаются только эти два файла. Не возвращены: число автосохранений в лаунчере (было 3, сейчас 2) и MemReserve (не установлен).

### 2026-12-19: MemReserve 1.0.1 установлен вручную
- Пакета для Union+ у мода нет. Тесты MemReserve_LogicTest: 22 проверки, 0 FAIL.
- Сборка в новом месте (`MemReserve\build\Release`) отличается от прежней установленной на 90 байт: отладочный GUID, метка времени и 49 инструкций, где адрес глобальной переменной сдвинут на −8/+4 (компоновщик иначе разложил .data, она на 4 байта больше). Сами инструкции совпадают все (32208 строк dumpbin /disasm). Исходники с коммита 33650f7 не менялись, компилятор и флаги те же.
- Установлена прежняя DLL, проверенная в игре 2026-12-17: `backup\cleanup-20261219\MemReserve\build.stale-20261219\Release\Script_MemReserve.dll` -> `scripts\Script_MemReserve.dll`, SHA-256 8E20D591… = снимок. Новый файл, ничего не перезаписано; Ini у мода нет. Лаунчер этим файлом не управляет (его нет в US.ini).
- Откат: перенести `scripts\Script_MemReserve.dll` в backup. Проверка: при следующем запуске в `MemReserve.log` строка «Script_MemReserve 1.0.1 - keeps … MB».
- Запуск игры 17:52:36 (после возврата настроек и MemReserve): MemReserve.log «keeps 96 MB», при старте свободно 3106 МБ (крупнейший блок 1685 МБ), резерв 96 МБ взят, HeapAlloc/VirtualAlloc в SharedBase перехвачены. Остальные 11 модов: install ok, QuestMarkers exceptions 0.
- Настройки подхвачены: ResistanceHUD ShowMode=hold Language=ru; QuestMarkers Show=11111 (было 11010); AutoSteal видит QuickLootSteal on (из возвращённого QuickLoot.ini); UserOptions.ini после старта совпадает со снимком (игра его не сбросила).
- Сохранений нет ни в игре, ни в рабочей папке: старые ушли вместе с прежней установкой (игра пройдена, начата новая).

## 2026-12-19 — тексты релизов: установка через Union+ проверена; новая раскладка Union+\Mods
- Оговорка «установка через Union+ (UnionStarter) не проверялась, автор ставил вручную» заменена во всех текстах 11 модов: README.md/README_RU.md, starter-readme EN/RU/DE/PL/UK (→ Readme*.rtf, ModInfo*.rtf), корневые README в `publish\repo-root`. Новая строка: установка через Union+ 1.8.2 (UnionStarter) проверена автором 19 декабря 2026 года на сборке Zliden Mod Pack. «Без гарантий» и «Без поддержки» остались. В `CHECKLIST_RU.md` убран пункт «UnionStarter не проверялся».
- По решению пользователя новая раскладка архива: `Union+\Mods\Script_<Мод>` + `Union+\Scripts\<Мод>.ini`. Папка `Union+\` теперь повторяет папку лаунчера: её содержимое копируется в `Union+ v1.8.2\` за один раз. Изменены `publish\repo-root\tools\Build-ModRelease.ps1`, `build-release.ps1` четырёх старых модов, `EscEndDialog\tests\Test-EscEndDialog.ps1` и `tests\README.md`, шаги установки в 22 README (два шага → один), корневые README, тексты Nexus в `publish\texts`. `publish\union-plus\ПРЕДЛОЖЕНИЕ_Union+.md` не трогал: там названы старые архивы со старой раскладкой.
- Test-Release: проверки «Union+ не проверялся» заменены на новую формулировку, добавлены проверки, что старой фразы нет; новые проверки раскладки (в `Union+` только `Mods`/`Scripts`, в `Mods` только `Script_<Мод>`, README указывает `Mods\Script_<Мод>`). Отсутствующая папка пакета теперь даёт FAIL, а не исключение. На старом архиве StaleEntityGuard новые проверки дают 20 FAIL, как и должны.
- Архивы 11 модов пересобраны с ОПУБЛИКОВАННЫМИ DLL: собранные после переноса папки DLL отличаются (другие пути __FILE__ в SDK), кроме AlwaysSteal. На время упаковки релизная DLL клалась в `build\Release`, потом собранная возвращалась (хеши сверены; копии в `backup\union-tested-20261219\build-dll`). Скрипт: scratchpad `Rebuild-Releases.ps1`, 0 FAIL.
- `-manual.zip` по содержимому не изменились; у EscEndDialog, QuickSleep, DialogHotkeys, AutoSteal (zip не побайтово детерминирован) возвращены опубликованные, пересобранные лежат в `backup\*-manual.zip.rebuilt-20261219`. Все 11 manual-архивов совпадают по SHA-256 с релизом v2026.12.19.4; заменить нужно только 11 основных архивов.
- Test-Release: 1339 проверок, 0 FAIL. Test-EscEndDialog.ps1 с -ReleaseDir: 0 FAIL, 0 WARN. Прежние релизные папки и архивы перенесены скриптами сборки в `backup\<Мод>-<версия>*.20261219_1754*`, исходные тексты — в `backup\union-tested-20261219\`.
- 17:56 AutoLoad проверен пользователем: нашёл новейшее сохранение 'QuickSave' в Documents\gothic3 и загрузил его на 30-м кадре меню, LoadGame -> ok за 20,1 с. MemReserve при загрузке резерв не тратил (новых строк нет).

## 2026-12-19 — описания модов в лаунчере переписаны в стиле Union+
- По образцу «Улучшенный КвикЛут»: короткое название по-русски, один абзац (что делает, требования, где настройки), строка «Автор:  {{AUTHOR}}». Убраны длинные оговорки (GPL, «проверено только в своей игре», Union+ 1.8.2): они остаются в README.md / README_RU.md.
- Переписаны `package\starter-readme\{RU,EN,DE,UK,PL}.txt` у 11 модов (55 файлов). Старые тексты: `backup\starter-readme-20261219\<Мод>\`.
- `publish\repo-root\tools\Test-Release.ps1`: убраны две проверки, что ReadmeEN.rtf лаунчера содержит фразу про Union+ (теперь её там нет).
- Архивы и репозиторий не пересобирались: в лаунчере новые тексты появятся после выпуска новой версии.

### 2026-12-19: проверка совместимости с новым модпаком (<игра>)
- Только чтение, ничего не менялось. Сверка `scripts\` со снимком: 41 DLL, все наши моды те же (хеши), новые AlwaysSteal 1.0.1 и RefreshGeneratedTrade. Отличаются Script_Game.dll (теперь оригинал, байт 0x3DF38 = 7E; файловый патч снят, работает AlwaysSteal), Script_NewBalance.dll (628224 Б, сборка Y_01_NewBalance от 21.03.2026 вместо 711168 Б Y_05_TotalRebalance от 23.09.2026), Script_NewMagicNPC.dll, Script_QuestMarkers.dll (установлена 1.13.54). Нет ItemMapDiag и QuestMarkersDiag (диагностика).
- US.ini: включены New Balance and Combat, Balance Ultimate, Ultimate Mod Pack, LTM_NPC=1, Alternative Pickpocketing=1.
- Игра запускалась 22:03, закрыта игроком. Логи: install ok у 12 модов (AlwaysSteal, AutoLoad, AutoSteal, DialogHotkeys, EscEndDialog, ItemMapCPFix, MemReserve, QuestMarkers, QuickSleep, StaleEntityGuard, CompanionGuard частично).
- **Несовместимо с новой NewBalance:** CompanionGuard — «damage: pattern found 0 times», множители урона выключены (бессмертие через CanBeKilled/IsDeadlyDamage/SetTask/Kill работает); ResistanceHUD — «signature found 0 times in Script_NewBalance.dll», мод отключён сам. Сигнатуры сняты с NewBalance от 23.09.2026.
- QuestMarkers: 10 исключений в gCInfo_PS::IsAvailable за первый разбор реплик (22:03:28), в прошлой установке было 0; мод продолжил работу (окно J открывалось). Причина не разобрана.
- EscEndDialog selfcheck: изменения Game.dll другими модами (хуки в <no module>) — информационно.
- ge3log0.log 22:01:39: ACCESS_VIOLATION EIP 01A1EA00 (внутри SharedBase) в сессии ДО запуска 22:03, с теми же 40 скриптами; не разобран.

### 2026-12-19: адаптация к новой сборке (NewBalance от 21.03.2026) и QuestMarkers
- **CompanionGuard 1.2.2.** Сигнатура места NPC-vs-NPC в `Script_NewBalance.dll` теперь по таблице сборок (`g_arrDamageVariants` в `CompanionGuardLogic.h`): Total Rebalance 23.09.2026 (+0x201B5, esp 0x128/0x80) и New Balance and Combat 21.03.2026 (+0x14568 в файле, esp 0x1B0/0x48; жертва кодируется короткой дистанцией `8D 4C 24 48`). Заглушка берёт смещения из переменных, а не из констант. Тесты 46 проверок, 0 FAIL, включая поиск ровно одного совпадения в обеих реальных DLL и синтетические дубли. Установлено (копия 1.2.1 в `backup\companionguard-1.2.1-20261219`) в `scripts\` и в `Union+ v1.8.2\Mods\Script_CompanionGuard\...`, SHA-256 06F50681…. В игре не проверено: в логе должна быть строка «damage: ... patched, build 'New Balance and Combat 2026-03-21'».
- **ResistanceHUD не адаптирован, код не менялся.** В NewBalance 21.03.2026 нет таблицы уязвимостей по ролям NPC (нет ни функции с RoleDescription, ни строк Weak, ни ключей Vulnerability*): это возможность Total Rebalance. Показывать нечего.
- **Важно:** `Ini\newbalance.ini` — это ваш настроенный файл от Total Rebalance (возвращён из снимка). Для старой DLL значения иначе работают: NPCDamageReductionMultiplicator 1.0 (в Y_01 0.5), NPCStrengthMultiplicator 1.0 (1.8), NPCWeaponDamageMultiplier 1 (0.2), StartSTR/StartDEX 100 (0), ещё 15 ключей нет в старой DLL. Не менял.
- **QuestMarkers: нет меток «взять».** В логе `collect: take 377` до 22:04:15, потом `take 0`: после 20 исключений IsAvailable за минуту мод отключает вызов IsAvailable на всю сессию (правило 1.13.35). Причина исключений не записывалась. 1.13.55: в лог пишутся код, модуль+смещение и имя реплики первых 10 исключений. Тесты логики 2/2, 0 FAIL (код фильтра зависит от движка и модульно не покрыт). Установлена в `scripts\` и в папку лаунчера (копия 1.13.54 в `backup\questmarkers-1.13.54-20261219`), коммит в git QuestMarkers. Нужен запуск игры и загрузка сохранения.

### 2026-12-19: запуск 22:25 — результаты
- CompanionGuard 1.2.2 в игре: «damage: NewBalance+0x15168 patched, build 'New Balance and Combat 2026-03-21' (factor 1.00)», хуки бессмертия на месте. ResistanceHUD: как и ожидалось, «signature found 0 times», мод выключен (в этой NewBalance нет таблицы уязвимостей).
- QuestMarkers 1.13.55 показал причину: ACCESS_VIOLATION (чтение по 0x70) в `Game.dll+0x1C3504` только у двух реплик — `Gotha_City_Manno_13D` и `RD_APM_LTM_LV1_KapDun_NPC_Gnat` (NPC этих реплик в сборке нет: «switched off: NPC_Manno - no entry»). Каждый разбор бросает по 2 исключения, 20 за минуту включают отключение IsAvailable, `take` падает 377 -> 0.
- QuestMarkers 1.13.56: реплика, у которой IsAvailable бросил исключение, больше не опрашивается (множество по адресу, `SBadInfos` в QuestMarkersLogic.h); в счётчик всплеска идёт только первое исключение реплики. Тесты 461 проверка, 0 FAIL (+2 теста на 2 сломанные реплики за 30 разборов), KeyboardNullCheck пройден. Коммит в git мода. **Не установлено**: игра запущена (DLL занята, закрывать нельзя) — установить после выхода из игры.

- Установлена QuestMarkers 1.13.56 в scripts\ и в папку лаунчера (копия 1.13.55 в backup\questmarkers-1.13.55-20261219). В игре не проверено: в QuestMarkers.log должны остаться 2 строки IsAvailable exception, а collect: take не падать до 0.
- Названия в описаниях лаунчера по просьбе пользователя везде английские (первая строка RU/UK/DE/PL.txt = первая строка EN.txt).
- Названия в описаниях лаунчера заменены на настоящие имена модов (AutoSteal, QuickSleep, …), как в Mod.ini и папках.

## 2026-12-20 — описания лаунчера в формате Union+ (по скриншоту «Лёгкий паладин»)
- Формат Readme*.rtf: красный заголовок по центру (имя мода), зелёная строка «RU UK EN GE PO», «Требования:» (жирным, если мод что-то требует), абзац описания шрифтом Comic Sans, внизу «Автор:» курсивом и имя красным с подчёркиванием. Разметка в `starter-readme\*.txt`: `# Имя`, `**Метка:** значение`, абзац, последняя строка `**Автор:**  {{AUTHOR}}`.
- Новая функция `ConvertTo-StarterRtf` в `publish\repo-root\tools\Build-ModRelease.ps1` и в `build-release.ps1` AutoSteal, DialogHotkeys, EscEndDialog, QuickSleep (`ModInfo*.rtf` по-прежнему делает ConvertTo-Rtf).
- Пересобраны 9 релизов с ОПУБЛИКОВАННЫМИ DLL (SHA-256 совпали): AlwaysSteal 1.0.1, AutoLoad 1.1.1, AutoSteal 1.0.2, DialogHotkeys 1.0.0, EscEndDialog 1.3.0, ItemMapCPFix 1.0.1, QuickSleep 1.2.0, ResistanceHUD 1.1.2, StaleEntityGuard 1.4.1. Старые папки и архивы перенесены скриптами в backup. Test-Release: 979 проверок, 0 FAIL.
- Не пересобраны: CompanionGuard (исходники 1.2.2, релиз 1.2.1) и QuestMarkers (cpp новее релиза 1.13.54): в исходниках невыпущенные правки, выпускать их без тестов нельзя.

- 2026-12-20: RTF подогнан под настоящие Readme*.rtf Union Starter (образец Z_EasyPaladin): пустая строка, красный заголовок Arial 14 по центру, зелёная строка «RU EN GE PO» (Calibri), «Требования:» жирным + значение (Comic Sans), описание, «Автор:» жирным курсивом + имя красным подчёркнутым; пустые строки — настоящие пустые абзацы, без интервалов. Подписи как у них: «Requirement:», «Wymagane:». Отрисовано и сверено с образцом. 9 релизов пересобраны с опубликованными DLL, Test-Release без FAIL.

- 2026-12-20: по просьбе пользователя новые Readme*.rtf 9 модов скопированы в лаунчер (Union+ v1.8.2\Mods\Script_<Мод>\Readme\) для проверки; старые лежат в ackup\launcher-readme-20261220\. DLL, Ini и Scripts не трогались; CompanionGuard и QuestMarkers не менялись. GitHub не затрагивался.
- 2026-12-20: то же для CompanionGuard и QuestMarkers: Readme*.rtf созданы из starter-readme и скопированы только в лаунчер (релизы 1.2.1 / 1.13.54 не пересобирались, исходники с невыпущенными правками не трогались). Старые — в ackup\launcher-readme-20261220\.

- 2026-12-20: проверка описаний по ini/README/коду. Добавлено: AutoSteal — функция KeepTimeMultiplier; QuestMarkers — интерфейс карты только на русском; EscEndDialog — ExitHotkey. Остальные утверждения (100%, 7,5 м, перк, x0,5/x2, 30 HP, клавиши, 8:00, цвета HUD, J, строка «Ищу предметы») сверены. Релизы пересобраны, Readme в лаунчере обновлены у всех 11 модов.
- Дерево репозитория обновлено (копия make-github-tree.ps1 во временную папку, robocopy /MIR /XD .git; копия клона в `backup\gothic3-ferrum-mods.clone-20261219_union`): 88 файлов, предупреждений о локальных путях нет. Коммит в клоне 25c29b8. Скрипт публикации `publish\push-20261219-5.ps1` (push main, тег v2026.12.19.5, замена 11 основных архивов, перенос релиза на новый тег), заметки `publish\release-notes-v2026.12.19.5.md`. Запуск в терминале заблокирован автоматическим режимом: ждёт явного «да» пользователя.
- Замечено: в опубликованном `dev-history/DEVLOG_RU.md` строка лога 1269 (cp1251) превращается в «�» (193 символа). Не исправлено: отдельная задача.

### 2026-12-20: ResistanceHUD 1.2.0 — поддержка «New Balance and Combat» (Union+ Y_01)
- В Y_01 нет таблицы уязвимостей: правило зашито в `Script_NewBalance.dll+0x1AE40` (вид жертвы `gCNPC_PS::Species`, класс, имя, статус × тип урона → класс 0..5). Таблицу прыжков расшифровал обходом функции для всех видов и типов урона. С `UseNewDamageCalculation=false` классы дают множители урона 2 ×1.6, 3 ×0.5, 4 ×1.2, 5 ×0.8; при `true` класс меняет броню, и мод отключается.
- Расшифровано: Дроб. — скелет, голем ×1.6; Руб. — скелет ×0.8, голем ×0.5; Проник. — тролль ×0.5; Огонь — зомби и ледяной голем ×1.6, демон ×0.5, огненные варан/голем и дракон ×0.5 (с «Ice» в имени ×1.6), маг ×0.8; Лёд — скелет, зомби, ледяной голем ×0.5, огненный голем ×1.6, замороженная жертва ×0.5, маг ×0.8; Молния — голем ×1.6, маг ×0.8 (дракон со «Stone» в имени ×1.6).
- Допущения для стихий: удар заклинанием, у снаряда нет «Fire»/«Explosive» в имени. Лёд против дракона зависит от ещё нескольких флагов, показывается ×1.
- Код: `ResistanceHudLogic.h` (`Y01Level`, сигнатура Y_01), `Script_ResistanceHUD.cpp` (`FindY01`, `ReadY01Victim`). Прежний режим TotalRebalance не тронут: его сигнатура ищется первой.
- Тесты: 290 проверок, 0 FAIL; ctest 3 из 3, включая поиск сигнатур ровно один раз в реальных DLL Y_05 и Y_01.
- Установлено в `scripts\` и в папку лаунчера (копия 1.1.2 в `backup\resistancehud-1.1.2-20261220`). В игре не проверено: в `ResistanceHUD.log` должна быть строка «lookup: New Balance and Combat (21.03.2026)…», а у скелета и голема под полоской здоровья — строка уязвимостей.

### 2026-12-20: релиз v2026.12.20 (локальная часть)
- Тесты: QuestMarkers 2/2 (461 проверка), CompanionGuard 1/1, ResistanceHUD 3/3, 0 FAIL. Архивы QuestMarkers 1.13.56, ResistanceHUD 1.2.0, CompanionGuard 1.2.2; Test-Release 184/119/115 проверок, 0 FAIL. CHANGELOG и версии в корневых README и CHECKLIST_RU обновлены.
- Клон: коммит 9b312c4 (поверх неотправленного 25c29b8), копия клона до обновления — backup\gothic3-ferrum-mods.20261220-clone. Скрипт отправки publish\push-20261220.ps1 (push, тег v2026.12.20, 14 архивов, удаление 6 старых, перенос релиза). Не запущен: ждёт разрешения.
- 2026-12-20: релиз v2026.12.20 опубликован (push-20261220.ps1): main 9b312c4, тег v2026.12.20, 22 архива. Анонимная загрузка: SHA-256 совпали у всех 18 заменённых/новых архивов; 4 старых -manual.zip (AutoSteal, DialogHotkeys, EscEndDialog, QuickSleep) отличаются только метаданными zip, содержимое файлов то же.

## 2026-12-23: git поднят на уровень папки Gothic 3; QuestMarkers 1.13.57
- По просьбе пользователя `.git` перенесён из `G3-setup` в `C:\Software\Claude Code\Gothic 3`, чтобы панель Changes работала в обычной папке сессии. История сохранена, 347 файлов перенесены без изменений. Добавлены `CLAUDE.md`, `.claude`, `game-snapshot-20261219`. Копия прежнего `.git`: `backup\git-raise-20261223\dot-git`. У `QuestMarkers\mod` и `publish\github\gothic3-ferrum-mods` свои репозитории, они не затронуты.
- `gh`: вход теперь виден Claude без ручной настройки в каждом чате.
- QuestMarkers 1.13.57: при загрузке сохранения список «сломанных» реплик очищается (адреса могли достаться рабочим репликам); первый кадр после открытия карты больше не считается щелчком. 474 проверки, 0 FAIL. Архив: 184 проверки, 0 FAIL. Установлено в `scripts` и в `Union+ v1.8.2\Mods` (прежняя DLL 1.13.56: `backup\final-20261223`). Проверено в игре 23.12.2026, 20:21–20:31: карта J работает, после загрузок сохранений меток «взять» по-прежнему 377, новых исключений нет.
- Загрузка процессора: полная сборка ResistanceHUD 20 с, в среднем 19%, пик 99%; подготовка проекта 41 с, 3%.
- Ревью всех модов: в остальных десяти ошибок, требующих правки, не найдено. Закрепление модулей (PIN) у модов с хуками решено не добавлять: сбоев при выходе с ними в логах нет.
- Проверка тестов поломками (мутации) на копиях: 8 модов и QuestMarkers. Добавлены проверки: CompanionGuard 44, ItemMapCPFix 22, ResistanceHUD 289/294/9, везде 0 FAIL. AutoSteal, StaleEntityGuard и MemReserve этим способом не проверены (тестовая копия не собралась), их обычные тесты проходят.
- Карта U без изображения: 03.12.2026 это был DXVK 3.1.1 («Memory allocation failed», 128 МиБ, 75 раз «Cannot create texture») при почти полном адресном пространстве. QuestMarkers тогда ещё не существовал. ItemMap грузит картинку один раз и не проверяет результат, поэтому помогает только перезапуск игры. На сборке без DXVK не проверено.
- Исправлена строка журнала от 19.12 про AlwaysSteal 1.0.1 (была в cp1251).
- 2026-12-23: релиз v2026.12.23 опубликован (push-20261223.ps1): main 984e061, 22 архива. Анонимная сверка SHA-256: 18 совпали с локальными, включая оба QuestMarkers 1.13.57; 4 старых manual-архива (AutoSteal, DialogHotkeys, EscEndDialog, QuickSleep) отличаются, как и в прошлом релизе, и сейчас не менялись. В `make-github-tree.ps1` исправлена кодировка списка коммитов.
- 2026-12-23: полная проверка опубликованного. Скачаны анонимно все 22 архива: SHA-256 верны, содержимое каждого файла равно локальному (и у 4 manual-архивов, разница только в служебных данных zip), DLL равны установленным. Свежий клон тега собран с нуля: 11 из 11 модов, тесты 0 FAIL. Версии в README, CHANGELOG и коде совпадают, битых ссылок нет. Исправлены тексты: заголовок `Test-AlwaysSteal.ps1`, `tests\README.md` у AlwaysSteal и StaleEntityGuard (в архивах этих модов тексты прежние, DLL не менялись).
- 2026-12-23: `GAME_CHANGES_RU.md` сверен с журналом и файлами игры и переписан: прежняя установка отдельно от нынешней (с 19.12). Найдено: в `Ini\ge3.ini` (19.12, 21:54) снова повышенные дальности прорисовки, `ObjectDetails` и `VegetationViewRange` снова 4. Файлы игры не менялись.
- 2026-12-23: по решению пользователя в `Ini\ge3.ini` возвращены дальности прорисовки из снимка (17 значений: ROI, сетка подгрузки, дальний план, LoD объектов, растительность). Остальное не тронуто. Копия: `backup\ge3ini-20261223\ge3.ini`. В игре ещё не проверено.
