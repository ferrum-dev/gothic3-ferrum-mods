# Script_AutoSteal: тесты и чек-лист

## Автоматический тест (без игры, только чтение)

```powershell
powershell -ExecutionPolicy Bypass -File "AutoSteal\tests\Test-AutoSteal.ps1"
```

Ожидается `0 FAIL`. Тест ищет в установленных `Script_QuickLoot.dll` и `Script_TimeMultiplier.dll` те же шаблоны байтов, что и мод, проверяет экспорты Script.dll / Game.dll, установку и `Ini\AutoSteal.ini`.

## Чек-лист проверки в игре

Перед началом сделайте сохранение. После каждого пункта можно заглянуть в `AutoSteal.log`.

| № | Действие | Ожидается |
|---|----------|-----------|
| 1 | Запустить игру, загрузить сохранение | В логе `install: QuickLoot autoloot hooked - ready`, `install: TimeMultiplier update hooked`, `menu: page 'AutoSteal' registered` |
| 2 | Включить автолут (O), подкрасться к спящему NPC с перком «Мастер-вор» | Вещи NPC в инвентаре. В логе `robbed Имя at N m: ...` |
| 3 | Встать (не красться) рядом со спящим | Никого не обворовывают, в логе `state: ... sneaking NO` |
| 4 | Выключить автолут (O) | Никого не обворовывают |
| 5 | Включить ускорение (F), обворовать спящего | Ускорение не пропадает; если сработал квестовый триггер — строка `timemultiplier: switched itself off ... info ...` и сразу `switched back on` |
| 6 | С ускорением поговорить с NPC и закончить диалог | Ускорение снова включено |
| 7 | С ускорением открыть инвентарь | Ускорение выключено и остаётся выключенным (`page OPEN ... stays off`) |
| 8 | F10 → **AutoSteal**, снять `Enabled` | Спящих больше не обворовывают, в логе `menu: now Enabled=0 ...` |
| 9 | Вернуть галку, нажать **Save** | В логе `menu: saved ...`, в `Ini\AutoSteal.ini` `Enabled=true`, комментарии на месте |

## Offline unit test / Модульный тест без игры

`ctest --test-dir mod\build -C Release` — `AutoStealLogicTest.cpp` checks `AutoStealLogic.h`, the same code the DLL is built from.
