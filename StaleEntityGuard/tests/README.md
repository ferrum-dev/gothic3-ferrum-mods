# StaleEntityGuard — проверка

Автотест: `ctest --test-dir build -C Release` (StaleEntityGuardLogicTest + байты установленного Script.dll). С 1.4.1 тест запускает и сам код защиты 5 (`StaleEntityGuardProxyStub.h`) на поддельных сущностях.

Вручную в игре (защита сущностей сработала в игре 11 декабря 2026 на 1.4.0; 1.4.1: установка всех пяти защит проверена 19 декабря 2026):
1. Запустить игру — в `StaleEntityGuard.log` строка `inline guard: Script.dll Entity::AttachTo (Script.dll+13E80) now checks every entity`.
2. Нордмар, запад, защитный круг: убить призраков, держа их в фокусе. Игра не вылетает.
3. Если в логе появилось `prevented a crash ... via Script.dll, stack: ...` — первым в списке стоит мод/функция, запросившая мёртвую сущность.
4. (1.3.0) В логе строка `aim guard: projectile aiming (Game.dll+151E70) now checks the target's visual`. Бой с призраками магией/луком — при срабатывании `prevented a crash: projectile aimed at a deleted target`.
