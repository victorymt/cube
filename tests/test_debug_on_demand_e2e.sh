#!/usr/bin/env bash
set -euo pipefail

binary=$(realpath "${1:-build/normal/voxelcraft}")
command_timeout=${E2E_GRAPHICS_COMMAND_TIMEOUT:-120}
runtime=$(mktemp -d "${TMPDIR:-/tmp}/voxelcraft-on-demand.XXXXXX")
ln -s "$PWD/assets" "$runtime/assets"
debug_protocol_log=$runtime/replies.log
source tests/debug_stdin_protocol.sh

cat >"$runtime/start.dsl" <<'DSL'
assert debug.frame == 1 && render.window_isolated
terrain flat
start
wait until game.screen == "playing" timeout 1800
stream wait 1200
screenshot
DSL

coproc VIEW {
    cd "$runtime"
    exec "$binary" --debug-stdin --debug-on-demand --debug-script start.dsl \
        --debug-resolution 640x480 2>&1
}
game_pid=$VIEW_PID
exec {game_output}<&"${VIEW[0]}"
exec {game_input}>&"${VIEW[1]}"
cleanup() {
    local result=$?
    if kill -0 "$game_pid" 2>/dev/null; then
        kill "$game_pid" || true
        wait "$game_pid" || true
    fi
    if ((result == 0)) && [[ ${E2E_KEEP_ARTIFACTS:-0} != 1 ]]; then
        rm -rf "$runtime"
    else
        echo "On-demand artifacts $runtime" >&2
    fi
}
trap cleanup EXIT
read_capture() {
    wait_for_reply '^DEBUG_CONTROL screenshot scheduled$'
    wait_for_reply '^DEBUG_CONTROL capture ok png=([^ ]+) report=([^ ]+)$'
    [[ -s "$runtime/${BASH_REMATCH[1]}" && -s "$runtime/${BASH_REMATCH[2]}" ]]
    local report="$runtime/${BASH_REMATCH[2]}"
    tick=$(sed -n 's/^capture.simulation_tick=//p' "$report")
    frame=$(sed -n 's/^capture.frame_id=//p' "$report")
    [[ -n $tick && -n $frame ]]
    wait_for_reply "^DEBUG_SCRIPT complete source=$1$"
}

wait_for_reply '^DEBUG_CONTROL ready '
wait_for_reply '^DEBUG_CONTROL stream wait result=settled '
read_capture start.dsl
first_tick=$tick
first_frame=$frame
# Leave stdin connected but idle and then supply an incomplete line.
sleep 2
printf 'scree' >&"$game_input"
sleep 0.2
printf 'nshot\n' >&"$game_input"
read_capture stdin
((frame == first_frame + 2 && tick == first_tick + 2))

send_command status
wait_for_reply '^DEBUG_CONTROL status .* debug_frame=([0-9]+) '
previous=${BASH_REMATCH[1]}
wait_for_reply '^DEBUG_SCRIPT complete source=stdin$'
sleep 0.3
send_command status
wait_for_reply '^DEBUG_CONTROL status .* debug_frame=([0-9]+) '
((BASH_REMATCH[1] == previous + 2))
wait_for_reply '^DEBUG_SCRIPT complete source=stdin$'

# Completing an open block may put multiple lines in the same pipe read.
printf 'repeat 1 {\n' >&"$game_input"
sleep 0.3
printf 'assert debug.frame == %d\nwait frames 3\nscreenshot\n}\n' "$((previous + 5))" >&"$game_input"
read_capture stdin
((frame == previous + 10))
send_command 'assert false'
wait_for_reply '^DEBUG_SCRIPT error source=stdin .*code=assertion '
send_command 'exit 7'
wait_for_reply '^DEBUG_SCRIPT exit code=7$'
rc=0
wait "$game_pid" || rc=$?
((rc == 7))
echo 'On-demand script, idle frames, pipe fragments, captures and recovery passed'
