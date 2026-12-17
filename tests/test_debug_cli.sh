#!/usr/bin/env bash

set -euo pipefail

game_binary=${1:-build/normal/voxelcraft}
if [[ ! -x "$game_binary" ]]; then
    echo "game binary is not executable: $game_binary" >&2
    exit 2
fi
game_binary=$(realpath "$game_binary")

runtime_dir=$(mktemp -d "${TMPDIR:-/tmp}/voxelcraft-cli.XXXXXX")
trap 'rm -rf "$runtime_dir"' EXIT

run_case() {
    local expected=$1
    local label=$2
    shift 2
    local output status
    set +e
    output=$(cd "$runtime_dir" && "$game_binary" "$@" 2>&1)
    status=$?
    set -e
    if [[ "$status" -ne "$expected" ]]; then
        printf 'FAIL %s: expected exit %s, got %s\n%s\n' \
            "$label" "$expected" "$status" "$output" >&2
        exit 1
    fi
    printf '[PASS] %s (exit %s)\n' "$label" "$status"
}

assert_output_contains() {
    local label=$1
    local needle=$2
    shift 2
    local output
    output=$(cd "$runtime_dir" && "$game_binary" "$@" 2>&1 || true)
    if [[ "$output" != *"$needle"* ]]; then
        printf 'FAIL %s: missing %q in output:\n%s\n' \
            "$label" "$needle" "$output" >&2
        exit 1
    fi
}

run_case 0 "standalone help" --help
assert_output_contains "available options" "--debug-resolution" --help

assert_output_contains "hidden mode help" "--debug-hidden" --help
assert_output_contains "visible mode help" "--debug-visible" --help
assert_output_contains "on-demand help" "--debug-on-demand" --help
assert_output_contains "idle PNG help" "--debug-idle-png" --help
assert_output_contains "simulate help" "--debug-simulate" --help
run_case 2 "simulate needs script or stdin" --debug-simulate
run_case 2 "simulate flag with value" --debug-stdin --debug-simulate=true
run_case 2 "simulate flag repeated" --debug-simulate --debug-stdin --debug-simulate
run_case 2 "simulate and visible" --debug-stdin --debug-simulate --debug-visible
run_case 2 "simulate and hidden" --debug-hidden --debug-stdin --debug-simulate
run_case 2 "simulate and resolution" --debug-simulate --debug-stdin --debug-resolution 640x480
run_case 2 "simulate and joined resolution" --debug-resolution=640x480 --debug-stdin --debug-simulate
run_case 2 "simulate and perf" --debug-simulate --debug-stdin --perf
run_case 2 "simulate and perf report" --debug-simulate --debug-stdin --perf-report x
run_case 2 "simulate and perf baseline" --debug-stdin --perf-baseline=y --debug-simulate
run_case 2 "simulate and plugin" --debug-simulate --debug-stdin --plugin-dir addons
run_case 2 "on-demand needs stdin" --debug-hidden --debug-on-demand
run_case 2 "on-demand needs hidden" --debug-on-demand --debug-stdin --debug-visible
run_case 2 "on-demand and perf" --perf --debug-on-demand --debug-stdin
run_case 2 "on-demand and perf path" --debug-stdin --debug-on-demand --perf-report x
run_case 2 "on-demand flag repeated" --debug-stdin --debug-on-demand --debug-on-demand
run_case 2 "on-demand flag with value" --debug-stdin --debug-on-demand=false
run_case 2 "idle PNG needs on-demand" --debug-stdin --debug-idle-png
run_case 2 "idle PNG needs stdin" --debug-hidden --debug-idle-png --debug-on-demand
run_case 2 "idle PNG needs hidden" --debug-stdin --debug-on-demand --debug-idle-png --debug-visible
run_case 2 "idle PNG needs graphics" --debug-idle-png --debug-on-demand --debug-stdin --debug-simulate
run_case 2 "idle PNG and perf" --debug-stdin --debug-on-demand --debug-idle-png --perf
run_case 2 "idle PNG flag repeated" --debug-stdin --debug-idle-png --debug-on-demand --debug-idle-png
run_case 2 "idle PNG flag with value" --debug-stdin --debug-on-demand --debug-idle-png=false
run_case 2 "idle PNG flag with separate value" --debug-stdin --debug-on-demand --debug-idle-png false
run_case 2 "conflicting window modes" --debug-visible --debug-hidden
run_case 2 "repeated window mode" --debug-hidden --debug-hidden
run_case 2 "unexpected window mode value" --debug-hidden=false

run_case 2 "resolution below minimum" --debug-resolution 319x240
assert_output_contains "resolution error message" \
    "Invalid or repeated --debug-resolution option" \
    --debug-resolution 319x240
run_case 2 "resolution above maximum" --debug-resolution=7681x240
run_case 2 "repeated resolution" \
    --debug-resolution 640x480 --debug-resolution 800x600

run_case 2 "worker count below minimum" --chunk-workers 0
run_case 2 "worker count above maximum" --chunk-workers 9
run_case 2 "repeated worker count" \
    --chunk-workers 2 --chunk-workers 4

run_case 2 "missing debug script path" --debug-script
run_case 2 "empty debug script path" --debug-script=
run_case 2 "repeated debug script path" \
    --debug-script first.dsl --debug-script second.dsl

run_case 2 "empty debug trace path" --debug-trace=
run_case 2 "overlong debug trace path" \
    --debug-trace="$(printf '%*s' 512 '' | tr ' ' x)"

# Unknown options used to be ignored, so a typo or a stale launcher flag changed
# nothing and said nothing. They must now fail loudly and name the argument.
run_case 2 "unrecognized option" --not-a-real-option
assert_output_contains "unrecognized option message" \
    "Unrecognized option '--not-a-real-option'" \
    --not-a-real-option
run_case 2 "unrecognized option keeps known ones working" \
    --debug-resolution 640x480 --still-not-real

# --perf-report and --perf-baseline take a path; every other path option rejects
# a missing, empty or repeated value, and these two now do as well.
run_case 2 "missing perf report path" --perf --perf-report
run_case 2 "empty perf report path" --perf --perf-report=
run_case 2 "repeated perf report path" \
    --perf --perf-report a.keyvalue --perf-report b.keyvalue
run_case 2 "missing perf baseline path" --perf --perf-baseline
run_case 2 "empty perf baseline path" --perf --perf-baseline=
run_case 2 "repeated perf baseline path" \
    --perf --perf-baseline a.keyvalue --perf-baseline b.keyvalue
assert_output_contains "perf path error message" \
    "Invalid or repeated --perf-report or --perf-baseline option" \
    --perf --perf-report=

run_case 2 "missing plugin directory" --plugin-dir
run_case 2 "empty plugin directory" --plugin-dir=
run_case 2 "repeated plugin directory" \
    --plugin-dir first --plugin-dir second
run_case 2 "overlong plugin directory" \
    --plugin-dir="$(printf '%*s' 512 '' | tr ' ' x)"

bad_script="$runtime_dir/bad.dsl"
printf '%s\n' 'assert (' 'exit 0' >"$bad_script"
run_case 3 "batch parse failure" --debug-script "$bad_script"
# A valid request reaches the script parser before opening a window.
run_case 3 "idle PNG flag accepted" --debug-idle-png --debug-stdin --debug-on-demand --debug-script "$bad_script"

large_script="$runtime_dir/large.dsl"
perl -e 'print "# filler\n" x 131073' >"$large_script"
run_case 2 "script size limit" --debug-script "$large_script"

printf '%s\n' 'debug CLI contract tests passed'
