#!/bin/sh
# Catch scenes with no game or scene-runner invocation. Follow the literal
# arguments, copies and scene lists used by drivers, without executing them.
# Count a function body only when a command reaches that function.
set -eu
cd "$(dirname "$0")/.."
python3 - <<'PY'
from pathlib import Path
import re
import shlex

scenes = {p.stem for p in Path("tests/scenes").glob("*.dsl")}
reached = set()
drivers = [Path("Makefile"), *Path("mk").glob("*.mk"),
           *Path("tests").glob("*.sh"), *Path("scripts").glob("*.sh")]

def invocation(args):
    """Strip the command wrappers used by these drivers."""
    while args:
        head = args[0].lstrip("@(")
        if head in {"if", "!", "exec", "env"}:
            args = args[1:]
        elif head == "cd" and args[2:3] == ["&&"]:
            args = args[3:]
        elif head == "-u" and len(args) >= 2:
            args = args[2:]
        elif head == "timeout":
            args = args[1:]
            while args and args[0].startswith("--"):
                args = args[1:]
            args = args[1:]  # duration
        else:
            return [head, *args[1:]]
    return []

def list_words(line):
    """Tokenize literal driver lists, keeping shell delimiters separate."""
    lexer = shlex.shlex(line, posix=True, punctuation_chars=");")
    lexer.whitespace_split = True
    return list(lexer)

def brace_delta(line):
    """Count shell group braces, ignoring quotes, comments, and expansions."""
    delta = 0
    quote = None
    escaped = False
    for index, char in enumerate(line):
        if escaped:
            escaped = False
            continue
        if char == "\\" and quote != "'":
            escaped = True
            continue
        if quote:
            if char == quote:
                quote = None
            continue
        if char in "'\"":
            quote = char
            continue
        if char == "#" and (index == 0 or line[index - 1].isspace()):
            break
        if char == "{" and (index == 0 or line[index - 1].isspace()):
            delta += 1
        elif char == "}" and (index == 0 or line[index - 1].isspace()):
            delta -= 1
    return delta

def function_header(line):
    """Return a conventional multiline shell function's name, if present."""
    match = re.match(
        r"^\s*(?:function\s+)?([A-Za-z_][A-Za-z0-9_]*)\s*"
        r"(?:\(\s*\))?\s*\{\s*(?:#.*)?$",
        line,
    )
    return match[1] if match else None

def called_functions(line, functions):
    """Find direct function calls and callbacks registered with trap."""
    names = command_names(line)
    called = [name for name in names if name in functions]
    if names and names[0] == "trap":
        try:
            words = shlex.split(line, comments=True)
        except ValueError:
            words = []
        for word in words[1:]:
            called.extend(name for name in command_names(word)
                          if name in functions)
    return called

def command_names(line):
    """Yield command-position words, not mentions in arguments or comments."""
    lexer = shlex.shlex(line, posix=True, punctuation_chars=";&|()")
    lexer.whitespace_split = True
    lexer.commenters = "#"
    try:
        words = list(lexer)
    except ValueError:  # prose, or an incomplete multiline quote
        return []
    names = []
    command_expected = True
    for word in words:
        if word and all(char in ";&|()" for char in word):
            command_expected = True
            continue
        if word in {"if", "then", "else", "elif", "while", "until", "do", "!"}:
            command_expected = True
            continue
        if not command_expected:
            continue
        if re.match(r"^[A-Za-z_][A-Za-z0-9_]*=", word):
            continue
        names.append(word)
        command_expected = False
    return names

def executable_lines(source):
    """Exclude function bodies unless a command in this file calls them."""
    lines = source.splitlines()
    heredoc_lines = set()
    heredoc = None
    for line_index, line in enumerate(lines):
        if heredoc:
            if line.strip() == heredoc:
                heredoc = None
            else:
                heredoc_lines.add(line_index)
            continue
        if match := re.search(r"<<-?\s*['\"]?(\w+)['\"]?", line):
            heredoc = match[1]
    functions = {}
    function_lines = {}
    excluded = set()
    index = 0
    while index < len(lines):
        if index in heredoc_lines:
            index += 1
            continue
        name = function_header(lines[index])
        if not name:
            index += 1
            continue
        start = index
        depth = brace_delta(lines[index])
        index += 1
        while index < len(lines) and depth > 0:
            if index not in heredoc_lines:
                depth += brace_delta(lines[index])
            index += 1
        end = index
        functions[name] = True
        function_lines[name] = list(range(start + 1, end - 1))
        excluded.update(range(start, end))

    top_level = [line for i, line in enumerate(lines) if i not in excluded]
    reachable = set()
    pending = [name for i, line in enumerate(lines) if i not in excluded and
               i not in heredoc_lines for name in called_functions(line, functions)]
    order = []
    while pending:
        name = pending.pop()
        if name in reachable:
            continue
        reachable.add(name)
        order.append(name)
        for line_index in function_lines[name]:
            if line_index not in heredoc_lines:
                pending.extend(called_functions(lines[line_index], functions))
    return top_level + [lines[i] for name in order for i in function_lines[name]]

for driver in drivers:
    if not driver.is_file() or driver.name == "test_scene_reachability.sh":
        continue
    source = driver.read_text().replace("\\\n", " ")
    # Our drivers use shell arrays and for loops to run batches of scenes.
    values = {}
    paths = {}

    def inputs(arg, bare=False):
        if arg in paths:
            return paths[arg]
        token = arg.rsplit("/", 1)[-1]
        if not bare and "tests/scenes/" not in arg:
            return set()
        stem = token.removesuffix(".dsl")
        if stem.startswith("$"):
            names = values.get(stem[1:].strip("{}"), ())
        else:
            names = [stem]
        return {n.removesuffix(".dsl") for n in names} & scenes

    heredoc = array_name = None
    for line in executable_lines(source):
        if heredoc:
            if line.strip() == heredoc:
                heredoc = None
            continue
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        if array_name is None and (m := re.match(r"^\s*(\w+)=\(", line)):
            array_name = m[1]
            values[array_name] = set()
            line = line[m.end():]
        if array_name is not None:
            words = list_words(line)
            closed = words and words[-1] in {")", ");"}
            values[array_name].update(words[:-1] if closed else words)
            if closed:
                array_name = None
            continue
        if match := re.search(r"<<-?\s*['\"]?(\w+)['\"]?", line):
            heredoc = match[1]
            continue
        if m := re.match(r"^\s*for\s+(\w+)\s+in\s+(.*)", line):
            words = list_words(m[2])
            if ";" in words:
                words = words[:words.index(";")]
            array = re.fullmatch(r'\$\{(\w+)\[@\]\}', words[0]) if len(words) == 1 else None
            values[m[1]] = (set(values.get(array[1], ()))
                            if array and not m[2].startswith("'") else set(words))
            continue
        try:
            args = invocation(shlex.split(line, comments=True))
        except ValueError:  # prose or a multiline quoted string
            continue
        if not args:
            continue
        if m := re.fullmatch(r'(\w+)=\$\(realpath\s+([^()]+)\)', line.strip()):
            paths["$" + m[1]] = inputs(m[2])
        elif m := re.fullmatch(r'(\w+)=(\w+\.dsl)', line.strip()):
            values[m[1]] = {m[2]}
        elif args[0] == "cp" and len(args) == 3:
            paths[args[2]] = inputs(args[1])
        elif args[0].endswith("/run-scene.sh"):
            if "--scene-file" in args:
                i = args.index("--scene-file")
                if i + 1 < len(args):
                    reached.update(inputs(args[i+1]))
            else:
                reached.update(inputs(args[-1], bare=True))
        elif "--debug-script" in args and (
                args[0] in {"$binary", "$game_binary", "$game", "voxelcraft"} or
                args[0].endswith("/voxelcraft")):
            i = args.index("--debug-script")
            if i + 1 < len(args):
                reached.update(inputs(args[i+1].rstrip(")")))

missing = sorted(scenes - reached)
if missing:
    raise SystemExit("scenes nothing invokes:\n  " + "\n  ".join("tests/scenes/"+s+".dsl" for s in missing))
print(f"scene reachability passed: {len(scenes)} scene(s), all referenced")
PY
