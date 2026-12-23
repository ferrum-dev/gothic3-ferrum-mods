# AlwaysSteal — проверка

Автотест: `ctest --test-dir build -C Release` (логика поиска сигнатуры и, при заданном `G3_GAME_DIR`, реальная `Script_Game.dll`).

Вручную в игре (1.0.1 проверена автором 19 декабря 2026): в `AlwaysSteal.log` строка `jle -> jmp ... pickpocketing now always succeeds` (или `already jmp`, если DLL пропатчена файлом). Обворовать NPC высокого уровня при низком Воровстве — кража удаётся каждый раз.
