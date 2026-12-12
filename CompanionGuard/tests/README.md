# CompanionGuard — проверки

Автоматически: `ctest -C Release` в `mod\build` (CompanionGuardLogic.h, 25 проверок), импорты DLL сверяются с DLL игры.

Вручную в игре (офлайн не проверить):
1. В логе при старте: `damage: ... patched`, `immortal: CanBeKilled / IsDeadlyDamage / PSRoutine::SetTask / Entity::Kill hooked`.
2. Для каждого спутника: строка `party: member <имя>, type N <тип> -> protected/not protected`.
3. Бой с сильными монстрами: смертельный удар → `guard: <имя> - ...`, затем `knocked out` и после боя `got up`.
4. Если кто-то со спутником всё же умер: строка `guard: NOT PROTECTED <имя> died ...` — по ней видно тип.
