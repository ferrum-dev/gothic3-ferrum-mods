# Changelog / История изменений

## 1.0.1 — 2026-12-19
- Fix: 1.0.0 did nothing in the game. The mod loads before Script_Game.dll (alphabetical order) and could not find it. Now it waits for Script_Game.dll in a background thread and patches it as soon as it is loaded. Checked in game: the log shows the patch right after the start.
  Исправление: 1.0.0 в игре ничего не делал. Мод грузится раньше Script_Game.dll (по алфавиту) и не находил её. Теперь он ждёт Script_Game.dll в фоновом потоке и правит её сразу после загрузки. Проверено в игре: в логе запись о патче сразу после старта.

## 1.0.0 — 2026-12-19
- First release: pickpocketing always succeeds. In memory only, the one conditional jump of the failure branch in Script_Game.dll is replaced; found by a byte signature (exactly one match, else nothing changes). Unit tests: 21 checks.
  Первый выпуск: карманная кража всегда удаётся. Только в памяти: единственный условный переход ветки провала в Script_Game.dll заменяется; место ищется по сигнатуре (ровно одно совпадение, иначе ничего не меняется). Автотесты: 21 проверка.
