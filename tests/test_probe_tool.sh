#!/bin/sh
# The probe driver's whole point is that a probe cannot measure the wrong place
# without being stopped. That guard is a shell script and a header, so it needs a
# test: if location verification quietly stops rejecting, probes go back to
# reporting numbers for a chunk nobody asked about -- which happened, and cost
# three rounds of correcting a published figure.
#
# Scope: the driver's command surface and its four location paths. It does not
# judge what a probe measures.
#
# Requires a built tree, because probes link the same module archives the game
# links. Run `make` first; the test says so rather than building it implicitly.
set -eu

cd "$(dirname -- "$0")/.."

driver="tools/probe/probe.sh"
scene="docs/performance/homeworld-draw-2026-11-30/seam.dsl"
scratch=".probes-test"
failures=0

fail() {
    printf 'test_probe_tool: %s\n' "$*" >&2
    failures=$((failures + 1))
}

if ! test -r build/normal/.build-config || ! test -d build/normal/modules; then
    printf 'test_probe_tool: the project is not built.\n' >&2
    printf 'test_probe_tool: run `make` first; probes link the module archives.\n' >&2
    exit 2
fi

if ! test -r "$scene"; then
    printf 'test_probe_tool: missing scene fixture %s\n' "$scene" >&2
    exit 2
fi

# The driver writes under .probes/. This test owns only the zz_ names it creates,
# so cleanup removes those and never a developer's own probes.
cleanup() {
    for name in zz_verified zz_derived_wrong zz_never_resolves zz_no_location; do
        rm -f ".probes/$name.c" ".probes/bin/$name"
    done
    rm -rf "$scratch"
}
trap cleanup EXIT INT TERM

mkdir -p "$scratch"
run_driver() {
    sh "$driver" "$@"
}

# A probe that resolves the scene address correctly must pass.
mkdir -p .probes
cat >.probes/zz_verified.c <<'EOF'
#include "probe_support.h"
int main(void)
{
    ProbeContext probe;
    ProbeOpen(&probe);
    SurfaceCubeChunkKey chunk;
    ProbeChunkOf(&probe, &chunk);
    printf("PROBE verified face=%d u=%d v=%d\n", (int)chunk.face,
           chunk.u, chunk.v);
    printf("face_width=%d\n", SURFACE_FACE_BLOCKS);
    return ProbeClose(&probe);
}
EOF

# A probe that derives the chunk the way the bad one did must be rejected, and the
# rejection must name both chunks so the fix is obvious.
cat >.probes/zz_derived_wrong.c <<'EOF'
#include "probe_support.h"
int main(void)
{
    ProbeContext probe;
    ProbeOpen(&probe);
    SurfaceCubeChunkKey chunk;
    ProbeChunkOf(&probe, &chunk);
    SurfaceCubeChunkKey wrong = {0, SURFACE_FACE_POS_X, 2045 / 16, 880 / 16};
    ProbeRequireChunk(&probe, &wrong, "map coordinates divided by CHUNK_SIZE");
    return ProbeClose(&probe);
}
EOF

# A probe that is given a scene but never resolves it, so it can sample a
# hand-derived chunk while still looking verified. ProbeClose must reject it.
cat >.probes/zz_never_resolves.c <<'EOF'
#include "probe_support.h"
int main(void)
{
    ProbeContext probe;
    ProbeOpen(&probe);
    printf("PROBE never_resolves\n");
    return ProbeClose(&probe);
}
EOF

# A probe with no location at all, for the explicit opt-out path.
cat >.probes/zz_no_location.c <<'EOF'
#include "probe_support.h"
int main(void)
{
    ProbeContext probe;
    ProbeOpen(&probe);
    printf("PROBE no_location\n");
    return ProbeClose(&probe);
}
EOF

# --- correct location: exits 0 and reports the scene's chunk -------------------
if run_driver run zz_verified --scene "$scene" >"$scratch/verified.out" 2>&1; then
    grep -q 'PROBE verified face=0 u=0 v=64' "$scratch/verified.out" ||
        fail "verified probe did not report the scene chunk (face=0 u=0 v=64)"
    grep -q 'finished verified' "$scratch/verified.out" ||
        fail "verified probe did not report a verified finish"
else
    fail "verified probe exited non-zero"
    sed -n '1,20p' "$scratch/verified.out" >&2
fi

# --- wrong derivation: exits non-zero, names both chunks ----------------------
if run_driver run zz_derived_wrong --scene "$scene" >"$scratch/wrong.out" 2>&1; then
    fail "a probe deriving the wrong chunk was allowed to pass"
else
    grep -q 'PROBE FAIL' "$scratch/wrong.out" ||
        fail "wrong derivation failed without a PROBE FAIL line"
    grep -q 'face=0 u=127 v=55' "$scratch/wrong.out" ||
        fail "wrong derivation did not report the chunk it derived"
    grep -q 'face=0 u=0 v=64' "$scratch/wrong.out" ||
        fail "wrong derivation did not report the scene's chunk"
fi

# --- no scene: refused --------------------------------------------------------
if run_driver run zz_verified >"$scratch/noscene.out" 2>&1; then
    fail "a probe ran without a scene address"
else
    grep -q 'refusing to run without a scene address' "$scratch/noscene.out" ||
        fail "the no-scene refusal did not say why it refused"
fi

# --- scene given but never resolved: rejected ---------------------------------
if run_driver run zz_never_resolves --scene "$scene" >"$scratch/never.out" 2>&1; then
    fail "a probe took a scene, never resolved it, and still exited 0"
else
    grep -q 'never resolved the scene address' "$scratch/never.out" ||
        fail "the unresolved-scene rejection did not say what to call"
fi

# --- explicit opt-out: allowed, and marked unverified -------------------------
if PROBE_ALLOW_UNVERIFIED=1 run_driver run zz_no_location \
        >"$scratch/optout.out" 2>&1; then
    grep -q 'UNVERIFIED' "$scratch/optout.out" ||
        fail "the opt-out path did not mark its output unverified"
else
    fail "the opt-out path refused a probe that studies no location"
    sed -n '1,20p' "$scratch/optout.out" >&2
fi

# --- opt-out does not grant a location ---------------------------------------
if PROBE_ALLOW_UNVERIFIED=1 run_driver run zz_verified \
        >"$scratch/optout2.out" 2>&1; then
    fail "PROBE_ALLOW_UNVERIFIED let a probe resolve a chunk it was not given"
fi

# --- the report feeds the probe the real camera ------------------------------
# A hand-copied camera constant is another way probes drift; the driver must pass
# the values the run actually used.
report_dir=$(mktemp -d)
mkdir -p "$report_dir/screenshots"
cat >"$report_dir/screenshots/report.txt" <<'EOF'
player.position=11.500000,-22.250000,33.750000
camera.position=11.500000,-20.250000,33.750000
EOF
if run_driver run zz_verified --scene "$scene" --run-dir "$report_dir" \
        >"$scratch/report.out" 2>&1; then
    grep -q 'player   11.500, -22.250, 33.750' "$scratch/report.out" ||
        fail "the driver did not pass the run's player position to the probe"
    grep -q 'camera   11.500, -20.250, 33.750' "$scratch/report.out" ||
        fail "the driver did not pass the run's camera position to the probe"
else
    fail "the driver failed on a run dir with a report"
fi
rm -rf "$report_dir"

# --- a scene with several addresses: the engine ends at the last ---------------
cat >"$scratch/two.dsl" <<'EOF'
surface address 0 3 1032 4 0 -1.1
surface address 0 2434 5 3 0 -1.2
EOF
if run_driver run zz_verified --scene "$scratch/two.dsl" >"$scratch/two.out" 2>&1; then
    grep -q 'address 2 of 2' "$scratch/two.out" ||
        fail "a two-address scene did not report which address it used"
    grep -q 'PROBE verified face=0 u=152 v=0' "$scratch/two.out" ||
        fail "a two-address scene did not use the last address"
else
    fail "a two-address scene was rejected"
fi
if PROBE_ADDRESS_INDEX=0 run_driver run zz_verified --scene "$scratch/two.dsl" \
        >"$scratch/two0.out" 2>&1; then
    grep -q 'PROBE verified face=0 u=0 v=64' "$scratch/two0.out" ||
        fail "PROBE_ADDRESS_INDEX=0 did not select the first address"
    grep -q 'address 1 of 2' "$scratch/two0.out" ||
        fail "PROBE_ADDRESS_INDEX=0 did not report the address it used"
else
    fail "PROBE_ADDRESS_INDEX=0 was rejected"
fi
for bad_index in 9 -1 abc; do
    if PROBE_ADDRESS_INDEX=$bad_index run_driver run zz_verified \
            --scene "$scratch/two.dsl" >"$scratch/idx.out" 2>&1; then
        fail "PROBE_ADDRESS_INDEX=$bad_index was accepted"
    else
        grep -q 'is not an index into' "$scratch/idx.out" ||
            fail "PROBE_ADDRESS_INDEX=$bad_index failed for an unrelated reason"
    fi
done

# Finding 5: the body id is an assumption the driver reports, so both the override
# and its parse failure need coverage.
if PROBE_BODY_ID=3 run_driver run zz_verified --scene "$scratch/two.dsl" \
        >"$scratch/body.out" 2>&1; then
    grep -q 'resolved chunk body=3' "$scratch/body.out" ||
        fail "PROBE_BODY_ID did not reach the resolved chunk"
else
    fail "PROBE_BODY_ID=3 was rejected"
fi
# The reject side alone cannot tell "> UINT32_MAX" from ">= UINT32_MAX", so the
# largest legal value is pinned as accepted.
if PROBE_BODY_ID=4294967295 run_driver run zz_verified --scene "$scratch/two.dsl" \
        >"$scratch/bodymax.out" 2>&1; then
    grep -q 'resolved chunk body=4294967295' "$scratch/bodymax.out" ||
        fail "the largest legal body id did not reach the resolved chunk"
else
    fail "PROBE_BODY_ID=4294967295 was rejected, so the upper bound is off by one"
fi
# strtoul accepts a sign and wraps on overflow, so a value that is not a plain
# decimal body id must be refused rather than silently becoming one -- 4294967296
# would truncate to 0, the assumed default this variable exists to correct.
# " -1" is the case a first-character sign check misses: strtoul skips leading
# whitespace, and on a 32-bit unsigned long it returns ULONG_MAX without ERANGE.
for bad_body in nine -1 +1 ' -1' 4294967296; do
    if PROBE_BODY_ID=$bad_body run_driver run zz_verified --scene "$scratch/two.dsl" \
            >"$scratch/bodybad.out" 2>&1; then
        fail "PROBE_BODY_ID=$bad_body was accepted"
    else
        grep -q 'is not a body id' "$scratch/bodybad.out" ||
            fail "PROBE_BODY_ID=$bad_body failed for an unrelated reason"
    fi
done

# --- addresses the engine would reject are rejected here -----------------------
# Each entry is "<fragment the rejection must contain>|<address line>". The fragment
# matters: a generic PROBE FAIL would also appear if the scene failed to parse at
# all, which would let all four pass while the guards were gone.
rejects_file="$scratch/rejects.txt"
# A line that names the command but does not parse is a broken scene, so it fails
# rather than being skipped as if the scene had declared no address.
face_width=$(sed -n 's/^face_width=//p' "$scratch/verified.out")
cat >"$rejects_file" <<EOF
outside 0..|surface address 0 $face_width 1032 4 0 -1.1
non-finite|surface address 0 3 1032 nan 0 0
non-finite|surface address 0 3 1032 4 nan 0
non-finite|surface address 0 3 1032 4 0 nan
outside [-pi/2, pi/2]|surface address 0 3 1032 4 0 -2
int radial|surface address 0 3 1032 1e12 0 0
the parser rejects|surface address 0 3
EOF
reject_index=0
while IFS= read -r reject_case; do
    reject_index=$((reject_index + 1))
    expect=${reject_case%%|*}
    bad=${reject_case#*|}
    printf '%s\n' "$bad" >"$scratch/bad$reject_index.dsl"
    if run_driver run zz_verified --scene "$scratch/bad$reject_index.dsl" \
            >"$scratch/bad$reject_index.out" 2>&1; then
        fail "a scene address the engine rejects was accepted: $bad"
    else
        grep -qF -- "$expect" "$scratch/bad$reject_index.out" ||
            fail "address rejected by the wrong guard, wanted '$expect': $bad"
    fi
done <"$rejects_file"

# The altitude bound is the closed int range, matching the engine, so an altitude
# exactly at INT_MAX must still parse. Pinning it separates the closed interval from
# an open one, which no other case can tell apart.
cat >"$scratch/edge.dsl" <<'EOF'
surface address 0 3 1032 2147483647 0 0
EOF
if run_driver run zz_verified --scene "$scratch/edge.dsl" >"$scratch/edge.out" 2>&1; then
    grep -q 'PROBE verified face=0 u=0 v=64' "$scratch/edge.out" ||
        fail "an altitude at INT_MAX did not resolve the chunk"
else
    fail "an altitude at INT_MAX was rejected, so the bound is not the engine's"
fi

# A malformed address after a valid one must fail, not silently fall back: the engine
# fails the run on the bad line, so the probe would otherwise report the chunk of an
# earlier address the run never ended at.
cat >"$scratch/stale.dsl" <<'EOF'
surface address 0 3 1032 4 0 -1.1
surface address 0 2434 5 3 0
EOF
if run_driver run zz_verified --scene "$scratch/stale.dsl" >"$scratch/stale.out" 2>&1; then
    fail "a malformed address after a valid one was skipped instead of refused"
else
    grep -q 'the parser rejects' "$scratch/stale.out" ||
        fail "a malformed trailing address failed for an unrelated reason"
fi

# Statement syntax the engine accepts must be accepted here: surrounding whitespace
# is not significant and a trailing semicolon is optional on every statement.
cat >"$scratch/indented.dsl" <<'EOF'
   surface address 0 3 1032 4 0 -1.1;
EOF
if run_driver run zz_verified --scene "$scratch/indented.dsl" \
        >"$scratch/indented.out" 2>&1; then
    grep -q 'PROBE verified face=0 u=0 v=64' "$scratch/indented.out" ||
        fail "an indented, semicolon-terminated address did not resolve"
else
    fail "an indented, semicolon-terminated address was rejected"
fi

# Command recognition is case-insensitive in the interpreter, so a wrongly cased
# address is a broken command there, not an ordinary line here.
cat >"$scratch/cased.dsl" <<'EOF'
Surface Address 0 3
EOF
if run_driver run zz_verified --scene "$scratch/cased.dsl" \
        >"$scratch/cased.out" 2>&1; then
    fail "a wrongly cased broken address was skipped instead of refused"
else
    grep -q 'the parser rejects' "$scratch/cased.out" ||
        fail "a wrongly cased broken address failed for an unrelated reason"
fi

# The parser's format string lets its whitespace directive match any run, including a
# tab, so a tab-separated address is still an address command to the engine. Missing
# that would skip the line and fall back to an earlier address.
printf 'surface\taddress 0 3\n' >"$scratch/tabbed.dsl"
if run_driver run zz_verified --scene "$scratch/tabbed.dsl" \
        >"$scratch/tabbed.out" 2>&1; then
    fail "a tab-separated broken address was skipped instead of refused"
else
    grep -q 'the parser rejects' "$scratch/tabbed.out" ||
        fail "a tab-separated broken address failed for an unrelated reason"
fi

# A scanf whitespace directive matches zero characters too, so `surfaceaddress` is the
# same address command to the engine. Pinning it keeps the documented zero-whitespace
# allowance from being narrowed to "at least one" without a test objecting.
printf 'surfaceaddress 0 3\n' >"$scratch/joined.dsl"
if run_driver run zz_verified --scene "$scratch/joined.dsl" \
        >"$scratch/joined.out" 2>&1; then
    fail "a zero-whitespace broken address was skipped instead of refused"
else
    grep -q 'the parser rejects' "$scratch/joined.out" ||
        fail "a zero-whitespace broken address failed for an unrelated reason"
fi

# Leading whitespace is trimmed with isspace too, not with the space-and-tab subset the
# indented case happens to exercise: a form feed in front of a broken address must not
# turn it into an ordinary line.
printf '\fsurface address 0 3\n' >"$scratch/leadspace.dsl"
if run_driver run zz_verified --scene "$scratch/leadspace.dsl" \
        >"$scratch/leadspace.out" 2>&1; then
    fail "a form-feed-prefixed broken address was skipped instead of refused"
else
    grep -q 'the parser rejects' "$scratch/leadspace.out" ||
        fail "a form-feed-prefixed broken address failed for an unrelated reason"
fi

# \f is whitespace to the interpreter, so it is trimmed before the optional
# semicolon is dropped; a hand-listed whitespace set left the semicolon in place.
printf 'surface address 0 3 1032 4 0 -1.1;\f\n' >"$scratch/formfeed.dsl"
if run_driver run zz_verified --scene "$scratch/formfeed.dsl" \
        >"$scratch/formfeed.out" 2>&1; then
    grep -q 'PROBE verified face=0 u=0 v=64' "$scratch/formfeed.out" ||
        fail "a form-feed-terminated address did not resolve"
else
    fail "a form-feed-terminated address was rejected"
fi

# Interpolation is expanded by the interpreter before parsing, and a probe has no
# variables to expand it with, so the refusal must say that rather than blame the
# parser.
cat >"$scratch/interp.dsl" <<'EOF'
surface address 0 ${u} 1032 4 0 -1.1
EOF
if run_driver run zz_verified --scene "$scratch/interp.dsl" \
        >"$scratch/interp.out" 2>&1; then
    fail "an interpolated address was used as if it were a literal one"
else
    grep -q 'interpolation' "$scratch/interp.out" ||
        fail "an interpolated address was not refused for being interpolated"
fi

# A scene with more addresses than the parser holds must be refused, not truncated.
: >"$scratch/many.dsl"
many=0
while [ "$many" -lt 17 ]; do
    many=$((many + 1))
    printf 'surface address 0 3 1032 4 0 -1.1\n' >>"$scratch/many.dsl"
done
if run_driver run zz_verified --scene "$scratch/many.dsl" \
        >"$scratch/many.out" 2>&1; then
    fail "a scene with more addresses than the parser holds was accepted"
else
    grep -q 'more than' "$scratch/many.out" ||
        fail "a 17-address scene failed for an unrelated reason"
fi

# --- build stays clean under the project's flags -----------------------------
if ! run_driver build zz_verified >"$scratch/build.out" 2>&1; then
    fail "building a probe failed"
    sed -n '1,20p' "$scratch/build.out" >&2
elif grep -q 'warning:' "$scratch/build.out"; then
    fail "probe support header produces a warning under the project's flags"
    grep 'warning:' "$scratch/build.out" >&2
fi

# --- a probe name cannot escape its directory --------------------------------
if run_driver new ../zz_escape >"$scratch/escape.out" 2>&1; then
    fail "a probe name containing a path was accepted"
fi

if [ "$failures" -gt 0 ]; then
    printf 'test_probe_tool: %d failure(s)\n' "$failures" >&2
    exit 1
fi
printf 'test_probe_tool: probe driver location guards hold\n'
