# Changelog / История изменений

## 1.0.1 — 2026-12-17
- Internal: the patch (expected bytes, jump, stub and its decision) moved to `ItemMapCPFixLogic.h` and covered by an offline unit test that runs the real stub and checks the expected bytes against the game's `GUI.dll`. Behaviour unchanged.
  Внутреннее: патч (ожидаемые байты, переход, заглушка и её решение) вынесен в `ItemMapCPFixLogic.h` и покрыт модульным тестом, который запускает настоящую заглушку и сверяет ожидаемые байты с `GUI.dll` игры. Поведение не изменилось.

## 1.0.0 — 2026-12-01
- First version: the CP 1.75 caller test at GUI+52E6C compares the full return address instead of its low 16 bits, so ItemMap's marker labels no longer trigger it by chance and the U map stops switching itself off.
  Первая версия: проверка вызывающего кода CP 1.75 в GUI+52E6C сравнивает полный адрес возврата, а не только младшие 16 бит. Подписи меток ItemMap больше не срабатывают на неё случайно, и карта U перестаёт выключаться сама.
