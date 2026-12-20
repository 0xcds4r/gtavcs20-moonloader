#!/usr/bin/env bash
set -u

GAME_DIR="${GAME_DIR:-$HOME/.wine/drive_c/Games/GTAVCS20}"
WINEPREFIX="${WINEPREFIX:-$HOME/.wine}"
TMP="$(mktemp -d "${TMPDIR:-/tmp}/ml_reload.XXXXXX")"
SCRIPT="$GAME_DIR/scripts/zz_reload_smoke.lua"
MARKER="$GAME_DIR/scripts/zz_reload_smoke.marker"
LOG="$GAME_DIR/scripts/moonloader.log"
GAME_PID=""

cleanup() {
    if [ -n "$GAME_PID" ]; then
        kill "$GAME_PID" 2>/dev/null || true
        wait "$GAME_PID" 2>/dev/null || true
    fi
    rm -f "$SCRIPT" "$MARKER"
    rm -rf "$TMP"
}
trap cleanup EXIT

fail() {
    echo "FAIL: $*" >&2
    exit 1
}

[ -d "$GAME_DIR" ] || fail "game directory not found: $GAME_DIR"
rm -f "$SCRIPT" "$MARKER"

cat >"$SCRIPT" <<'LUA'
script_name("Reload Smoke")
local marker = getScriptsDirectory() .. "\\zz_reload_smoke.marker"
local hasMarker = doesFileExist(marker)

function onSystemInitialized()
    if not hasMarker then
        local f = io.open(marker, "wb")
        if f then f:write("1"); f:close() end
        print("RELOAD_SMOKE_INITIAL")
        reloadScripts()
    else
        print("RELOAD_SMOKE_RELOADED")
        os.remove(marker)
    end
end

function main()
    wait(100)
end
LUA

(
    cd "$GAME_DIR" || exit 1
    exec timeout -k 2s 20s env WINEPREFIX="$WINEPREFIX" wine gta_vcs.exe >"$TMP/game.out" 2>&1
) &
GAME_PID=$!

reloaded=0
for _ in $(seq 1 40); do
    if [ -f "$LOG" ] && grep -aq "RELOAD_SMOKE_RELOADED" "$LOG"; then
        reloaded=1
        break
    fi
    sleep 0.25
done
[ "$reloaded" = 1 ] || fail "script was not reinitialized after reloadScripts()"
grep -aq "Reloading scripts" "$LOG" || fail "missing 'Reloading scripts' log"
grep -aq "Scripts reloaded" "$LOG" || fail "missing 'Scripts reloaded' log"
grep -aq "Reload Smoke" "$LOG" || fail "script did not load"
if grep -aq "Lua error \[Reload Smoke\]\|SAFE_PATCH \[Reload Smoke\]" "$LOG"; then
    fail "reload smoke script logged an error"
fi

echo "PASS reloadScripts from onSystemInitialized"
echo "RELOAD_SMOKE_DONE"
