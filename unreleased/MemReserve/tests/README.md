# MemReserve — tests / проверки

## Offline unit test / Модульный тест без игры

`ctest --test-dir build -C Release` — `MemReserveLogicTest.cpp` checks `MemReserveLogic.h`, the same code the DLL is built from.

In game / в игре: `MemReserve.log` shows `reserve taken (at start)` and `SharedBase.dll ... redirected`.
