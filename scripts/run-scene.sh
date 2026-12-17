#!/usr/bin/env bash
#
# Run one Voxelcraft debug-DSL scene in an isolated runtime directory.
#
# The game resolves saves, settings, screenshots and traces relative to its
# working directory. Running it from the repository root would overwrite the
# user's `voxelcraft_save.txt`, `voxelcraft_settings.cfg` and screenshots.
# This runner therefore always executes from a separate directory that only
# links the repository assets.

set -euo pipefail

repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
binary="$repo/build/normal/voxelcraft"
resolution=""
chunk_workers=""
simulate=0
timeout_seconds=180
run_dir=""
append_dsl=""
trace=1
trace_frames=0
interactive=0
force=0
scene_file=""

usage() {
    cat <<'EOF'
Usage: scripts/run-scene.sh [options] <scene>
       scripts/run-scene.sh --list [substring]

Run a Voxelcraft debug-DSL scene in an isolated runtime directory.

Arguments:
  <scene>                 Scene name under tests/scenes, or a path to a .dsl file.

Options:
  --list [substring]      List matching built-in scene names offline.
  --binary PATH           Game binary (default: build/normal/voxelcraft).
  --resolution WxH        Window size (default: 1280x720, ranges 320-7680 x 240-4320).
  --simulate              CPU-only DSL replay, without a window or captures.
                          Alias: --debug-simulate. Cannot use --interactive or --resolution.
  --chunk-workers N       Terrain worker count (auto or 1-8). CPU leases cap this.
  --timeout SECONDS       Wall-clock timeout (default: 180, range 1-3600).
  --run-dir DIR           Artifact directory (default: mktemp -d under $TMPDIR).
  --scene-file PATH       Run a .dsl file from anywhere instead of tests/scenes.
                          Use this for throwaway reproductions and generated
                          probe scenes; the file is copied, not modified.
  --append-dsl TEXT       Insert extra lines before a final exit, or at EOF.
  --trace-frames          Trace every playing frame (larger files).
  --no-trace              Do not write trace.jsonl.
  --interactive           Show the game and do not append `exit 0`.
  --force                 Allow writing into a non-empty --run-dir.
  -h, --help              Show this help.

The script always runs the game in <run-dir> with an `assets` symlink, so it
never overwrites the user's save, settings, or screenshots. Graphical runs
need a Hyprland/Wayland session. Artifacts (manifest.txt, game.log, scene.dsl,
screenshots/, trace.jsonl) stay in <run-dir>. To queue a simulation, use
./dev cpu run --profile simulate -- scripts/run-scene.sh --simulate <scene>
EOF
}

die() {
    printf 'run-scene: %s\n' "$*" >&2
    exit 2
}

# --list needs neither a built game nor a graphics session.
if [[ ${1:-} == --list ]]; then
    (( $# <= 2 )) || die "--list accepts at most one substring"
    for path in "$repo"/tests/scenes/*.dsl; do
        [[ -f $path ]] || continue
        name=${path##*/}
        name=${name%.dsl}
        if [[ $name == *"${2:-}"* ]]; then printf '%s\n' "$name"; fi
    done | LC_ALL=C sort
    exit 0
fi

while (($#)); do
    case "$1" in
        --binary)
            [[ $# -ge 2 ]] || die "--binary requires a value"
            binary=$2
            shift 2
            ;;
        --resolution)
            [[ -n ${2:-} ]] || die "--resolution requires a value"
            resolution=$2
            shift 2
            ;;
        --simulate|--debug-simulate)
            (( !simulate )) || die "use --simulate only once"
            simulate=1
            shift
            ;;
        --chunk-workers)
            [[ -z $chunk_workers && ${2:-} =~ ^(auto|[1-8])$ ]] ||
                die "use --chunk-workers once with auto or 1-8"
            chunk_workers=$2
            shift 2
            ;;
        --timeout)
            [[ $# -ge 2 ]] || die "--timeout requires a value"
            timeout_seconds=$2
            shift 2
            ;;
        --run-dir)
            [[ $# -ge 2 ]] || die "--run-dir requires a value"
            run_dir=$2
            shift 2
            ;;
        --append-dsl)
            [[ $# -ge 2 ]] || die "--append-dsl requires a value"
            append_dsl=$2
            shift 2
            ;;
        --scene-file)
            [[ $# -ge 2 ]] || die "--scene-file requires a value"
            scene_file=$2
            shift 2
            ;;
        --trace-frames)
            trace_frames=1
            shift
            ;;
        --no-trace)
            trace=0
            shift
            ;;
        --interactive)
            interactive=1
            shift
            ;;
        --force)
            force=1
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        --)
            shift
            break
            ;;
        -*)
            die "unknown option: $1 (use --help)"
            ;;
        *)
            break
            ;;
    esac
done

((trace || !trace_frames)) || die "--no-trace conflicts with --trace-frames"

# Scheduling belongs to the caller. Never acquire another lease here.
if [[ -n ${CUBE_CPU_LEASE:-} ]]; then
    ((simulate)) || die "a CPU lease requires --simulate for scene replay"
    [[ $CUBE_CPU_LEASE == simulate ]] || die "use --profile simulate for scene replay"
    [[ ${CUBE_CPU_WORKERS:-} =~ ^[1-8]$ ]] || die "invalid CPU lease CUBE_CPU_WORKERS"
    chunk_workers=${chunk_workers:-$CUBE_CPU_WORKERS}
    [[ $chunk_workers != auto ]] && ((chunk_workers <= CUBE_CPU_WORKERS)) ||
        die "--chunk-workers must be a number within the CPU lease (1-$CUBE_CPU_WORKERS)"
fi

if ((simulate)); then
    [[ -z ${CUBE_GPU_LEASE:-} ]] || die "--simulate cannot run inside a GPU lease"
    (( !interactive )) || die "--simulate conflicts with --interactive"
    [[ -z $resolution ]] || die "--simulate conflicts with --resolution"
fi

if [[ -n "$scene_file" ]]; then
    [[ $# -le 1 ]] || die "expected at most one scene argument with --scene-file"
    [[ -f "$scene_file" ]] || die "scene file not found: $scene_file"
    scene_path=$(realpath "$scene_file")
else
    [[ $# -eq 1 ]] || die "expected exactly one scene argument (use --help)"
    scene_arg=$1
fi

command -v timeout >/dev/null 2>&1 || die "the timeout command is required"

if ((simulate)); then
    window_mode=simulate
    resolution=none
    mode_args=(--debug-simulate)
else
    window_mode=hidden
    if ((interactive)); then window_mode=visible; fi
    resolution=${resolution:-1280x720}
    [[ "$resolution" =~ ^([0-9]+)x([0-9]+)$ ]] ||
        die "invalid --resolution: $resolution (expected WxH)"
    width=${BASH_REMATCH[1]}
    height=${BASH_REMATCH[2]}
    ((width >= 320 && width <= 7680 && height >= 240 && height <= 4320)) ||
        die "resolution out of range: $resolution (320-7680 x 240-4320)"
    mode_args=("--debug-$window_mode" --debug-resolution "$resolution")
fi
if [[ -n $chunk_workers ]]; then mode_args+=(--chunk-workers "$chunk_workers"); fi

[[ "$timeout_seconds" =~ ^[0-9]+$ ]] ||
    die "invalid --timeout: $timeout_seconds (expected seconds)"
((timeout_seconds >= 1 && timeout_seconds <= 3600)) ||
    die "timeout out of range: $timeout_seconds (1-3600)"

if [[ "$binary" != /* ]]; then
    binary="$repo/$binary"
fi
[[ -x "$binary" ]] ||
    die "game binary is not executable: $binary (run make first)"

if (( !simulate )); then
    [[ -n "${WAYLAND_DISPLAY:-}" ]] ||
        die "WAYLAND_DISPLAY is not set; run from an active Hyprland/Wayland session"
    [[ -n "${XDG_RUNTIME_DIR:-}" ]] ||
        die "XDG_RUNTIME_DIR is not set; run from an active Hyprland/Wayland session"
    wayland_socket=$WAYLAND_DISPLAY
    if [[ $wayland_socket != /* ]]; then wayland_socket="$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY"; fi
    [[ -S "$wayland_socket" ]] || die "Wayland socket not found: $wayland_socket"
fi

if [[ -n "$scene_file" ]]; then
    scenes_dir=$(realpath "$repo/tests/scenes")
    case "$scene_path" in
        *.dsl) ;;
        *) die "scene file must end in .dsl: $scene_file" ;;
    esac
else
    if [[ -f "$repo/tests/scenes/$scene_arg" ]]; then
        scene_path=$(realpath "$repo/tests/scenes/$scene_arg")
    elif [[ -f "$repo/tests/scenes/$scene_arg.dsl" ]]; then
        scene_path=$(realpath "$repo/tests/scenes/$scene_arg.dsl")
    elif [[ "$scene_arg" == */* ]]; then
        scene_path=$(realpath "$scene_arg" 2>/dev/null) ||
            die "scene not found: $scene_arg"
    else
        die "scene not found under $repo/tests/scenes: $scene_arg"
    fi

    scenes_dir=$(realpath "$repo/tests/scenes")
    case "$scene_path" in
        "$scenes_dir"/*.dsl) ;;
        *) die "scene must be a .dsl file under $scenes_dir: $scene_arg" ;;
    esac
fi

# A valid DSL scene can only have one exit, as the final statement. Keep
# its original spelling and status, including any comments that follow it.
exit_pattern='^[[:space:]]*exit([[:space:]]|;[[:space:]]*$|$)'
mapfile -t lines < "$scene_path"
insert_at=${#lines[@]}
for i in "${!lines[@]}"; do
    if [[ ${lines[i]} =~ $exit_pattern ]]; then
        insert_at=$i
        break
    fi
done
if grep -Eq "$exit_pattern" <<< "$append_dsl"; then
    ((insert_at == ${#lines[@]})) || die "both the scene and --append-dsl specify exit"
elif ((interactive == 0 && insert_at == ${#lines[@]})); then
    if [[ -n $append_dsl ]]; then append_dsl+=$'\n'; fi
    append_dsl+='exit 0'
fi

if [[ -z "$run_dir" ]]; then
    run_dir=$(mktemp -d "${TMPDIR:-/tmp}/voxelcraft-scene.XXXXXX")
else
    run_dir=$(realpath -m "$run_dir")
    [[ ! $run_dir -ef $repo ]] || die "cannot use the repository root as a run directory"
    [[ ! $run_dir/scene.dsl -ef $scene_path ]] || die "run directory would overwrite the source scene"
    if [[ -e "$run_dir" && ! -d "$run_dir" ]]; then
        die "run dir exists and is not a directory: $run_dir"
    fi
    if [[ -d "$run_dir" && -n "$(ls -A "$run_dir" 2>/dev/null)" && $force -eq 0 ]]; then
        die "run dir is not empty: $run_dir (use --force)"
    fi
    mkdir -p "$run_dir"
fi

# A render node is only a hint. The hidden window logs its actual renderer.
if (( !simulate )) && ! compgen -G '/dev/dri/renderD*' >/dev/null; then
    printf 'run-scene: warning: no DRM render node visible. Verify the renderer before comparing timings.\n' >&2
fi

if [[ -e "$run_dir/assets" || -L "$run_dir/assets" ]]; then
    if ((force)); then
        rm -f "$run_dir/assets"
    else
        die "run dir already has an assets entry: $run_dir"
    fi
fi
ln -s "$repo/assets" "$run_dir/assets"

{
    if ((insert_at > 0)); then printf '%s\n' "${lines[@]:0:insert_at}"; fi
    if [[ -n $append_dsl ]]; then printf '%s\n' "$append_dsl"; fi
    if ((insert_at < ${#lines[@]})); then printf '%s\n' "${lines[@]:insert_at}"; fi
} >"$run_dir/scene.dsl"

started_at=$(date -u +%Y-%m-%dT%H:%M:%SZ)
git_head=$(git -C "$repo" rev-parse --short=12 HEAD 2>/dev/null || printf 'unknown')
git_dirty=false
if [[ -n "$(git -C "$repo" status --porcelain --untracked-files=no 2>/dev/null)" ]]; then
    git_dirty=true
fi

trace_args=()
if ((trace)); then
    trace_args=(--debug-trace "$run_dir/trace.jsonl")
    if ((trace_frames)); then trace_args+=(--debug-trace-frames); fi
fi

set +e
(
    cd "$run_dir"
    exec timeout --kill-after=5s "${timeout_seconds}s" "$binary" "${mode_args[@]}" \
        --debug-script "$run_dir/scene.dsl" \
        "${trace_args[@]}"
) >"$run_dir/game.log" 2>&1
status=$?
set -e

backend=unknown
framebuffer=unknown
renderer=unknown
render_environment=unknown
window=$(grep -m1 '^GAME_WINDOW ' "$run_dir/game.log" || true)
if ((simulate)); then
    if [[ $window == 'GAME_WINDOW mode=simulate backend=none framebuffer=0x0 renderer=none' ]]; then
        backend=none
        framebuffer=0x0
        renderer=none
        render_environment=none
    fi
elif [[ $window =~ ^GAME_WINDOW\ mode=hidden\ backend=([^ ]+)\ framebuffer=([^ ]+)\ renderer=(.+)$ ]]; then
    backend=${BASH_REMATCH[1]}
    framebuffer=${BASH_REMATCH[2]}
    renderer=${BASH_REMATCH[3]}
    if [[ ${renderer,,} =~ llvmpipe|softpipe|swrast|swiftshader|software\ rasterizer ]]; then
        render_environment=software
        printf 'run-scene: warning: software renderer %s. Do not compare with hardware timings.\n' "$renderer" >&2
    elif compgen -G '/dev/dri/renderD*' >/dev/null; then
        render_environment=hardware
    fi
fi

capture_count=$(grep -c '^DEBUG_CONTROL capture ok ' "$run_dir/game.log" 2>/dev/null || true)
capture_count=${capture_count:-0}
# `find` fails when the scene never captured anything and therefore never
# created screenshots/. Under `pipefail` that would abort the script before the
# manifest and diagnostics are written, which is exactly the failing run an
# operator needs to inspect.
report_count=0
if (( !simulate )); then
    report_count=$(find "$run_dir/screenshots" -maxdepth 1 -type f -name '*.txt' 2>/dev/null | wc -l | tr -d ' ' || true)
    report_count=${report_count:-0}
fi
dsl_errors=$(grep '^DEBUG_SCRIPT error' "$run_dir/game.log" 2>/dev/null | head -3 || true)
finished_at=$(date -u +%Y-%m-%dT%H:%M:%SZ)

# A scene that never asks for a screenshot (benchmarks, history replays,
# diagnostics) legitimately produces no report. Only demand a capture when the
# scene contains a screenshot statement.
expects_capture=0
if grep -qE '^[[:space:]]*screenshot([[:space:]]|;[[:space:]]*$|$)' "$run_dir/scene.dsl"; then
    expects_capture=1
fi

# Read just the two envelope records, even for multi-gigabyte frame traces.
# `read` fails on a missing final newline. Reject old files under --force.
trace_complete() {
    local path="$run_dir/trace.jsonl" first last
    [[ -f $path && ! $path -ot $run_dir/scene.dsl ]] &&
        grep -Fxq "DEBUG_TRACE path=$path" "$run_dir/game.log" &&
        IFS= read -r first <"$path" &&
        IFS= read -r last < <(tail -n 1 "$path") &&
        [[ $first == '{"version":1,"type":"start",'*'}' &&
           $last == '{"version":1,"type":"stop",'*'}' ]]
}

failure=""
if ((status == 124)) && ! {
    grep -Fxq 'DEBUG_SCRIPT exit code=124' "$run_dir/game.log" &&
    grep -Fxq 'DEBUG_CONTROL stopped' "$run_dir/game.log"
}; then
    failure="timeout after ${timeout_seconds}s"
elif ((trace)) && grep -Eq '^(Debug trace .* failed for |Failed to open debug trace |Invalid debug trace path$)' "$run_dir/game.log"; then
    failure="debug trace failed (game status $status)"
elif ((status != 0)); then
    failure="game exited with status $status"
elif [[ -n "$dsl_errors" ]]; then
    failure="DSL error"
elif ((simulate)); then
    if [[ $render_environment != none ]]; then
        failure="binary did not confirm --debug-simulate"
    elif ((expects_capture || capture_count)); then
        failure="--simulate cannot capture screenshots"
    elif ! grep -qx 'DEBUG_SCRIPT exit code=0' "$run_dir/game.log" ||
         ! grep -Eq '^GAME_SIMULATE stopped frames=[0-9]+ ticks=[0-9]+( |$)' "$run_dir/game.log"; then
        failure="simulation did not finish"
    fi
elif ((expects_capture == 1 && capture_count == 0)); then
    failure="scene issues screenshot but produced no capture"
fi
if ((trace)) && [[ -z $failure ]] && ! trace_complete; then
    failure="debug trace missing or incomplete"
fi

cat >"$run_dir/manifest.txt" <<EOF
format=voxelcraft-run
format.version=2
scene=$(basename "$scene_path")
scene_path=$scene_path
binary=$binary
resolution=$resolution
timeout_seconds=$timeout_seconds
render_environment=$render_environment
backend=$backend
framebuffer=$framebuffer
renderer=$renderer
window_mode=$window_mode
run_dir=$run_dir
status=$status
capture_count=$capture_count
report_count=$report_count
expects_capture=$expects_capture
ok=$([[ -z "$failure" ]] && printf 'true' || printf 'false')
failure=$failure
trace_frames=$trace_frames
trace_path=$([[ $trace -eq 1 ]] && printf '%s' "$run_dir/trace.jsonl" || true)
started_at=$started_at
finished_at=$finished_at
git_head=$git_head
git_dirty=$git_dirty
EOF
if [[ -n $chunk_workers ]]; then
    printf 'chunk_workers=%s\n' "$chunk_workers" >>"$run_dir/manifest.txt"
fi

printf 'run-scene: scene=%s status=%s captures=%s reports=%s\n' \
    "$(basename "$scene_path")" "$status" "$capture_count" "$report_count"
printf 'run-scene: run_dir=%s\n' "$run_dir"
printf 'run-scene: log=%s\n' "$run_dir/game.log"
if [[ "$trace" -eq 1 ]]; then
    printf 'run-scene: trace=%s\n' "$run_dir/trace.jsonl"
fi
if [[ "$report_count" -gt 0 ]]; then
    printf 'run-scene: reports:\n'
    find "$run_dir/screenshots" -maxdepth 1 -type f -name '*.txt' -print 2>/dev/null |
        sort | sed 's/^/  /'
fi

if [[ -n "$failure" ]]; then
    printf 'run-scene: failed: %s\n' "$failure" >&2
    if [[ -n "$dsl_errors" ]]; then
        printf 'run-scene: DSL error(s):\n%s\n' "$dsl_errors" >&2
    fi
    printf 'run-scene: last log lines:\n' >&2
    tail -20 "$run_dir/game.log" 2>/dev/null | sed 's/^/  /' >&2 || true
    exit 1
fi

exit 0
