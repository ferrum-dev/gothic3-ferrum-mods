# Changelog / История изменений

## 1.1.1 — 2026-12-17
- Internal: the logic without the engine (finding LoadGame, choosing the save, settings, when to load) moved to `AutoLoadLogic.h` and covered by an offline unit test. Behaviour unchanged.
  Внутреннее: логика без движка (поиск LoadGame, выбор сохранения, настройки, момент загрузки) вынесена в `AutoLoadLogic.h` и покрыта модульным тестом. Поведение не изменилось.

## 1.1.0 — 2026-12-12
- Renamed from DevAutoLoad: `scripts\Script_AutoLoad.dll`, `Ini\AutoLoad.ini`, `AutoLoad.log`. If you had DevAutoLoad, delete `Script_DevAutoLoad.dll` and rename your ini.
  Переименован из DevAutoLoad: `scripts\Script_AutoLoad.dll`, `Ini\AutoLoad.ini`, `AutoLoad.log`. Если стоял DevAutoLoad, удалите `Script_DevAutoLoad.dll` и переименуйте ini.

## 1.0.1 — 2026-12-10
- Saves are searched in `Documents\gothic3` too (the game reports an empty `Save` folder); a refused load is retried 5 times.
  Сохранения ищутся и в `Документы\gothic3` (игра сообщает пустую папку `Save`); отказ загрузки повторяется до 5 раз.

## 1.0.0 — 2026-12-10
- First version: loads the newest save (or QuickSave / a named save) as soon as the main menu is up; Shift keeps the menu.
  Первая версия: загружает самое новое сохранение (или QuickSave / указанное) сразу после появления главного меню; Shift оставляет меню.
