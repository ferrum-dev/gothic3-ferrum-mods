# Changelog / История изменений

## 1.0.0 — 2026-12-19
- First release: pickpocketing always succeeds. In memory only, the one conditional jump of the failure branch in Script_Game.dll is replaced; found by a byte signature (exactly one match, else nothing changes). Unit tests: 21 checks.
  Первый выпуск: карманная кража всегда удаётся. Только в памяти: единственный условный переход ветки провала в Script_Game.dll заменяется; место ищется по сигнатуре (ровно одно совпадение, иначе ничего не меняется). Автотесты: 21 проверка.
