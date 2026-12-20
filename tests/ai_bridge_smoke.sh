#!/usr/bin/env bash
set -u

GAME_DIR="${GAME_DIR:-$HOME/.wine/drive_c/Games/GTAVCS20}"
WINEPREFIX="${WINEPREFIX:-$HOME/.wine}"
PORT="${MOONLOADER_AI_PORT:-38765}"
BASE="http://127.0.0.1:${PORT}"
TMP="$(mktemp -d "${TMPDIR:-/tmp}/ml_bridge.XXXXXX")"
GAME_PID=""

cleanup() {
    if [ -n "$GAME_PID" ]; then
        kill "$GAME_PID" 2>/dev/null || true
        wait "$GAME_PID" 2>/dev/null || true
    fi
    rm -rf "$TMP"
}
trap cleanup EXIT

fail() {
    echo "FAIL: $*" >&2
    exit 1
}

command -v curl >/dev/null 2>&1 || fail "curl is required"
[ -d "$GAME_DIR" ] || fail "game directory not found: $GAME_DIR"
if curl -s --max-time 1 "$BASE/api/status" >/dev/null 2>&1; then
    fail "AI bridge is already listening on port $PORT"
fi

(
    cd "$GAME_DIR" || exit 1
    exec timeout -k 2s 25s env WINEPREFIX="$WINEPREFIX" MOONLOADER_AI_AUTOSTART=1 \
        MOONLOADER_AI_PORT="$PORT" wine gta_vcs.exe >"$TMP/game.out" 2>&1
) &
GAME_PID=$!

ready=0
for _ in $(seq 1 80); do
    if curl -s --max-time 1 "$BASE/api/status" >"$TMP/status.json"; then
        ready=1
        break
    fi
    sleep 0.25
done
[ "$ready" = 1 ] || fail "AI bridge did not start on port $PORT"
grep -q '"ok":true' "$TMP/status.json" || fail "status: missing ok:true"
grep -q '"scm_available":true' "$TMP/status.json" || fail "status: SCM not available"
echo "PASS status"

# Give autoload a moment to load the save before screenshot/tests.
sleep 5
curl -s --max-time 3 "$BASE/api/status" >"$TMP/status2.json"
grep -q '"player_available":true' "$TMP/status2.json" || fail "status after load: player unavailable"
echo "PASS status after load"

curl -s --max-time 3 -X POST --data-binary 'return 1+2' "$BASE/api/lua" >"$TMP/lua.json"
grep -q '"ok":true' "$TMP/lua.json" && grep -q '"output":"3"' "$TMP/lua.json" || fail "POST /api/lua"
echo "PASS lua"

curl -s --max-time 3 -X POST --data-binary 'version' "$BASE/api/console/exec" >"$TMP/console.json"
grep -q '"ok":true' "$TMP/console.json" && grep -q 'MoonLoader:' "$TMP/console.json" || fail "POST /api/console/exec"
echo "PASS console exec"

curl -s --max-time 3 "$BASE/api/scm/search?q=driveby" >"$TMP/scm.json"
grep -q '"ok":true' "$TMP/scm.json" && grep -q 'set_char_driveby_mode' "$TMP/scm.json" || fail "GET /api/scm/search"
echo "PASS scm search"

printf 'script_name("Bridge Smoke")\nfunction main()\nend\n' >"$TMP/script.lua"
curl -s --max-time 3 -X PUT --data-binary @"$TMP/script.lua" \
    "$BASE/api/scripts/write?path=zz_bridge_smoke.lua&reload=1" >"$TMP/write.json"
grep -q '"ok":true' "$TMP/write.json" || fail "PUT /api/scripts/write"
curl -s --max-time 3 "$BASE/api/scripts/read?path=zz_bridge_smoke.lua" >"$TMP/read.txt"
grep -q 'Bridge Smoke' "$TMP/read.txt" || fail "GET /api/scripts/read"
curl -s --max-time 3 -X POST "$BASE/api/scripts/delete?path=zz_bridge_smoke.lua" >"$TMP/delete.json"
grep -q '"ok":true' "$TMP/delete.json" || fail "POST /api/scripts/delete"
[ ! -e "$GAME_DIR/scripts/zz_bridge_smoke.lua" ] || fail "script delete left file on disk"
echo "PASS scripts write/read/delete"

curl -s --max-time 3 -X POST "$BASE/api/console/open" >"$TMP/console_open.json"
grep -q '"ok":true' "$TMP/console_open.json" || fail "POST /api/console/open"
curl -s --max-time 3 "$BASE/api/status" >"$TMP/status_open.json"
grep -q '"console_open":true' "$TMP/status_open.json" || fail "console_open did not become true"
curl -s --max-time 3 -X POST "$BASE/api/console/close" >"$TMP/console_close.json"
grep -q '"ok":true' "$TMP/console_close.json" || fail "POST /api/console/close"
curl -s --max-time 3 "$BASE/api/status" >"$TMP/status_closed.json"
grep -q '"console_open":false' "$TMP/status_closed.json" || fail "console_open did not become false"
echo "PASS console open/close"

curl -s --max-time 5 "$BASE/api/screenshot" -o "$TMP/shot.png" || fail "GET /api/screenshot"
size=$(wc -c <"$TMP/shot.png")
[ "$size" -gt 1000 ] || fail "screenshot too small: $size bytes"
magic=$(head -c 8 "$TMP/shot.png" | od -An -tx1 | tr -d ' \n')
[ "$magic" = "89504e470d0a1a0a" ] || fail "screenshot is not a PNG (magic=$magic)"
echo "PASS screenshot ($size bytes)"

curl -s --max-time 3 "$BASE/api/log?lines=20" >"$TMP/log.txt"
grep -Eq '\[20[0-9][0-9]-[0-9][0-9]-[0-9][0-9]' "$TMP/log.txt" || fail "GET /api/log"
echo "PASS log"

echo "AI_BRIDGE_SMOKE_DONE"
