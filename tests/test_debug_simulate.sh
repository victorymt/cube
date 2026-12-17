#!/usr/bin/env bash
# Exercise the real simulation path with no display or graphics session.
set -euo pipefail

binary=$(realpath "${1:-build/normal/voxelcraft}")
runtime=$(mktemp -d "${TMPDIR:-/tmp}/voxelcraft-simulate.XXXXXX")
ln -s "$PWD/assets" "$runtime/assets"
cd "$runtime"
cleanup() {
    local result=$?
    if ((result == 0)) && [[ ${E2E_KEEP_ARTIFACTS:-0} != 1 ]]; then
        rm -rf "$runtime"
    else
        echo "Simulation artifacts $runtime" >&2
        if ((result != 0)); then tail -n 20 ./*.log >&2; fi
    fi
}
trap cleanup EXIT
unset DISPLAY WAYLAND_DISPLAY
export XDG_RUNTIME_DIR="$runtime"

run_simulation() {
    local label=$1 expected=$2 result=0
    shift 2
    timeout 90 "$binary" --debug-simulate --chunk-workers 1 "$@" \
        >"$label.log" 2>&1 || result=$?
    if ((result != expected)); then
        echo "$label expected exit $expected, got $result" >&2
        return 1
    fi
    grep -qx 'GAME_WINDOW mode=simulate backend=none framebuffer=0x0 renderer=none' "$label.log"
    grep -q '^DEBUG_CONTROL ready .* simulate=1$' "$label.log"
    grep -Eq '^GAME_SIMULATE stopped frames=[0-9]+ ticks=[0-9]+( |$)' "$label.log"
    grep -qx 'DEBUG_CONTROL stopped' "$label.log"
}

# Leave enough space for startup and diagnostics, then fail during a frame.
# Preserve the script result when it already requested a nonzero exit.
for code in 0 7; do
    printf 'terrain flat\nstart\nwait until debug.simulation_tick >= 6 timeout 600\nexit %d\n' "$code" >trace.dsl
    (
        trap '' XFSZ
        ulimit -f 8
        run_simulation "trace-$code" "$((code == 0 ? 1 : code))" \
            --debug-script trace.dsl --debug-trace "trace-$code.jsonl" --debug-trace-frames
    )
    grep -q '^Debug trace write failed for ' "trace-$code.log"
    grep -qx "DEBUG_SCRIPT exit code=$code" "trace-$code.log"
done

cat >startup.dsl <<'DSL'
assert debug.frame == 1 && debug.simulate && debug.simulation_tick == 0
status
terrain flat
start
wait until game.screen == "playing" timeout 1800
pause on
let frozen = debug.simulation_tick
stream wait 1800
assert stream.surface_ready && stream.audit_complete
assert debug.simulation_tick == frozen && game.paused
pause off
wait until debug.simulation_tick > frozen timeout 30
ui key 0
input scripted
assert !player.manual_input
status
DSL
run_simulation resident 7 --debug-stdin --debug-on-demand --debug-script startup.dsl <<'DSL'
assert debug.simulation_tick > frozen
stream wait 1
status
exit 7
DSL
grep -q '^DEBUG_CONTROL status screen=start .* simulate=1 simulation_tick=0 ' resident.log
grep -q '^DEBUG_CONTROL status screen=playing .* simulate=1 simulation_tick=' resident.log
grep -q '^DEBUG_SCRIPT complete source=startup.dsl$' resident.log
grep -q '^DEBUG_CONTROL stream wait result=settled .*scope=terrain missing_surface_chunks=0$' resident.log
grep -q '^DEBUG_CONTROL stream wait result=timeout .*scope=terrain ' resident.log
grep -q '^DEBUG_SCRIPT error source=stdin .* code=timeout ' resident.log
[[ $(grep -c '^DEBUG_SCRIPT error ' resident.log) == 1 ]]
grep -q '^DEBUG_SCRIPT exit code=7$' resident.log

# Rejected gameplay commands must stop a file before its trailing exit.
reject_command() {
    local name=$1 command=$2 reason=$3
    printf 'terrain flat\nstart\nwait until game.screen == "playing" timeout 1800\n%s\nstatus\nexit 0\n' \
        "$command" >"$name.dsl"
    run_simulation "$name" 3 --debug-script "$name.dsl"
    grep -q "^DEBUG_SCRIPT error source=$name.dsl line=4 .*code=callback .*$reason" "$name.log"
    if grep -Eq '^DEBUG_CONTROL status |^DEBUG_SCRIPT (complete|exit) ' "$name.log"; then
        echo "$name continued after a failed command" >&2
        return 1
    fi
}
reject_command seed 'world seed 1234' already_playing
reject_command monument 'look monument ring 7 0 0 0' look_monument_unavailable_site
reject_command missing load load_failed
grep -q '^DEBUG_CONTROL load result=Load failed: ' missing.log

# A failed interactive load must leave the next stdin block usable.
run_simulation recovery 0 --debug-stdin --debug-on-demand <<'DSL'
world seed 1234
terrain flat
start
wait until game.screen == "playing" timeout 1800
load
assert world.seed == 1234
save
load
assert world.seed == 1234
exit 0
DSL
[[ $(grep -c '^DEBUG_SCRIPT error ' recovery.log) == 1 ]]
grep -q '^DEBUG_SCRIPT error source=stdin .*code=callback .*load_failed$' recovery.log
grep -q '^DEBUG_CONTROL load result=Loaded ' recovery.log

# A failed file aborts even with a trailing exit. Waiting for a render
# field must fail immediately, without consuming its frame timeout.
printf 'screenshot\nexit 0\n' >capture.dsl
run_simulation capture 3 --debug-script capture.dsl
grep -q '^DEBUG_SCRIPT error source=capture.dsl line=1 .*code=callback .*renderer_unavailable .*screenshot' capture.log
printf 'wait until render.vsync timeout 3600\n' >read.dsl
run_simulation read 3 --debug-script read.dsl
grep -q '^DEBUG_SCRIPT error source=read.dsl line=1 .*code=callback .*renderer_unavailable .*render.vsync' read.log

# Route real key events through the start and pause menus. An Escape that
# completes a landing must not also open the pause menu in the same frame.
cat >keys.dsl <<'DSL'
terrain flat
ui key enter
wait until game.screen == "playing" timeout 12
wait until debug.simulation_tick > 2 timeout 1800
ui key t
assert scope.active
ui key escape
assert game.paused && !scope.active
let held = debug.simulation_tick
wait frames 2
assert debug.simulation_tick == held
ui key enter
assert !game.paused && debug.simulation_tick > held
ui key escape
assert game.paused
ui key escape
assert !game.paused
fly on
teleport 0.5 399999 0.5 0 -1.45
stream wait 1800
ship begin
ship input 0 0 1 120
wait until world.dimension == "space" timeout 180
ui key e
wait frames 8
assert world.dimension == "space" && ship.driving
ui key escape
wait until world.dimension == "home" timeout 12
assert !game.paused && ship.driving && player.position.y == 396000
exit 0
DSL
run_simulation keys 0 --debug-script keys.dsl
grep -qx 'DEBUG_SCRIPT exit code=0' keys.log

run_simulation rejected 3 --debug-stdin --debug-on-demand <<'DSL'
input manual
render shader export
stream profile
stream audit 1
ui click 0 0
photo on
inventory open
assert stream.cube.visual_ready
assert interaction.mouse_left_mesh_ready
assert ui.screen_width > 0
status
ui key f2
terrain flat
start
ui key i
ui key m
pause on
ui key minus
assert game.paused
DSL
[[ $(grep -c '^DEBUG_SCRIPT error .*code=callback .*renderer_unavailable' rejected.log) == 9 ]]
[[ $(grep -c '^DEBUG_SCRIPT error .*code=callback .*simulation_key_unavailable' rejected.log) == 4 ]]
[[ $(grep -c '^DEBUG_SCRIPT error ' rejected.log) == 14 ]]
[[ $(grep -c '^DEBUG_CONTROL ui key scheduled' rejected.log) == 0 ]]
grep -q '^DEBUG_SCRIPT error .*physical_input_unavailable' rejected.log
grep -q '^DEBUG_CONTROL status screen=start .* simulate=1 ' rejected.log
printf 'assert debug.simulate' | run_simulation eof 0 --debug-stdin --debug-on-demand
grep -q '^DEBUG_SCRIPT complete source=stdin$' eof.log
printf 'repeat 1 {\n' | run_simulation unfinished 3 --debug-stdin
grep -q 'unterminated stdin DSL block' unfinished.log
[[ ! -e world.frag && ! -e water.frag && ! -e screenshots && ! -e scene-perf.keyvalue ]]
if grep -Eq 'DEBUG_CONTROL screenshot scheduled|DEBUG_CONTROL capture |GAME_WINDOW mode=(hidden|visible)' ./*.log; then
    echo 'Unexpected graphical operation in simulation mode' >&2
    exit 1
fi
echo 'Windowless DSL, terrain waits, rejected rendering and stdin recovery passed'
