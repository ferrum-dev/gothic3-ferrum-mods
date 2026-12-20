# Changelog / История изменений

## 1.2.0 — 2026-12-20
- Supports the "New Balance and Combat" (21.03.2026, Union+ Y_01) build of `Script_NewBalance.dll` in addition to Total Rebalance. In that build there is no vulnerability table, so the mod reads the rule from the function itself (victim species, class, name, status × damage type) and shows the same line under the health bar. Not shown when `UseNewDamageCalculation=true` (the class then changes armour, not damage). Total Rebalance is looked up first and works as before. Tests: 290 checks.
  Поддерживается сборка «New Balance and Combat» (21.03.2026, Union+ Y_01) файла `Script_NewBalance.dll`, кроме Total Rebalance. В ней нет таблицы уязвимостей, поэтому мод читает правило из самой функции (вид жертвы, класс, имя, статус × тип урона) и показывает ту же строку под полоской здоровья. При `UseNewDamageCalculation=true` не показывается (класс тогда меняет броню, а не урон). Total Rebalance ищется первым и работает как раньше. Тесты: 290 проверок.

## 1.1.2 — 2026-12-17
- If the keyboard is not ready yet when the mod starts, ShowKey from the ini is kept and set up on a later frame, instead of being replaced with LEFT ALT.
  Если при запуске мода клавиатура ещё не готова, ShowKey из ini сохраняется и подключается в следующем кадре, а не заменяется на LEFT ALT.

## 1.1.1 — 2026-12-17
- No errors while the game closes: the HUD no longer asks the engine keyboard for the show key after it is gone. Before, five caught errors on exit could also switch off other mods that draw on the HUD (QuestMarkers) for the rest of the session.
  Без ошибок при закрытии игры: мод больше не опрашивает клавиатуру движка, когда её уже нет. Раньше пять перехваченных ошибок при выходе могли выключить и другие моды, рисующие на экране (QuestMarkers).

## 1.1.0 — 2026-12-09
- ShowMode always / hold / toggle with ShowKey (engine key name), page "ResistanceHUD" in the F10 menu.
  ShowMode always / hold / toggle с клавишей ShowKey (имя клавиши движка), страница «ResistanceHUD» в меню F10.

## 1.0.2 — 2026-12-08
- Targets with only ×1 show "Standard resistances"; Missile labelled as the game calls it.
  У целей только с ×1 пишется «Стандартные сопротивления»; проникающий урон назван как в игре.

## 1.0.1 — 2026-12-08
- Fix: nothing was drawn (the focus bar reports "invisible" while shown).
  Исправлено: строка не рисовалась (полоска фокуса сообщает «невидима», хотя видна).

## 1.0.0 — 2026-12-08
- First version: the focused NPC's resistances under its health bar, read through NewBalance's own lookup function.
  Первая версия: сопротивления NPC в фокусе под полоской здоровья, через функцию поиска самого NewBalance.
