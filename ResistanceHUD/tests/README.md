# ResistanceHUD — tests / проверки

Automatic / автоматически: `ctest -C Release` in `mod\build` (ResistanceHudLogic.h: level decoding, column order, texts).

Manual in game / вручную в игре:
1. Log at start: `lookup: found at Script_NewBalance.dll+0x...`, `install: ok`.
2. Focus a golem: the line shows Blunt x1.5 and Edge immune (green / red).
3. Focus a townsman without role: no line (or "Standard resistances" with ShowNormal=true).
4. ShowMode=hold: the line only while ShowKey is held; toggle: the key switches it.
5. F10 page ResistanceHUD: changes work at once, Save writes Ini\ResistanceHUD.ini.
