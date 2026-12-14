# Development history / История разработки

**EN.** The author's working notes from November–December 2026, kept as they were written (in Russian).
They are not documentation: they record how each mod was researched (diagnostic DLLs, disassembly, logs),
what failed, and what was changed in the author's own game install. Personal paths are replaced with `<игра>`.

**RU.** Рабочие заметки автора за ноябрь–декабрь 2026 в том виде, в каком они велись. Это не документация, а история:
как исследовался каждый мод (диагностические DLL, дизассемблер, логи), что не сработало и что менялось в игре автора.
Личные пути заменены на `<игра>`.

| Файл | Что внутри |
|---|---|
| [DEVLOG_RU.md](DEVLOG_RU.md) | журнал разработки по датам: все моды, вылеты, проверки в игре |
| [GAME_CHANGES_RU.md](GAME_CHANGES_RU.md) | сводка изменений в установленной игре (ini, архивы, патчи) |
| [QuestMarkers-commits.txt](QuestMarkers-commits.txt) | история коммитов QuestMarkers из локального репозитория автора |
| [research/QuestMarkers-research_RU.md](research/QuestMarkers-research_RU.md) | разведка перед QuestMarkers: как устроены квесты и диалоги в данных игры |
| [research/gear-research/](research/gear-research) | скрипты Python: чтение архивов игры и сохранений (`.g3savcpxdat`), поиск оружия, брони и рецептов; итог — `report.md` |

Скрипты `gear-research` ждут игру в `C:/Games/Gothic 3/` и промежуточные файлы (`*.pkl`), которых в репозитории
нет: они строятся из данных игры.
