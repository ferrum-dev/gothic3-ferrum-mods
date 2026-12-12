# AutoLoad — tests / проверки

No offline logic to test: everything depends on the running Game.dll. Manual in game / вручную в игре:
1. Start the game: `AutoLoad.log` shows `find: LoadGame = Game.dll+0x..., file manager getter = ... (N callers)`.
2. About a second after the main menu appears the newest save loads (`LoadGame('...') -> ok in N ms`).
3. Hold Shift while the menu appears: `bypass key held - main menu stays`.
4. `Save=QuickSave` loads the quick save; a wrong name gives a logged refusal and the menu stays.
