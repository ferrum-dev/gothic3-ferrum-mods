# Changelog / История изменений

Short history; every 1.13.x step is a commit in the repository. / Кратко; каждый шаг 1.13.x — коммит в репозитории.

## 1.13.21 – 1.13.47 — 2026-12-13/14
- Grey "later" steps with an hourglass: talks not available yet, items to collect first ("собрать X n/m", then "потом: отдать"), turn-ins after the targets. A talk whose required items are missing is never shown as available.
  Серые шаги «потом» с песочными часами: разговор пока недоступен, сначала собрать вещи («собрать X n/m», затем «потом: отдать»), сдача после целей. Разговор без нужных вещей не показывается доступным.
- Item sources: an NPC who only carries the item = "steal or take"; a creature named by the talk = kill target; dead kill targets give way to living ones of the same name.
  Откуда взять вещь: NPC просто носит её — «украсть или отнять»; существо из условий разговора — цель «убить»; вместо мёртвых целей — живые с тем же именем.
- Legend: a click on a name shows only that layer or target group. A click on a group of markers of one quest focuses it. Quest counts on map and world markers.
  Легенда: щелчок по названию — только этот слой или группа целей. Щелчок по группе меток одного квеста — фокус. Число квестов на метках на карте и в мире.
- Faster: talk scripts are read once (map open about 175 → 110 ms). Safer: exceptions are logged with the place they happened; overflow-safe log formatting.
  Быстрее: скрипты разговоров читаются один раз (открытие карты ~175 → 110 мс). Надёжнее: в логе видно, где случилось исключение; безопасное форматирование лога.

## 1.13.0 – 1.13.20 — 2026-12-12
- Items you look for (`Ini\QuestMarkers.find.txt`): where they lie, who has or sells them, which creatures drop them (trophies), which talk gives them.
  Список «Ищу предметы»: где лежат, у кого есть или продаются, с каких существ падают (трофеи), в каком разговоре их дают.
- Focus: a click on a list line shows only that line, a second click the whole quest; grey "already talked" entries for the focused quest, on the map and in the world.
  Фокус: щелчок по строке — только эта строка, второй — весь квест; серые «уже поговорили» для квеста в фокусе, на карте и в мире.
- Quest offers and next steps from ordinary talks (quests started by the engine from general talks, running-quest steps).
  Предложения квестов и следующие шаги из обычных разговоров.
- Hidden quests (✕ / ↺), stored in `Ini\QuestMarkers.hidden.txt`. Icons per target type and target groups in the legend.
  Скрытые квесты (✕ / ↺) в `Ini\QuestMarkers.hidden.txt`. Значки по типу цели и группы целей в легенде.

## 1.9 – 1.12 — 2026-12-11
- Markers in the world over NPCs and targets with action and distance; off-screen markers at the screen edge. Items in inventories and with traders. Switched-off NPCs get no entry. Repeatable give talks (trades) are not listed. Search on the map.
  Метки в мире над NPC и целями с действием и расстоянием; метки за экраном — у края. Предметы в инвентарях и у торговцев. Выключенные NPC не показываются. Повторяемые «отдать» (обмены) не в списке. Поиск на карте.

## 1.1 – 1.8 — 2026-12-10/11
- Small map copy from ItemMap's picture, grouping by place, quest focus, quest targets, "solved, talk after" layer, "to me" (Space), HUD hidden while the map is open.
  Уменьшенная копия карты ItemMap, группировка по месту, фокус квеста, цели квестов, слой «решён, есть разговор», «к себе» (пробел), HUD скрыт при открытой карте.

## 1.0.0 — 2026-12-10
- First version: J opens a map window with NPCs who accept finished quests now, running quests and quests that can be taken.
  Первая версия: J открывает окно карты с NPC, которым можно сдать квест сейчас, идущими квестами и квестами, которые можно взять.
