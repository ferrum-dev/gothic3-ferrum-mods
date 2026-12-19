# Changelog / История изменений

## 1.0.2 — 2026-12-19
- Debug=true only: F11 (teleport to the nearest sleeping NPC) reacts only while the game window is in front; 1.0.1 also reacted to F11 pressed in another program. With Debug=false (the default) nothing changes.
  Только при Debug=true: F11 (телепорт к ближайшему спящему NPC) срабатывает, лишь когда окно игры на переднем плане; 1.0.1 реагировал и на F11 в другой программе. При Debug=false (по умолчанию) ничего не меняется.

## 1.0.1 — 2026-12-17
- Internal: the byte-pattern search in QuickLoot and TimeMultiplier and the "keep TimeMultiplier on" decision moved to `AutoStealLogic.h` and covered by an offline unit test. The TimeMultiplier search no longer reads one byte past the end of a code section; the "Perk_MasterThief" string is checked to lie inside the module.
  Внутреннее: поиск кода QuickLoot и TimeMultiplier по шаблонам байт и решение «вернуть ускорение TimeMultiplier» вынесены в `AutoStealLogic.h` и покрыты модульным тестом. Поиск в TimeMultiplier больше не читает байт за концом секции кода; строка «Perk_MasterThief» проверяется на попадание внутрь модуля.

## 1.0.0 — 2026-12-06
- First version: while QuickLoot's autoloot (hotkey O) runs, sleeping NPCs within 7.5 m in line of sight are robbed exactly like QuickLoot's manual steal (QuickLootSteal on, Perk_MasterThief, sneaking, not in combat; GeneratePlunderInvFromTreasureSets + TransferAllTo). KeepTimeMultiplier: switches TimeMultiplier's speed-up back on after dialogues, NPC comments and robbing; menus and pages still switch it off. Settings `Ini\AutoSteal.ini` (Enabled, KeepTimeMultiplier, Debug), page "AutoSteal" in the scripts menu (F10), Union+ package.
  Первая версия: пока работает автолут QuickLoot (клавиша O), спящие NPC в радиусе 7,5 м при прямой видимости обворовываются ровно как ручной кражей QuickLoot (QuickLootSteal включён, Perk_MasterThief, герой крадётся, не в бою; GeneratePlunderInvFromTreasureSets + TransferAllTo). KeepTimeMultiplier: возвращает ускорение TimeMultiplier после диалогов, реплик NPC и кражи; меню и страницы по-прежнему его выключают. Настройки `Ini\AutoSteal.ini` (Enabled, KeepTimeMultiplier, Debug), страница «AutoSteal» в меню скриптов (F10), пакет Union+.
