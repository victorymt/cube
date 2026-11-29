#!/bin/sh
# Catch scenes with no game or scene-runner invocation. Follow the literal
# arguments, copies and scene lists used by our drivers, without executing them.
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

for driver in drivers:
    if not driver.is_file() or driver.name == "test_scene_reachability.sh":
        continue
    source = driver.read_text().replace("\\\n", " ")
    # Our drivers use shell arrays and for loops to run batches of scenes.
    values = {}
    paths = {}
    for var, items in re.findall(r"^\s*(\w+)=\(([^)]*)\)", source, re.M):
        values.setdefault(var, set()).update(items.split())
    for var, items in re.findall(r"^\s*for (\w+) in ([^;\n]+)", source, re.M):
        array = re.fullmatch(r'"?\$\{(\w+)\[@\]\}"?', items)
        values.setdefault(var, set()).update(values.get(array[1], ()) if array else items.split())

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

    heredoc = None
    for line in source.splitlines():
        if heredoc:
            if line.strip() == heredoc:
                heredoc = None
            continue
        if match := re.search(r"<<-?\s*['\"]?(\w+)['\"]?", line):
            heredoc = match[1]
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
