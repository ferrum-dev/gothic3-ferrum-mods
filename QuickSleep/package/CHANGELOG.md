# Changelog / История изменений

## 1.2.0 — 2026-11-29
- Page "QuickSleep" in the in-game scripts menu (Script_ScriptsMenu.dll, F10), if that menu is installed: Enabled, sleep hour (8/12/20/0), normal-menu key (0 Shift, 1 Ctrl, 2 Alt). Changes work from the next bed click, without a restart; "Save" writes them to `Ini\QuickSleep.ini` (comments in the file stay). An invalid hour falls back to 8, an invalid key number to Shift (logged).
  Страница «QuickSleep» во внутриигровом меню скриптов (Script_ScriptsMenu.dll, F10), если оно установлено: включение, час сна (8/12/20/0), клавиша обычного меню (0 Shift, 1 Ctrl, 2 Alt). Изменения действуют со следующего щелчка по кровати, без перезапуска; «Save» записывает их в `Ini\QuickSleep.ini`, комментарии в файле сохраняются. Недопустимый час заменяется на 8, недопустимый номер клавиши на Shift (с записью в лог).
- Without Script_ScriptsMenu.dll nothing changes compared with 1.1.0. / Без Script_ScriptsMenu.dll всё как в 1.1.0.

## 1.1.0 — 2026-11-29
- Settings moved to `Ini\QuickSleep.ini`, section `[Main]`, values `true/false` (same place and layout as other script mods; installed by Union+ from `ScriptFiles\Ini`).
  Настройки перенесены в `Ini\QuickSleep.ini`, секция `[Main]`, значения `true/false`, как у других скриптовых модов.
- Union+ (UnionStarter) package: `Mod.ini`, `ScriptFiles`, Readme RU/EN/DE/UK/PL, ModInfo, optional settings tab for the Scripts page.
  Пакет для Union+ (UnionStarter): `Mod.ini`, `ScriptFiles`, описания на 5 языках, подробное описание, необязательная вкладка настроек.
- VERSIONINFO resource in the DLL. / Версия записана в ресурсы DLL.

## 1.0.0 — 2026-11-29
- First version: one click on a bed = "Sleep until the next morning", Shift = normal menu, settings file in the game folder.
  Первая версия: щелчок по кровати = «Спать до следующего утра», Shift = обычное меню, файл настроек в папке игры.
