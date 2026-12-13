#!/bin/sh
#
# The neutral surface contract is only useful if ordinary consumers stop naming
# legacy map chunks or cube-grid storage. This gate scans every ecology/gameplay/
# presentation file and the application layer, then permits only exact existing
# boundary files from the allowlist. It does not prove semantic correctness; it
# keeps backend access confined to composition, save and diagnostics.
set -eu

repository=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
cd "$repository"

allowlist=tests/surface_contract_boundary_allowlist.txt
[ -f "$allowlist" ] || {
    echo "missing $allowlist" >&2
    exit 2
}

tokens='SurfaceTopologyKind
SURFACE_TOPOLOGY_LEGACY_MAP
SURFACE_TOPOLOGY_CUBE_V1
SURFACE_TOPOLOGY_MAP_V1
SURFACE_TOPOLOGY_CUBE_GRID
SurfaceCubeChunkKey
WorldCube
WorldToChunkLocal
FindChunk
SurfaceChunkKey
world/surface_cube.h
world/chunks_cube.h
world/terrain_cube.h'

scan_consumers() (
    cd "$1" || exit 2
    violations=
    while IFS= read -r token; do
        [ -n "$token" ] || continue
        matches=$(
            grep -R -l -F "$token" \
                src/ecology src/gameplay src/presentation src/app \
                --include='*.c' --include='*.h' || [ "$?" = 1 ]
        ) || exit 2
        for file in $matches; do
            if ! grep -qxF "$file|$token" "$allowlist"; then
                violations="$violations\n  $file: $token"
            fi
        done
    done <<EOF_TOKENS
$tokens
EOF_TOKENS

    if [ -n "$violations" ]; then
        printf 'surface contract boundary violations:%b\n' "$violations" >&2
        echo "Use SurfaceContract/SurfaceAddress instead of backend storage APIs." >&2
        exit 1
    fi

)

scan_consumers .

# Exercise the production scanner against an isolated tree with no exemptions.
fixture=$(mktemp -d)
trap 'rm -rf "$fixture"' EXIT
mkdir -p "$fixture/tests" "$fixture/src/ecology" "$fixture/src/gameplay" \
    "$fixture/src/presentation" "$fixture/src/app"
: > "$fixture/$allowlist"
consumer=src/gameplay/fixture.c
printf '%s\n' 'SurfaceAddress address;' > "$fixture/$consumer"
scan_consumers "$fixture"
for forbidden in SURFACE_TOPOLOGY_CUBE_GRID SURFACE_TOPOLOGY_LEGACY_MAP \
    SurfaceTopologyKind SurfaceCubeChunkKey FindChunk; do
    printf '%s\n' "$forbidden" > "$fixture/$consumer"
    if scan_consumers "$fixture" 2> "$fixture/error"; then
        echo "consumer check accepted $forbidden" >&2
        exit 1
    fi
    grep -qxF "  $consumer: $forbidden" "$fixture/error"
done

stale=
while IFS= read -r entry; do
    case "$entry" in ''|'#'*) continue ;; esac
    file=${entry%%|*}
    token=${entry#*|}
    if [ ! -f "$file" ] || ! grep -q -F "$token" "$file"; then
        stale="$stale\n  $entry"
    fi
done < "$allowlist"
if [ -n "$stale" ]; then
    printf 'stale surface contract boundary allowlist entries:%b\n' "$stale" >&2
    echo "Delete each entry after its file stops using that backend token." >&2
    exit 1
fi

echo "surface contract boundary check passed"
