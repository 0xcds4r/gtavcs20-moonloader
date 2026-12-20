# MoonLoader tests

All tests are self-cleaning: temporary scripts/markers and the test save slot `GTAVCSsf8.b` (slot 7) are removed, and `GTAVCSsf1.b` is never touched.

## Automated tests

- `api_smoke.lua` — main in-game API smoke test (copy to `<game>/scripts/zz_api_test.lua`, start the game, wait for `API_TEST_DONE errors=0` in `scripts/moonloader.log`, then remove the copied file). Covers metadata, events, script management, SCM, memory, hooks, ImGui, entities, pools, save slots and gameplay events.
- `reload_smoke.sh` — Linux/Wine: starts the game with a temporary script calling `reloadScripts()` from `onSystemInitialized` and verifies `RELOAD_SMOKE_DONE`.
- `ai_bridge_smoke.sh` — Linux/Wine: starts the game with `MOONLOADER_AI_AUTOSTART=1` and verifies the HTTP AI Bridge endpoints (status, Lua, console, SCM search, script write/read/delete, console open/close, screenshot, log).
- `perf_bench.lua` — in-game benchmark of `Tick`, gameplay poll and SCM call timings: measures 5 seconds idle, then 5 seconds with 5 tracked peds and 10 tracked vehicles, printing `PERF idle ...`, `PERF tracked ...`, `PERF_BENCH_DONE`. Copy to `<game>/scripts/zz_perf_bench.lua` and inspect `moonloader.log`.
- `events_observer.lua` — manual observer for `onScriptLoad/Terminate/Reload`, system/message events, lifecycle events, `onQuitGame` and `onWindowMessage`. Copy to `scripts/`, temporarily move `autoload.lua` away, then manually start a new game / load / save to free slot 7 and inspect `EVENT ...` lines in `moonloader.log`.

## Windows (native) — manual verification

These scripts were written for native Windows but could not be executed in the Linux/Wine development environment:

- `windows_smoke.ps1` / `windows_smoke.cmd` — copies `api_smoke.lua` to `<game>/scripts/zz_api_test.lua`, backs up the previous `moonloader.log` to `moonloader.log.prev`, launches `gta_vcs.exe`, waits for `API_TEST_DONE errors=0`, checks for failures and cleans up.
- Repository root `install.ps1` / `install.cmd` — installs `moonloader.dll` into `<game>/plugins`, creates `scripts`, copies `example.lua` and loader audio DLLs if present.

Run on Windows:

```bat
install.cmd
tests\windows_smoke.cmd
```

Expected output: `API_TEST_DONE errors=0` and `WINDOWS_SMOKE_DONE`.

## Runtime caveats

- Verified in-game: `onLoadGame`, `onStartNewGame`, `onSaveGame` (manual menu save, 0-based slot 6 / 7th menu slot), `onQuitGame` (both menu quit and graceful taskkill), `onWindowMessage`, `onScriptLoad`, `onExitScript`, `onScriptTerminate`, `onScriptReload`, `onPedKilled`, `onVehicleDestroyed`, `onMissionPassed`.
- Manually verified with `tests/manual_events.lua`: `onWeaponFired` (weapon 22 ammo decrements) and `onPlayerWasted` / `onPlayerRespawn` (real player death and respawn).
- Local `make` / `make install` was used only to compile and run the in-game tests; no release build, tag or push was done for the local feature commits.

## Performance notes (measured in Wine)

Baseline before 0.11 perf work (5 s windows): idle — 92 SCM calls, `Tick` avg 1.8 ms, poll avg ~28 ms per actual poll; with 1 tracked ped — 188 SCM calls, `Tick` avg 5.1 ms (worker busy >50%). After switching health/existence checks to direct memory reads (ped health `+0x46C`, vehicle health `+0x2B8`, pool flags for existence): idle — 46 SCM calls (only `is_char_shooting`), `Tick` avg 1.08 ms; with 5 tracked peds + 6 tracked vehicles — still 47 SCM calls, `Tick` avg 1.095 ms. Tracked entities no longer add SCM calls.
