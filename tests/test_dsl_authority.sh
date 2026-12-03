#!/bin/sh
# DSL command parsing belongs to the DSL parser and nowhere else.
#
# A probe added in tools/probe parsed `surface address` with its own
# sscanf("surface address %d %d %d %lf %lf %lf") and got the field order wrong:
# the engine's statement is FACE U V ALTITUDE YAW PITCH, the probe read it as
# body/face/u/v/radial, and it resolved the seam scene to another cube face. Its
# own test enshrined the wrong values, so it kept reporting success. Nothing
# pointed at the duplicate parser, because a second parser is not an error in C.
#
# This check makes it one. `sscanf(line, "<command> ...")` is the shape every DSL
# command takes, so the format string is a reliable signal: a command literal that
# appears in an sscanf format outside the parser means someone is re-decoding a
# statement the parser already owns, and their field order is a guess until proven
# otherwise.
#
# What it allows: anything that merely mentions a command -- comments, error and
# reply strings, tests asserting on output. Only sscanf format strings are checked.
#
# Not covered: a hand-rolled tokenizer that splits the line itself instead of
# calling sscanf. That is a second shape of the same defect and would need its own
# rule.
set -eu

cd "$(dirname -- "$0")/.."

parser="src/core/debug_control.c"
failures=0

fail() {
    printf 'test_dsl_authority: %s\n' "$*" >&2
    failures=$((failures + 1))
}

test -r "$parser" || {
    printf 'test_dsl_authority: missing %s\n' "$parser" >&2
    exit 2
}

# The command names the parser decodes, taken from the parser itself so this check
# cannot drift from it: every sscanf format whose first token is a bare word is a
# command. The `<` in the sort keeps the list stable.
commands_file=$(mktemp)
trap 'rm -f "$commands_file"' EXIT
sed -n 's/.*sscanf([^"]*, *"\([a-z][a-z_]*\) .*/\1/p' "$parser" |
    sort -u >"$commands_file"
command_count=$(grep -c . "$commands_file" || true)
if [ "$command_count" -lt 10 ]; then
    printf 'test_dsl_authority: read only %s command(s) from %s\n' \
        "$command_count" "$parser" >&2
    printf 'test_dsl_authority: the extraction pattern no longer matches the parser\n' >&2
    exit 2
fi
printf 'test_dsl_authority: %s DSL command name(s) taken from %s\n' \
    "$command_count" "$parser"

# Every other C source, including the probe tooling, must not re-parse them.
findings=0
while IFS= read -r command; do
    hits=$(grep -rn --include=*.c --include=*.h -F "sscanf" src tools 2>/dev/null |
        grep -v "^$parser:" |
        grep -F "\"$command " || true)
    if [ -n "$hits" ]; then
        printf 'test_dsl_authority: %s re-parses the "%s" command outside %s:\n' \
            "a second parser" "$command" "$parser" >&2
        printf '%s\n' "$hits" | sed 's/^/    /' >&2
        findings=$((findings + 1))
    fi
done <"$commands_file"

if [ "$findings" -gt 0 ]; then
    printf 'test_dsl_authority: %s command(s) parsed outside the parser\n' \
        "$findings" >&2
    printf 'test_dsl_authority: call the parser, or add the command to it. A second\n' >&2
    printf 'test_dsl_authority: decoder guesses the field order and its tests then\n' >&2
    printf 'test_dsl_authority: encode the guess instead of the engine.\n' >&2
    failures=$((failures + findings))
fi

if [ "$failures" -gt 0 ]; then
    printf 'test_dsl_authority: %d failure(s)\n' "$failures" >&2
    exit 1
fi
printf 'test_dsl_authority: every DSL command is parsed in one place\n'
