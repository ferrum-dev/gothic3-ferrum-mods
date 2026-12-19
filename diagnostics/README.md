# Diagnostic mods / Диагностические моды

**EN.** Research DLLs used while hunting bugs. They only write a log and change nothing in the game (ItemMapDiag 1.3
places a 7-byte jump in memory to observe a Community Patch hook; no file is changed). No releases, not supported. Diagnostic DLLs that belong to a
single mod live next to it: `EscEndDialog\diag`, `QuickSleep\diag`, `DialogHotkeys\diag`.
**Do not install ItemMapDiag 1.3 together with ItemMapCPFix**: both patch GUI.dll+52E6C after checking its bytes, so
the one loaded second stays off. Install ItemMapCPFix alone.

**RU.** Исследовательские DLL для поиска ошибок. Только пишут лог и ничего в игре не меняют (ItemMapDiag 1.3 ставит в памяти
переход на 7 байт, чтобы наблюдать вставку Community Patch; файлы не меняются). Релизов нет, поддержки нет. Диагностика, относящаяся к одному моду,
лежит рядом с ним: `EscEndDialog\diag`, `QuickSleep\diag`, `DialogHotkeys\diag`.
**Не ставить ItemMapDiag 1.3 вместе с ItemMapCPFix**: оба меняют GUI.dll+52E6C, предварительно сверив байты, поэтому тот,
что загрузится вторым, не включится. Ставить только ItemMapCPFix.

| Мод | Зачем |
|---|---|
| [ItemMapDiag](ItemMapDiag) | почему карта ItemMap (U) перестаёт открываться: логирует исключения в OnPaint, адресное пространство; `tools\MemMap.ps1` — карта памяти процесса игры. Итог — мод `ItemMapCPFix` |
| [QuestMarkersDiag](QuestMarkersDiag) | разведка перед QuestMarkers: какие квесты, NPC и реплики доступны во время игры. Есть офлайн-тест логики (`tests\`) |

Сборка такая же, как у модов (сначала `tools\get-sdk.ps1`):

```powershell
cmake -S diagnostics\QuestMarkersDiag -B diagnostics\QuestMarkersDiag\build -A Win32
cmake --build diagnostics\QuestMarkersDiag\build --config Release
```
