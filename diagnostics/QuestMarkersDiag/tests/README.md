# Тесты Script_QuestMarkersDiag.dll

## 1. Модульный тест логики (без игры)

Сборка вместе с DLL (из папки QuestMarkersDiag; `cmake` из Build Tools 2022):

```powershell
cmake --build build --config Release
```

Запуск:

```powershell
& ".\build\tests\Release\QuestMarkersDiag_LogicTest.exe"
```

или `ctest -C Release` в папке `build`. Ожидается `0 FAIL`, код выхода равен числу FAIL.

Тест проверяет `QuestMarkersDiagLogic.h` — всё, что не трогает движок. Данные взяты из `runs\run1-20261210.log`.

| Блок | Что проверяется | Какую ошибку 1.0.0 ловит |
|---|---|---|
| `SafeAppend` | обрезка, длина больше буфера, отрицательная длина, буфер 1 байт, 200 кандидатов в 2048 байт; охранная зона за буфером не тронута | запись за `szLine` после обрезанного `snprintf` |
| `CReadyGate` | мир исчез → появился; пауза потока > 3 с (быстрая загрузка) — сброс; 2,999 с — не сброс; переход `GetTickCount` через 0 | состояние не сбрасывалось при загрузке сейва |
| `CDialogClock` | диалог закончился между двумя тиками → «right after a dialog»; диалог в один кадр не теряется; `Reset` | ложное «OUTSIDE dialog» |
| `CStatusTracker` | первый раз — база, смена сообщается один раз; повтор загрузки сейва: с `Reset` 0 смен, без него (контроль) 4 | ложные смены статусов после загрузки |
| `CBreaker` | отдельные пределы для `IsAvailable` и общего числа; лог только первых N | любые исключения отключали `IsAvailable`, а сам Diag не останавливался |
| Правила | `Classify`, `SkipTurnIn`, `SkipGiver` — как в QuestMarkers 1.7 | разговоры с условием Running не учитывались; постоянные Delivery считались; у «можно взять» не было фильтра «уже сказано» |
| `AppendCandidate` | формат строки как в логах 1.0.0; подпись без координат: NPC прошёл — строка не пишется повторно, `avail`/`dead` — пишется; странное имя владельца не прячет изменение | ручная вырезка `pos=(…m` из текста |

## 2. Проверка в игре (вручную)

Положить `build\Release\Script_QuestMarkersDiag.dll` в `scripts\`, поиграть, открыть `QuestMarkersDiag.log`.

| # | Что сделать | Ожидается в логе |
|---|---|---|
| 1 | Запуск, загрузить сейв | `Script_QuestMarkersDiag 1.1.0`, `install: ok`, `world ready: … state reset, new baseline` |
| 2 | Через 10 с | `snapshot #1`, строка `READY …, talk-only …`, `exceptions so far 0` |
| 3 | Быстрая загрузка (F9) другого сейва | `game thread paused (save loaded?)` или `world ready` и **нет** пачки строк `status:` сразу после |
| 4 | Сдать квест в разговоре | `status: … during dialog` или `right after a dialog` |
| 5 | Убить цель квеста Kill без разговора | `status: … OUTSIDE dialog` — это и есть ответ на Q2 |
