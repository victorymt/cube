#!/usr/bin/env bash
#
# Stationary cube-landscape profile: three fresh Hyprland processes per site.
#
# The repository's own harness for this workload is `stream profile`, which warms
# up 120 frames and then samples 600. One process yields one p95 per metric; the
# site's result is the median of the three per-process values, which is what
# `medians.tsv` next to each archived key/value file records. This script used to
# stop after the third replay and leave the reader to do that reduction, and a
# failure halfway through left a partial directory with no explanation. It now
# checks the artifacts, reports what is missing, and writes the median table.
#
# Usage: scripts/profile-cube-landscape.sh [root-dir] [binary]
#   root-dir  artifact root, reused if it exists (default: a fresh mktemp dir)
#   binary    game binary (default: build/normal/voxelcraft)
#
# Each spec is: label seed face u v distance y [adjacent-face-for-seam-check].
# The measured camera sits at surface address (face, u, v); `distance` is the
# render distance. Only `seam` uses the optional eighth field, the face on the
# far side of the +U seam.

set -uo pipefail
cd "$(dirname "$0")/.."

fail()
{
    printf 'profile-cube-landscape: %s\n' "$*" >&2
    exit 2
}

root=${1:-$(mktemp -d "${TMPDIR:-/tmp}/voxelcraft-cube-profile.XXXXXX")}
binary=${2:-build/normal/voxelcraft}
[[ -x $binary ]] || fail "binary not found or not executable: $binary (build it, or pass it as the second argument)"
mkdir -p "$root" || fail "cannot create artifact root: $root"

# Read the face size from the source instead of copying the number: a stale
# constant here would silently inspect the wrong cell after a topology change.
face_blocks=$(sed -n 's/^#define SURFACE_FACE_BLOCKS \([0-9][0-9]*\).*/\1/p' src/world/surface_types.h)
[[ $face_blocks =~ ^[0-9]+$ ]] ||
    fail "could not read SURFACE_FACE_BLOCKS from src/world/surface_types.h"

run_count=3
sites=('seam 1234 0 3 1032 12 10 4' 'corner 3 0 19 0 12 13' 'pole 36 2 2048 2048 12 10' 'center 5 4 2048 2048 12 11' 'distance4 5 4 2048 2048 2 11' 'distance8 5 4 2048 2048 6 11' 'empty 20 4 2048 2048 12 10')
failures=()
labels=()

for spec in "${sites[@]}"; do
    read -r label seed face u v distance y adjacent_face <<<"$spec"
    if [[ $label == seam && -z ${adjacent_face:-} ]]; then
        fail "seam spec needs the adjacent face as its eighth field: $spec"
    fi
    # The center camera adds two chunks for altitude; profile actual distances
    # 4 and 8. Any other site inspects three cells in front of the anchor.
    dest="$root/$label"
    wall_u=$((u + 3))
    [[ $label != seam ]] || wall_u=3
    mkdir -p "$dest" || fail "cannot create site directory: $dest"
    labels+=("$label")

    cat >"$dest/scene.dsl" <<DSL
terrain varied
world seed $seed
start
wait until game.screen == "playing" timeout 7200
fly on
view first
hud debug off
world time 0.5
weather force clear 0.0 36000
weather damage off
view distance $distance
surface address $face $u $v 4 0 -1.1
stream profile
DSL
    if [[ $label != empty ]]; then
        cat >>"$dest/scene.dsl" <<DSL
cell inspect address $face $wall_u $v $y
wait until cell.known timeout 1800
assert cell.block == "Stone Bricks"
DSL
    fi
    if [[ $label == seam ]]; then
        # Same dungeon on the far side of the +U seam: the adjacent face counts
        # U from its own origin, so the mirrored wall sits at face_blocks-wall_u.
        cat >>"$dest/scene.dsl" <<DSL
cell inspect address $adjacent_face $((face_blocks - wall_u)) $v $y
wait until cell.known timeout 1800
assert cell.block == "Stone Bricks"
DSL
    fi
    cat >>"$dest/scene.dsl" <<'DSL'
wait until perf.report_written timeout 1800
assert stream.cube.local_terrain_ready
assert render.coverage.main_drawn_sections > 0
screenshot
exit 0
DSL

    for ((repeat = 1; repeat <= run_count; repeat++)); do
        run_dir="$dest/run$repeat"
        # A reused artifact root (the normal case: `root` defaults to a fresh
        # directory, but callers pass their own to keep evidence together) has a
        # non-empty run directory, and run-scene.sh refuses that without --force.
        rm -rf "$run_dir"
        printf 'profile-cube-landscape: site %s run %d/%d\n' "$label" "$repeat" "$run_count"
        if ! scripts/run-scene.sh --binary "$binary" --no-trace --timeout 240 \
            --scene-file "$dest/scene.dsl" --run-dir "$run_dir" --force; then
            failures+=("$label run$repeat: scene failed (see $run_dir/game.log and $run_dir/manifest.txt)")
        fi
    done
done

# Verify every run produced the artifacts the summary needs, and say exactly
# which one is missing rather than leaving a half-written directory unexplained.
reports=()
for label in "${labels[@]}"; do
    dest="$root/$label"
    complete=1
    for ((repeat = 1; repeat <= run_count; repeat++)); do
        run_dir="$dest/run$repeat"
        for artifact in manifest.txt game.log scene.dsl scene-perf.keyvalue; do
            if [[ ! -f $run_dir/$artifact ]]; then
                failures+=("$label run$repeat: missing $artifact")
                complete=0
            fi
        done
        reports_found=0
        for candidate in "$run_dir"/screenshots/*.txt; do
            [[ -f $candidate ]] && reports_found=$((reports_found + 1))
        done
        if ((reports_found == 0)); then
            failures+=("$label run$repeat: missing screenshot report")
            complete=0
        fi
        if [[ $complete -eq 1 ]] && ! grep -qx 'ok=true' "$run_dir/manifest.txt"; then
            failures+=("$label run$repeat: manifest records ok=false")
            complete=0
        fi
    done
    if ((complete == 1)); then
        reports+=("$label")
    fi
done

printf '\n'
if ((${#failures[@]})); then
    printf 'profile-cube-landscape: incomplete\n' >&2
    for entry in "${failures[@]}"; do
        printf '  %s\n' "$entry" >&2
    done
    printf '\n' >&2
fi

if ((${#reports[@]} == 0)); then
    printf 'profile-cube-landscape: no complete site; nothing to reduce\n' >&2
    printf 'profile-cube-landscape: artifacts under %s\n' "$root" >&2
    exit 1
fi

median_file="$root/medians.tsv"
sites_to_reduce=()
for label in "${reports[@]}"; do sites_to_reduce+=("$root/$label"); done
summary=$(mktemp -d "$root/summary.XXXXXX") || fail 'could not prepare summary'
python3 scripts/summarize-surfaces.py --medians-only "$summary/medians.tsv" "${sites_to_reduce[@]}" ||
    fail 'could not reduce verified runs'
mv "$summary/medians.tsv" "$median_file" || fail 'could not install summary'
rmdir "$summary"
cat "$median_file"

printf '\nprofile-cube-landscape: %d/%d site(s) complete, medians of %d runs in %s\n' \
    "${#reports[@]}" "${#labels[@]}" "$run_count" "$median_file"
for label in "${labels[@]}"; do
    if [[ " ${reports[*]} " != *" $label "* ]]; then
        printf 'profile-cube-landscape: %s incomplete, artifacts in %s/%s\n' \
            "$label" "$root" "$label"
    fi
done

if ((${#failures[@]})); then
    exit 1
fi
exit 0
