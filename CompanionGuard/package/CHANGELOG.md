# Changelog / История изменений

## 1.2.2 — 2026-12-20
- Works with the "New Balance and Combat" (21.03.2026) build of `Script_NewBalance.dll` as well as Total Rebalance (23.09.2026): the NPC-vs-NPC damage place is found by a byte signature from a table of builds, exactly one match required; with an unknown build the damage part stays off and the log says so. Immortality hooks are unchanged. Unit tests: 46 checks. Checked in the game.
  Работает и со сборкой «New Balance and Combat» (21.03.2026) файла `Script_NewBalance.dll`, и с Total Rebalance (23.09.2026): место урона NPC по NPC ищется по байтовой сигнатуре из таблицы сборок, нужно ровно одно совпадение; с неизвестной сборкой часть про урон отключена, и лог это пишет. Хуки бессмертия не менялись. Автотесты: 46 проверок. Проверено в игре.

## 1.2.1 — 2026-12-19
- Log: after 32 different party members one line says that new members are no longer logged (1.2.0 wrote every new member again once a second). Behaviour in the game is unchanged. Unit tests: 33 checks.
  Лог: после 32 разных членов отряда одна строка сообщает, что новые больше не записываются (1.2.0 записывал каждого нового раз в секунду). Поведение в игре не изменилось. Автотесты: 33 проверки.

## 1.2.0 — 2026-12-11
- Party members of type Mob and Slave (hired fighters, followers) are protected too, not only Party. Log lines `party: member X, type N` and `guard: NOT PROTECTED`. Unit tests (CompanionGuardLogic.h, 25 checks).
  Защищаются и члены отряда типов Mob и Slave (наёмники, последователи), а не только Party. Строки лога `party: member X, type N` и `guard: NOT PROTECTED`. Автотесты (CompanionGuardLogic.h, 25 проверок).

## 1.1.0 — 2026-12-11
- Knock-out instead of death: IsDeadlyDamage returns 0, death states of PSRoutine::SetTask become ZS_Unconscious, Entity::Kill only knocks out. Closes the holes after the CanBeKilled cap (arrow hits ×1.2 on Hard, direct kills by other mods).
  Оглушение вместо смерти: IsDeadlyDamage возвращает 0, состояния смерти в PSRoutine::SetTask заменяются на ZS_Unconscious, Entity::Kill только оглушает. Закрыты лазейки после ограничения CanBeKilled (стрелы ×1,2 на «Сложно», прямые убийства другими модами).

## 1.0.1 — 2026-12-10
- Static checks: the NewBalance pattern must match exactly once.
  Проверка: шаблон в NewBalance должен находиться ровно один раз.

## 1.0.0 — 2026-12-10
- First version: companions take ×0.5 and deal ×2 NPC-vs-NPC damage (NewBalance), CanBeKilled = 0 for companions. Settings `Ini\CompanionGuard.ini`, page in the F10 menu.
  Первая версия: напарники получают ×0,5 и наносят ×2 урона в боях NPC с NPC (NewBalance), CanBeKilled = 0 для напарников. Настройки `Ini\CompanionGuard.ini`, страница в меню F10.
