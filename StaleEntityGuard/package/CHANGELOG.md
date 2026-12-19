# Changelog / История изменений

## 1.4.1 — 2026-12-19
- Proxy guard: a cached pointer below 64 KB (never a valid entity) goes to the protected check instead of being read directly, so even such a value can no longer crash inside the guard. The guard code (StaleEntityGuardProxyStub.h) is now run by the unit test on fake entities. Unit tests: 58 checks.
  Защита прокси: сохранённый указатель ниже 64 КБ (такой сущности быть не может) уходит в защищённую проверку, а не читается напрямую, так что и такое значение больше не уронит игру внутри защиты. Код защиты (StaleEntityGuardProxyStub.h) теперь запускается автотестом на поддельных сущностях. Автотесты: 58 проверок.

## 1.4.0 — 2026-12-11
- Proxy guard: eCEntityProxy::GetEntity (Engine.dll) returns NULL for a deleted entity instead of its stale pointer — the root cause of the focus/HUD crashes. Checked in game: thousands of stale requests nulled while a dead ghost was focused, no crash.
  Защита прокси: eCEntityProxy::GetEntity (Engine.dll) возвращает NULL для удалённой сущности вместо устаревшего указателя — первопричина вылетов фокуса/HUD. Проверено в игре: тысячи запросов к мёртвому призраку в фокусе обнулены, вылета нет.

## 1.3.0 — 2026-12-11
- Aim guard: a projectile aimed at a deleted target uses the engine's own "no visual" path.
  Защита прицеливания: снаряд, нацеленный на удалённую цель, идёт по штатному пути «нет модели».

## 1.2.0 — 2026-12-11
- Inline guard in Script.dll Entity::AttachTo: covers every caller (focus, scripts of all mods), not only Script_Game.dll.
  Защита внутри Script.dll Entity::AttachTo: действует для всех вызывающих (фокус, скрипты всех модов), а не только Script_Game.dll.

## 1.1.0 — 2026-12-07
- Regen guard: Community Patch potion regeneration no longer calls SetValue on a broken attribute.
  Защита регенерации: постепенная регенерация зелий Community Patch больше не вызывает SetValue на испорченном атрибуте.

## 1.0.0 — 2026-12-07
- First version: Script_Game.dll's import of Entity::AttachTo checks the entity (combat crash in GetCombatMoveLength).
  Первая версия: импорт Entity::AttachTo в Script_Game.dll проверяет сущность (вылет в бою в GetCombatMoveLength).
