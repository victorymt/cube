#!/usr/bin/env bash
set -euo pipefail

binary=$(realpath "${1:-build/normal/voxelcraft}")
options=("${@:2}")
if (( ${#options[@]} )) && [[ ${options[*]} != --debug-idle-png ]]; then
    echo 'Usage: test_debug_on_demand_e2e.sh [binary [--debug-idle-png]]' >&2
    exit 2
fi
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
        --debug-resolution 640x480 "${options[@]}" 2>&1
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

# Never skip a premature CPU handoff, duplicate capture or terminal reply.
expect_capture_event() {
    wait_for_reply '^(DEBUG_CONTROL (screenshot|capture|stopped)|DEBUG_SCRIPT (complete|error|exit))'
    if ! [[ $matched_line =~ $1 ]]; then
        debug_protocol_diagnostic "expected $1 but received $matched_line"
        return 1
    fi
}

read_saved_frame() {
    expect_capture_event '^DEBUG_CONTROL capture ok png=(screenshots/voxelcraft_[0-9_]+\.png) report=([^ ]+)$'
    local image=${BASH_REMATCH[1]} report=${BASH_REMATCH[2]}
    [[ $report == "${image%.png}.txt" && -s "$runtime/$image" && -s "$runtime/$report" ]]
    [[ -z ${2:-} || $image == "$2" ]]
    read -r frame tick prepare < <(awk -F= -v image="$image" -v source="$1" '
        { value[$1] = $2 }
        END {
            if (value["image.path"] != image) exit 1
            split("render readback encode write", stages, " ")
            for (i in stages)
                if (value["capture." stages[i] "_ms"] !~ /^[0-9]+[.][0-9]+$/) exit 1
            if ((source == "stdin") != ("capture.prepare_ms" in value)) exit 1
            t = value["capture.prepare_ms"]
            if (source == "stdin" && (t !~ /^[0-9]+[.][0-9]+$/ || t <= 0)) exit 1
            print value["capture.frame_id"], value["capture.simulation_tick"], t + 0
        }' "$runtime/$report")
    [[ $frame =~ ^[0-9]+$ && $tick =~ ^[0-9]+$ ]]
}

read_capture() {
    expect_capture_event '^DEBUG_CONTROL screenshot scheduled$'
    read_saved_frame "$1"
    expect_capture_event "^DEBUG_SCRIPT complete source=$1$"
}

wait_for_reply '^DEBUG_CONTROL ready '
wait_for_reply '^DEBUG_CONTROL stream wait result=settled '
read_capture start.dsl
first_tick=$tick
first_frame=$frame
if (( ${#options[@]} )); then
    # Starting another shot flushes the first one under the lease. Only the
    # final shot may release it, after the last frame of the completed block.
    send_command $'repeat 1 {\nscreenshot\nscreenshot\n}'
    expect_capture_event '^DEBUG_CONTROL screenshot scheduled$'
    expect_capture_event '^DEBUG_CONTROL screenshot scheduled$'
    read_saved_frame stdin
    ((frame == first_frame + 3 && tick == first_tick + 3))
    first_prepare=$prepare
    expect_capture_event '^DEBUG_SCRIPT complete source=stdin$'
    expect_capture_event '^DEBUG_CONTROL capture cpu png=([^ ]+)$'
    read_saved_frame stdin "${BASH_REMATCH[1]}"
    ((frame == first_frame + 4 && tick == first_tick + 4))
    awk -v a="$first_prepare" -v b="$prepare" 'BEGIN { exit !(b > a) }'

    # Exit is top-level only. Queue it in the same write as the failed block.
    printf 'repeat 1 {\nscreenshot\nassert false\n}\nexit 7\n' >&"$game_input"
    expect_capture_event '^DEBUG_CONTROL screenshot scheduled$'
    read_saved_frame stdin
    ((frame == first_frame + 7 && tick == first_tick + 7))
    expect_capture_event '^DEBUG_SCRIPT error source=stdin .*code=assertion '
    expect_capture_event '^DEBUG_SCRIPT exit code=7$'
    expect_capture_event '^DEBUG_CONTROL stopped$'
    rc=0
    wait "$game_pid" || rc=$?
    ((rc == 7))
    echo 'Idle PNG handoff, capture order, frozen reports and error cleanup passed'
    exit 0
fi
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
