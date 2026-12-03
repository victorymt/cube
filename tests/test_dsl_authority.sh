#!/bin/sh
# DSL command decoding belongs to the DSL parser and nowhere else.
#
# A probe added in tools/probe decoded `surface address` itself and got the field
# order wrong: the engine's statement is FACE U V ALTITUDE YAW PITCH and the probe
# read body/face/u/v/radial, resolving the seam scene to another cube face. Its own
# test encoded the wrong values, so it kept reporting success.
#
# Two earlier versions of this check were written and both passed on shapes they were
# meant to catch, so the shapes are listed here rather than left to memory:
#
#   1. command in the format string, one line   sscanf(t, "surface address %d", ...)
#   2. command split from the parse call        strncmp(t, "surface address ", 16)
#                                               sscanf(t + 16, "%d", ...)
#   3. call formatted like the parser itself    sscanf(
#                                                 t,
#                                                 "surface address %d", ...)
#
# The first version only handled 1. The second handled 1 and 2 and missed 3. This one
# reassembles whole statements, so 1 and 3 are one path and both have fixtures in
# tests/test_dsl_authority_selftest.sh. Shape 2 is not covered: see the note below.
#
# What counts as decoding: a command literal inside a `scanf`-family format string
# (`sscanf`, `fscanf`, `vsscanf`, `vfscanf`), including when the call wraps. Comments,
# reply strings and tests asserting on output never contain one, so they stay legal.
#
# Not covered, and deliberately: a decoder that compares the command prefix with
# `strncmp` and then parses only the remainder. That shape is textually identical to
# the runtime-field dispatch in src/app/game_debug*.c, which compares field names like
# `world.seed` against input; a rule broad enough to catch the first flags several
# hundred legitimate lines. Detecting it needs dataflow, not a grep. The check used to
# claim that coverage and reported a pass on exactly that shape, which is worse than
# saying it cannot.
#
# Also not covered: a tokenizer that walks characters without any scanf call.
set -eu

cd "$(dirname -- "$0")/.."

python3 - "$@" <<'PY'
import re
import sys
from pathlib import Path

parser = Path("src/core/debug_control.c")
roots = ["src", "tools", "tests", "docs"]
decoders = ("sscanf", "fscanf", "vsscanf", "vfscanf")
# A statement can wrap; the parser's own calls reach three lines. The window bounds
# how far a decoder call may run before the terminator, so a runaway file cannot
# swallow the rest of itself.
MAX_STATEMENT_LINES = 12
failures = 0


def fail(message):
    global failures
    print(f"test_dsl_authority: {message}", file=sys.stderr)
    failures += 1


def die(message):
    print(f"test_dsl_authority: {message}", file=sys.stderr)
    sys.exit(2)


for root in roots:
    if not Path(root).is_dir():
        die(f"scan root is missing: {root}")
if not parser.is_file():
    die(f"missing parser {parser}")

parser_lines = parser.read_text(encoding="utf-8", errors="replace").splitlines()


def statements(lines):
    """Yield (first_line_number, joined_text) for each C statement.

    A statement starts at a line that names a decoder call and runs to the line that
    closes it with a semicolon. That is deliberately loose: it only has to keep a
    call and its arguments together, not to parse C.
    """
    index = 0
    total = len(lines)
    while index < total:
        line = lines[index]
        if not any(re.search(rf"\b{name}\s*\(", line) for name in decoders):
            index += 1
            continue
        start = index
        buffer = [line]
        # Count parentheses so a nested call does not end the statement early.
        depth = line.count("(") - line.count(")")
        while depth > 0 and index + 1 < total and index - start < MAX_STATEMENT_LINES:
            index += 1
            buffer.append(lines[index])
            depth += lines[index].count("(") - lines[index].count(")")
        yield start + 1, " ".join(buffer)
        index += 1


# Command names, taken from the parser so the list cannot drift from it. Two sources:
# the first word of the first string literal in a parse call, and the first word of a
# literal compared against the line itself. The second is needed because a sizeable
# group of commands is decoded only that way -- `fly on`, `pause`, `screenshot`,
# `status`, `stream profile`, `quit` and others -- and those names never appear in a
# scanf format. Comparing against `line` is what separates a command from a parsed
# value like `strcmp(value, "temperate")`.
commands = set()
for _, statement in statements(parser_lines):
    literal = re.search(r'"([A-Za-z][A-Za-z0-9_]*)', statement)
    if literal:
        commands.add(literal.group(1))
for line in parser_lines:
    for match in re.finditer(
            r'\b(?:strcmp|strncmp|strcasecmp|strncasecmp)\s*\(\s*line\s*,\s*"'
            r'([A-Za-z][A-Za-z0-9_]*)', line):
        commands.add(match.group(1))
if len(commands) < 10:
    die(f"read only {len(commands)} command(s) from {parser}; "
        "the extraction no longer matches the parser, so this check would pass on "
        "anything")
print(f"test_dsl_authority: {len(commands)} DSL command name(s) taken from {parser}")

command_literals = tuple(f'"{name}' for name in sorted(commands))

sources = []
for root in roots:
    for suffix in ("*.c", "*.h"):
        sources.extend(Path(root).rglob(suffix))
sources = sorted({path for path in sources if path != parser})
if not sources:
    die(f"found no C sources under: {', '.join(roots)}")

for path in sources:
    try:
        lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
    except OSError as error:
        die(f"cannot read {path}: {error}")
    for line_number, statement in statements(lines):
        if not any(literal in statement for literal in command_literals):
            continue
        # A literal that only appears in a comment is not decoding anything.
        without_comment = statement.split("//")[0]
        if not any(literal in without_comment for literal in command_literals):
            continue
        matched = next(literal for literal in command_literals
                       if literal in without_comment)
        name = matched[1:]
        excerpt = " ".join(statement.split())[:160]
        fail(f'the "{name}" command is decoded outside {parser}: '
             f"{path}:{line_number}: {excerpt}")

if failures:
    print(f"test_dsl_authority: {failures} command(s) decoded outside the parser",
          file=sys.stderr)
    print("test_dsl_authority: call the parser instead -- DebugControlParseText "
          "works without a game -- or add the command to it. A second decoder "
          "guesses the field order, and its tests then encode the guess.",
          file=sys.stderr)
    sys.exit(1)

print("test_dsl_authority: every DSL command is decoded in one place")
PY
