# MoonLoader tests

All tests are self-cleaning: temporary scripts/markers and the test save slot `GTAVCSsf8.b` (slot 7) are removed, and `GTAVCSsf1.b` is never touched.

## Automated tests

- `api_smoke.lua` — main in-game API smoke test (copy to `<game>/scripts/zz_api_test.lua`, start the game, wait for `API_TEST_DONE errors=0` in `scripts/moonloader.log`, then remove the copied file). Covers metadata, events, script management, SCM, memory, hooks, ImGui, entities, pools, save slots and gameplay events.
- `reload_smoke.sh` — Linux/Wine: starts the game with a temporary script calling `reloadScripts()` from `onSystemInitialized` and verifies `RELOAD_SMOKE_DONE`.
- `ai_bridge_smoke.sh` — Linux/Wine: starts the game with `MOONLOADER_AI_AUTOSTART=1` and verifies the HTTP AI Bridge endpoints (status, Lua, console, SCM search, script write/read/delete, console open/close, screenshot, log).
- `events_observer.lua` — manual observer for `onScriptLoad/Terminate/Reload`, system/message events, lifecycle events, `onQuitGame` and `onWindowMessage`. Copy to `scripts/`, temporarily move `autoload.lua` away, then manually start a new game / load / save to free slot 7 and inspect `EVENT ...` lines in `moonloader.log`.

## Windows (native) — manual verification

These scripts were written for native Windows but could not be executed in the Linux/Wine development environment:

- `windows_smoke.ps1` / `windows_smoke.cmd` — copies `api_smoke.lua` to `<game>/scripts/zz_api_test.lua`, launches `gta_vcs.exe`, waits for `API_TEST_DONE`, checks for failures and cleans up.
- Repository root `install.ps1` / `install.cmd` — installs `moonloader.dll` into `<game>/plugins`, creates `scripts`, copies examples and loader audio DLLs if present.

Run on Windows:

```bat
install.cmd
tests\windows_smoke.cmd
```

Expected output: `API_TEST_DONE errors=0` and `WINDOWS_SMOKE_DONE`.

## Runtime caveats

- Verified in-game: `onLoadGame`, `onStartNewGame`, `onSaveGame(7)`, `onQuitGame` (graceful taskkill), `onWindowMessage`, `onScriptLoad`, `onExitScript`, `onScriptTerminate`, `onScriptReload`, `onPedKilled`, `onVehicleDestroyed`, `onMissionPassed`.
- Not yet reproduced in an automated run: `onWeaponFired` (needs actual weapon fire) and `onPlayerWasted` / `onPlayerRespawn` (needs real player death; scripted `setHealth(0)` did not kill the test player in the saved session). Manual verification: run a script that prints in these handlers and fire a weapon / die in game.
- Local `make` / `make install` was used only to compile and run the in-game tests; no release build, tag or push was done for the local feature commits.
