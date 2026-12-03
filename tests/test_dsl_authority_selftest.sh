#!/bin/sh
# The DSL authority gate decides whether another file is decoding DSL commands. If
# its own detection rots it prints a pass, which is the failure mode that matters:
# the first two versions of it did exactly that, on shapes they were written for.
#
# Scope: the gate's own outcomes against fixtures, so its failure path is in the
# repository instead of a one-off manual check. Each case builds a small tree with a
# fake parser and one candidate file, then runs a copy of the gate inside it.
#
# The gate locates its repository from its own path, so copying it into the fixture
# is enough to point it at the fixture. No game, no display, no build.
set -eu

cd "$(dirname -- "$0")/.."

gate=tests/test_dsl_authority.sh
test -r "$gate" || {
    printf 'test_dsl_authority_selftest: missing %s\n' "$gate" >&2
    exit 2
}

scratch=$(mktemp -d)
failures=0

cleanup() {
    rm -rf "$scratch"
}
trap cleanup EXIT INT TERM

fail() {
    printf 'test_dsl_authority_selftest: %s\n' "$*" >&2
    failures=$((failures + 1))
}

# A fake parser: enough single-word commands to clear the gate's sentinel, written
# the way the real parser writes them.
write_parser() {
    mkdir -p "$1/src/core"
    cat >"$1/src/core/debug_control.c" <<'EOF'
static int Parse(const char *line)
{
    int a = 0, b = 0;
    double c = 0.0;
    char t = 0;
    if (sscanf(line, "alpha one %d %c", &a, &t) == 2) return 1;
    if (sscanf(line, "bravo two %d %d %c", &a, &b, &t) == 3) return 2;
    if (sscanf(line, "charlie three %lf %c", &c, &t) == 2) return 3;
    int n = sscanf(
        line,
        "delta four %d %c", &a, &t);
    if (n == 2) return 4;
    if (sscanf(line, "echo five %d %c", &a, &t) == 2) return 5;
    if (sscanf(line, "fox six %d %c", &a, &t) == 2) return 6;
    if (sscanf(line, "golf seven %d %c", &a, &t) == 2) return 7;
    if (sscanf(line, "hotel eight %d %c", &a, &t) == 2) return 8;
    if (sscanf(line, "india nine %d %c", &a, &t) == 2) return 9;
    if (sscanf(line, "juliet ten %d %c", &a, &t) == 2) return 10;
    if (strcmp(line, "kilo eleven") == 0) return 11;
    return 0;
}
EOF
    mkdir -p "$1/src/app" "$1/tools" "$1/tests" "$1/docs"
}

# Run the gate inside a fixture tree; prints its exit code.
gate_in() {
    mkdir -p "$1/tests"
    cp "$gate" "$1/tests/test_dsl_authority.sh"
    # The copy computes its root from its own location, one level up.
    if (cd "$1" && sh tests/test_dsl_authority.sh >"$1/out.txt" 2>&1); then
        printf '0'
    else
        printf '%s' "$?"
    fi
}

# --- a clean tree passes ------------------------------------------------------
clean="$scratch/clean"
write_parser "$clean"
cat >"$clean/src/app/dispatch.c" <<'EOF'
/* Reading runtime field names is not decoding a statement. */
static int Lookup(const char *name)
{
    if (strcmp(name, "world.seed") == 0) return 1;
    if (strncmp(name, "stream.cube.", 12u) == 0) return 2;
    return 0;
}
EOF
case_status=$(gate_in "$clean")
[ "$case_status" = "0" ] ||
    fail "the gate rejected a tree that only reads runtime field names (exit $case_status)"

# --- a command in a one-line scanf format is rejected -------------------------
oneline="$scratch/oneline"
write_parser "$oneline"
cat >"$oneline/src/app/dup.c" <<'EOF'
static int Decode(const char *line)
{
    int a = 0; char t = 0;
    return sscanf(line, "alpha one %d %c", &a, &t);
}
EOF
case_status=$(gate_in "$oneline")
[ "$case_status" = "1" ] ||
    fail "the gate accepted a one-line decoder (exit $case_status)"
grep -q 'decoded outside' "$oneline/out.txt" 2>/dev/null ||
    fail "the gate rejected the one-line decoder without naming the reason"

# --- a command in a wrapped scanf format is rejected -------------------------
wrapped="$scratch/wrapped"
write_parser "$wrapped"
cat >"$wrapped/tools/dup.c" <<'EOF'
static int Decode(const char *line)
{
    int a = 0; char t = 0;
    int n = sscanf(
        line,
        "bravo two %d %d %c", &a, &a, &t);
    return n;
}
EOF
case_status=$(gate_in "$wrapped")
[ "$case_status" = "1" ] ||
    fail "the gate accepted a decoder whose format string is on the next line (exit $case_status)"

# --- a command the parser decodes by comparison, not by scanf, is still covered --
# `kilo eleven` never appears in a scanf format, so it is only a command if the gate
# reads the parser's compare calls too. Without that it is unprotected.
strcmpcmd="$scratch/strcmpcmd"
write_parser "$strcmpcmd"
cat >"$strcmpcmd/src/app/dup.c" <<'EOF'
static int Decode(const char *line, char *out)
{
    return sscanf(line, "kilo eleven %7s", out);
}
EOF
case_status=$(gate_in "$strcmpcmd")
[ "$case_status" = "1" ] ||
    fail "the gate accepted a decoder for a command the parser decodes by comparison (exit $case_status)"
grep -q '"kilo"' "$strcmpcmd/out.txt" 2>/dev/null ||
    fail "the gate rejected the compare-decoded command without naming it"

# --- a missing scan root is an error, not a pass ------------------------------
# The fixture keeps a real source file, or an empty scan would be refused by the
# "found no C sources" branch instead and this case would pass for the wrong reason.
noroot="$scratch/noroot"
write_parser "$noroot"
cp "$clean/src/app/dispatch.c" "$noroot/src/app/dispatch.c"
rm -rf "$noroot/tools"
case_status=$(gate_in "$noroot")
[ "$case_status" = "2" ] ||
    fail "the gate did not refuse a missing scan root (exit $case_status)"
grep -q 'scan root is missing' "$noroot/out.txt" 2>/dev/null ||
    fail "the gate refused the missing scan root for an unrelated reason"

# --- a parser it cannot read commands from is an error, not a pass -----------
noncommands="$scratch/emptyp"
write_parser "$noncommands"
cp "$clean/src/app/dispatch.c" "$noncommands/src/app/dispatch.c"
cat >"$noncommands/src/core/debug_control.c" <<'EOF'
static int Parse(const char *line)
{
    int a = 0;
    return sscanf(line, "%d", &a);
}
EOF
case_status=$(gate_in "$noncommands")
[ "$case_status" = "2" ] ||
    fail "the gate did not refuse a parser it read no commands from (exit $case_status)"
grep -q 'read only' "$noncommands/out.txt" 2>/dev/null ||
    fail "the gate refused the empty parser for an unrelated reason"

if [ "$failures" -gt 0 ]; then
    printf 'test_dsl_authority_selftest: %d failure(s)\n' "$failures" >&2
    exit 1
fi
printf 'test_dsl_authority_selftest: the gate detects, accepts and refuses as documented\n'
