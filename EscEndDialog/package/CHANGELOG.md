# Changelog / История изменений

## 1.3.0 — 2026-11-29
- Page "EscEndDialog" in the in-game scripts menu (Script_ScriptsMenu, key F10), like ItemMap or TimeMultiplier: "ESC in a submenu selects Back", "Use another exit key instead of ESC", "Exit key". Changes apply at once, "Save" writes them to `Ini\EscEndDialog.ini`. Without Script_ScriptsMenu nothing changes.
  Страница «EscEndDialog» во внутриигровом меню скриптов (Script_ScriptsMenu, клавиша F10), как у ItemMap или TimeMultiplier: «ESC в подменю выбирает „Назад“», «Другая клавиша выхода вместо ESC», «Клавиша выхода». Изменения действуют сразу, «Save» записывает их в `Ini\EscEndDialog.ini`. Без Script_ScriptsMenu ничего не меняется.

## 1.2.0 — 2026-11-29
- New setting `ExitHotkey` (default `ESC` = as before): another key or mouse button (`MOUSE MIDDLE`, `MOUSE 4`) that ends the dialogue (and closes the trade window) like ESC. The real ESC then behaves as without the mod (only highlights "End"). Engine key names as in other mods; combo box on the Union+ tab.
  Новая настройка `ExitHotkey` (по умолчанию `ESC`, как раньше): другая клавиша или кнопка мыши (`MOUSE MIDDLE`, `MOUSE 4`), которая, как ESC, завершает разговор и закрывает окно торговли. Сам ESC тогда работает как без мода (только выделяет «Закончить»). Имена клавиш движка, как в других модах; выпадающий список на вкладке Union+.
- How: like other script mods, an engine component polls `eCKeyboard::KeyPressed` / `eCMouse::ButtonPressed`; on release in an open dialogue the mod passes ESC to the game (`gCGUIManager::HandleMessage(WM_KEYUP, VK_ESCAPE)`). Exported functions only, no addresses.
  Как: как и другие скриптовые моды, компонент движка опрашивает `eCKeyboard::KeyPressed` / `eCMouse::ButtonPressed`; при отпускании в открытом диалоге мод передаёт игре ESC (`gCGUIManager::HandleMessage(WM_KEYUP, VK_ESCAPE)`). Только экспортируемые функции, без адресов.

## 1.1.0 — 2026-11-29
- No fixed addresses any more: at start the mod finds the game code it needs by RTTI class names, exact code patterns, the `GFC.dll` imports that code calls and the exported `ExecuteDialogInfo` (`EscEndDialogLocate.h`). A `Game.dll` update that only moves this code no longer needs a new build. Anything missing or ambiguous still switches the mod off.
  Больше нет фиксированных адресов: при запуске мод сам находит нужный код игры по RTTI-именам классов, точным шаблонам кода, импорту из `GFC.dll` и экспортируемой `ExecuteDialogInfo` (`EscEndDialogLocate.h`). Если обновление `Game.dll` только сдвинуло этот код, новая сборка мода не нужна. Если что-то не найдено или найдено неоднозначно, мод по-прежнему отключается.
- Log: three `locate:` lines with the addresses found and whether they equal the tested CP 1.75.14 build.
  В логе: три строки `locate:` с найденными адресами и пометкой, совпадают ли они с проверенной сборкой CP 1.75.14.
- New unit test `EscEndDialog_LocateTest`; the static test uses the same search. ESC behaviour and settings are unchanged.
  Новый модульный тест `EscEndDialog_LocateTest`; статический тест использует тот же поиск. Поведение ESC и настройки не изменились.

## 1.0.0 — 2026-11-29 (first public release / первый публичный выпуск)
- Settings in `Ini\EscEndDialog.ini`, section `[Main]`, values `true/false`: `Enabled`, `EscInSubmenu`, `SelfCheck`. Without the file the behaviour is the same as internal v3.
  Настройки в `Ini\EscEndDialog.ini`, секция `[Main]`, значения `true/false`: `Enabled`, `EscInSubmenu`, `SelfCheck`. Без файла мод ведёт себя как внутренняя v3.
- `Enabled=false` patches nothing at all. `EscInSubmenu=false`: in a submenu ESC only highlights "Back".
  `Enabled=false` вообще ничего не меняет в игре. `EscInSubmenu=false`: в подменю ESC только выделяет «Назад».
- Union+ (UnionStarter) package: `Mod.ini`, `ScriptFiles`, Readme RU/EN/DE/UK/PL, ModInfo, optional settings tab for the Scripts page.
  Пакет для Union+ (UnionStarter): `Mod.ini`, `ScriptFiles`, описания на 5 языках, подробное описание, необязательная вкладка настроек.
- VERSIONINFO resource; version and settings are written to `EscEndDialog.log`.
  Версия записана в ресурсы DLL; версия и настройки пишутся в `EscEndDialog.log`.

## Internal versions (not published) / Внутренние версии (не публиковались)
- **v3** (2026-11-29): runtime self-check against other mods at the first ESC (`SelfCheck.h`), static conflict test, unit test.
  Самопроверка на конфликты с другими модами при первом ESC, статический тест конфликтов, модульный тест.
- **v2** (2026-11-28): first working version. It replaces vtable slot `gCHUDViewDialog2 +0x10C` (the game's ESC handler) and runs the highlighted End/Back entry via the mouse-click path (Game+0x9EE20).
  Первая рабочая версия: замена слота vtable `gCHUDViewDialog2 +0x10C` (обработчик ESC игры) и выполнение выделенного пункта End/Back через путь щелчка мышью.
- **v1** (2026-11-28): did not work. It tracked `SetSelectionMark` inside `gCHUDPageDialog2::WindowProc`, but the game calls it from elsewhere.
  Не работала: отслеживала `SetSelectionMark` внутри `gCHUDPageDialog2::WindowProc`, а игра вызывает его из другого места.
