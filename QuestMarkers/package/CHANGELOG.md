# Changelog / История изменений

Short history of the published versions. / Краткая история опубликованных версий.

## 1.13.57 — 2026-12-23
- After loading a save, the list of broken dialogue lines starts empty. Before, a good line could end up at the address of an old broken one and lose its marker until the game was restarted. The limit that switches the availability check off is now 500 broken lines per minute (was 20), so a mod pack with many broken lines keeps its markers. Unit tests: 474 checks.
  После загрузки сохранения список сломанных реплик начинается с нуля. Раньше рабочая реплика могла попасть на адрес старой сломанной и остаться без метки до перезапуска игры. Проверка доступности теперь отключается после 500 сломанных реплик за минуту (было 20), поэтому сборка со многими сломанными репликами сохраняет метки. Автотесты: 474 проверки.
- Opening the map no longer counts as a click at the place of the previous click.
  Открытие карты больше не считается щелчком в месте предыдущего щелчка.

## 1.13.56 — 2026-12-20
- A dialogue line whose `IsAvailable` check throws an exception is no longer asked again, and only its first exception counts towards the burst limit. Before, two broken lines (no NPC in some builds) threw 2 exceptions on every pass, 20 in a minute switched the availability check off and the markers dropped from 377 to 0. Unit tests: 461 checks.
  Реплика, у которой проверка `IsAvailable` бросила исключение, больше не опрашивается, а в счётчик всплеска идёт только её первое исключение. Раньше две сломанные реплики (в некоторых сборках нет их NPC) бросали по 2 исключения за каждый разбор, 20 за минуту отключали проверку доступности, и меток становилось 0 вместо 377. Автотесты: 461 проверка.

## 1.13.55 — 2026-12-19
- Diagnostics: the log names the dialogue line behind each `IsAvailable` exception (address and line name). No change in behaviour.
  Диагностика: лог называет реплику, из-за которой возникло исключение `IsAvailable` (адрес и имя). Поведение не менялось.
## 1.13.54, texts only — 2026-12-19
- The "work in progress" note is replaced by a short note on limits. The DLL is the same.
  Пометка «в разработке» заменена короткой строкой об ограничениях. DLL та же.

## 1.13.54 — 2026-12-17
- The map also stops reading the mouse when the engine has already removed it on exit. If the keyboard is not ready yet when the mod starts, the Hotkey from the ini is kept and set up a moment later, instead of being replaced with J.
  Карта не читает мышь, если при выходе движок её уже убрал. Если при запуске мода клавиатура ещё не готова, клавиша из ini сохраняется и подключается чуть позже, а не заменяется на J.

## 1.13.53 — 2026-12-17
- No errors while the game closes: the map no longer asks the engine keyboard for keys after it is gone. Before, three caught errors on every exit switched QuestMarkers off for the rest of the session.
  Без ошибок при закрытии игры: карта больше не опрашивает клавиатуру движка, когда её уже нет. Раньше три перехваченные ошибки при каждом выходе выключали QuestMarkers до конца сеанса.

## 1.13.52 — 2026-12-17
- A quest step of a daily cycle stays grey "повторяется" also when it is shown inside its parent quest. Internal clean-up.
  Шаг ежедневного цикла остаётся серым «повторяется» и тогда, когда показан внутри родительского квеста. Внутренняя чистка кода.

## 1.13.48 – 1.13.51 — 2026-12-16
- Quest offers that open after ordinary talks of the same NPC (up to 4 steps) are listed as available; a talk that needs reputation the hero lacks does not open such a chain.
  Предложения квестов, которые открываются после обычных реплик того же NPC (до 4 шагов), показываются как доступные; реплика, для которой не хватает репутации, такую цепочку не открывает.
- Daily quest cycles (e.g. the arena duel) are grey "повторяется" and not counted in the layers.
  Ежедневные циклы (например, дуэль на арене) серые с подписью «повторяется» и не входят в счётчики.
- The first marker collection after loading writes the full log, as when the map is opened.
  Первый сбор меток после загрузки пишет полный лог, как при открытии карты.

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
