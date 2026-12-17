#!/bin/sh
# Build and run throwaway geometry probes against the real engine objects.
#
# Probes kept measuring the wrong location because each one carried its own
# hand-written compile line and its own idea of where the camera was. This driver
# removes both: it takes the exact flags the project builds with, and it hands the
# probe a scene file and a run report so the location under study is resolved by
# the engine and printed (see tools/probe/probe_support.h).
#
#   probe.sh new <name>                       scaffold .probes/<name>.c
#   probe.sh build <name>                     compile to .probes/bin/<name>
#   probe.sh run <name> --scene <file.dsl> [--run-dir <dir>] [--reuse] [-- args...]
#   probe.sh list                             list scaffolds
#   probe.sh clean                            remove .probes/bin
#
# The project must be built first (`make`), because the probe links the same module
# archives the game links.
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
probe_dir="$root/.probes"
bin_dir="$probe_dir/bin"
support="$root/tools/probe/probe_support.h"
config="$root/build/normal/.build-config"

die() {
    printf 'probe: %s\n' "$*" >&2
    exit 2
}

usage() {
    sed -n '2,20p' "$0" | sed 's/^# \{0,1\}//'
}

# Pull one variable out of the build metadata the Makefile already exports.
config_value() {
    test -r "$config" || die "missing $config; run make first"
    sed -n "s/^$1=//p" "$config" | head -1
}

require_built() {
    test -r "$config" || die "the project is not built: run 'make' first"
    test -d "$root/build/normal/modules" ||
        die "no module archives under build/normal/modules; run 'make' first"
}

probe_source() {
    test -n "${1:-}" || die "a probe name is required"
    case "$1" in
        @terrain) printf '%s\n' "$root/tools/probe/terrain_preview.c"; return ;;
        */*|*..*) die "probe name must be a bare name, not a path: $1" ;;
    esac
    printf '%s/%s.c' "$probe_dir" "$1"
}

cmd_new() {
    name=${1:-}
    test -n "$name" || die "usage: probe.sh new <name>"
    test "$name" != @terrain || die "@terrain is a built-in probe"
    src=$(probe_source "$name")
    test -e "$src" && die "probe already exists: $src"
    mkdir -p "$probe_dir"
    sed "s/REPLACE_ME/$name/g" "$root/tools/probe/template.c" >"$src"
    printf 'probe: created %s\n' "$src"
    printf 'probe: next: probe.sh run %s --scene <file.dsl> --run-dir <dir>\n' "$name"
}

cmd_build() {
    name=${1:-}
    src=$(probe_source "$name")
    test -r "$src" || die "no such probe: $src (try: probe.sh new $name)"
    require_built
    mkdir -p "$bin_dir"

    cppflags=$(config_value CPPFLAGS)
    cflags=$(config_value CFLAGS)
    ldflags=$(config_value LDFLAGS)
    ldlibs=$(config_value LDLIBS)
    raylib_cflags=$(config_value RAYLIB_CFLAGS)
    raylib_libs=$(config_value RAYLIB_LIBS)
    cc=$(config_value CC)
    test -n "$cc" || cc=cc

    # The support header lives beside the driver, so probes include it by name.
    out="$bin_dir/$name"
    # Publish a complete executable so a second survey can use the driver
    # without truncating the first one's running probe.
    # shellcheck disable=SC2086
    "$cc" $cppflags -I"$root/tools/probe" $cflags $raylib_cflags $ldflags \
        -o "$out.$$" "$src" \
        -Wl,--start-group "$root"/build/normal/modules/*.a -Wl,--end-group \
        $raylib_libs -lm -pthread $ldlibs ||
        die "compile failed for $src"
    mv -f "$out.$$" "$out"
    printf 'probe: built %s\n' "$out"
    printf '%s\n' "$out"
}

cmd_run() {
    name=${1:-}
    test -n "$name" || die "usage: probe.sh run <name> --scene <file.dsl> [--run-dir <dir>]"
    shift
    scene=""
    run_dir=""
    reuse=false
    while [ "$#" -gt 0 ]; do
        case "$1" in
            --scene) scene=${2:-}; shift 2 || die "--scene needs a path" ;;
            --run-dir) run_dir=${2:-}; shift 2 || die "--run-dir needs a path" ;;
            --reuse) reuse=true; shift ;;
            --) shift; break ;;
            *) die "unknown argument: $1" ;;
        esac
    done

    src=$(probe_source "$name")
    test -r "$src" || die "no such probe: $src (try: probe.sh new $name)"
    out="$bin_dir/$name"
    if "$reuse"; then
        require_built
        test -x "$out" || die "run 'probe.sh build $name' before --reuse"
        for dependency in "$src" "$support" "$config" "$root"/build/normal/modules/*.a; do
            test -r "$dependency" && ! test "$dependency" -nt "$out" ||
                die "probe input changed: $dependency; rebuild $name before --reuse"
        done
    else
        cmd_build "$name" >/dev/null
    fi

    # A report is how the probe learns the real camera instead of a copied
    # constant. When a run dir is given, take its first capture report.
    report=""
    if test -n "$run_dir"; then
        if ! test -d "$run_dir"; then
            die "run dir does not exist: $run_dir"
        fi
        for candidate in "$run_dir"/screenshots/*.txt; do
            test -r "$candidate" || continue
            report=$candidate
            break
        done
        test -n "$report" ||
            die "no capture report under $run_dir/screenshots; pass a dir from scripts/run-scene.sh"
    fi

    if test -n "$scene"; then
        test -r "$scene" || die "scene does not exist: $scene"
        case "$scene" in
            /*) ;;
            *) scene="$root/$scene" ;;
        esac
    fi

    printf 'probe: running %s\n' "$out"
    PROBE_SCENE="$scene" PROBE_REPORT="$report" "$out" "$@"
}

cmd_list() {
    if ! test -d "$probe_dir"; then
        printf 'probe: no probes yet (create one with: probe.sh new <name>)\n'
        return 0
    fi
    found=0
    for src in "$probe_dir"/*.c; do
        test -r "$src" || continue
        found=1
        printf '%s\n' "$(basename "$src" .c)"
    done
    if [ "$found" -eq 0 ]; then
        printf 'probe: no probes yet (create one with: probe.sh new <name>)\n'
    fi
}

cmd_clean() {
    rm -rf "$bin_dir"
    printf 'probe: removed %s\n' "$bin_dir"
}

case "${1:-}" in
    new) shift; cmd_new "$@" ;;
    build) shift; cmd_build "$@" ;;
    run) shift; cmd_run "$@" ;;
    list) cmd_list ;;
    clean) cmd_clean ;;
    -h|--help|help) usage ;;
    "") usage; exit 2 ;;
    *) die "unknown command: $1 (try --help)" ;;
esac
