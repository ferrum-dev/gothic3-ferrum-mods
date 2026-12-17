# ItemMapCPFix — tests / проверки

Automatic / автоматически: `powershell -ExecutionPolicy Bypass -File tests\Test-ItemMapCPFix.ps1 -GameDir "<Gothic 3>"`
— GUI.dll contains the exact CP 1.75 bytes the mod patches (GUI+52E6C, GUI+52E93); the DLL's imports exist.
GUI.dll содержит ровно те байты CP 1.75, которые правит мод; импорты DLL на месте.

Manual in game / вручную в игре:
1. `ItemMapCPFix.log`: `... now compares the full address (expected ... = GUI+1DC87)`.
2. Play with the U map and its marker labels for a long time: the map keeps working; `prevented a false CP match` lines may appear.
   Долго играть с картой U и подписями меток: карта не выключается; могут появляться строки `prevented a false CP match`.

## Offline unit test / Модульный тест без игры

`ctest --test-dir build -C Release` — `ItemMapCPFixLogicTest.cpp` checks `ItemMapCPFixLogic.h`, the same code the DLL is built from.
