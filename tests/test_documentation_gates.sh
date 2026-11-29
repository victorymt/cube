#!/bin/sh
# Exercise rejection paths in private repositories: an unstaged correction
# must not hide a broken staged document, and a rejected record must not
# overwrite its evidence. An orphan scene must fail even if a comment names it;
# scenes in uncalled functions are unreachable, while invoked helper chains count.
# HTML-looking text in inline code must not satisfy a Markdown fragment link.
set -eu
repo=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
cd "$scratch"
mkdir -p docs tests/scenes
git init -q
git config user.name fixture
git config user.email fixture@localhost
printf 'check-docs:\n\t@grep -qx valid README.md\n' > Makefile
printf 'valid\n' > README.md
git add Makefile README.md
git -c core.hooksPath=/dev/null commit -qm fixture
printf 'broken\n' > README.md
git add README.md
printf 'valid\n' > README.md
if sh "$repo/tools/git-hooks/pre-commit" >hook.log 2>&1; then exit 1; fi
grep -q 'documentation gate failed' hook.log
git add README.md
sh "$repo/tools/git-hooks/pre-commit"
printf '%s\n' '{"roots":["README.md"],"indexes":["README.md"],"documents":{"README.md":{"trackCode":true,"anchors":["missing"],"recipes":["make unknown"]}}}' > docs/doc-claims.json
cp docs/doc-claims.json registry.before
if node "$repo/scripts/check-docs-truth.mjs" --record >record.log 2>&1; then exit 1; fi
grep -q 'missing anchor' record.log
grep -q 'unknown recipe' record.log
cmp registry.before docs/doc-claims.json

cp "$repo/tests/test_scene_reachability.sh" tests/
touch tests/scenes/landform_replay.dsl
# A fixture creating a same-named file must not become its execution route.
printf '%s\n' 'touch tests/scenes/landform_replay.dsl' > tests/example.sh
printf '%s\n' 'echo "$binary" --debug-script tests/scenes/landform_replay.dsl' >> tests/example.sh
printf '# landform_replay\n' >> Makefile
if sh tests/test_scene_reachability.sh >scene.log 2>&1; then exit 1; fi
grep -q 'scenes nothing invokes' scene.log
printf 'replay:\n\tscripts/run-scene.sh --scene-file tests/scenes/landform_replay.dsl\n' >> Makefile
sh tests/test_scene_reachability.sh

touch tests/scenes/quoted.dsl tests/scenes/single.dsl tests/scenes/direct.dsl tests/scenes/comment_only.dsl
cat >> tests/example.sh <<'SH'
cat <<'EXAMPLE'
scenes=(comment_only)
EXAMPLE
scenes=("quoted" # comment_only ) is never executed
        'single')
for scene in "${scenes[@]}"; do
    scripts/run-scene.sh "$scene"
done
for scene in "direct"; do
    scripts/run-scene.sh "$scene"
done
SH
if sh tests/test_scene_reachability.sh >scene.log 2>&1; then exit 1; fi
printf 'scenes nothing invokes:\n  tests/scenes/comment_only.dsl\n' >expected.log
diff -u expected.log scene.log
printf 'scripts/run-scene.sh comment_only\n' >> tests/example.sh
sh tests/test_scene_reachability.sh

touch tests/scenes/function_route.dsl
cat >> tests/example.sh <<'SH'
run_fixture_route() {
    run_fixture_scene
}
run_fixture_scene() {
    scripts/run-scene.sh --scene-file tests/scenes/function_route.dsl
}
SH
if sh tests/test_scene_reachability.sh >scene.log 2>&1; then exit 1; fi
grep -Fq 'tests/scenes/function_route.dsl' scene.log
printf 'run_fixture_route\n' >> tests/example.sh
sh tests/test_scene_reachability.sh

cat > README.md <<'MD'
# hello_world

[heading](#hello_world)

A literal `<!--` and a longer span ``a ` <!-- [example](not-a-file.md)``.

A span can start on one line `and ignore
[a literal link](not-a-file.md) on the next`.

- A list item can also start a span `and ignore
  [a literal link](not-a-file.md) before closing it`.

> A quoted paragraph can `continue
> [a literal link](not-a-file.md) inside the same span`.


<!-- an actual comment with ` backticks

[ignored](no-file.md) -->
MD
node "$repo/scripts/check-docs.mjs" --root .
printf '\nShow `<!--` literally.\n\n[broken](missing.md)\n' >> README.md
if node "$repo/scripts/check-docs.mjs" --root . >prose.log 2>&1; then exit 1; fi
grep -q 'dead link  -> missing.md' prose.log
cat > README.md <<'MD'
- First item has a stray `
- [broken in next item](missing-item.md) and another `

1. Parent
   1. Nested item opens `
   2. [broken in nested item](missing-nested.md) followed by `

# Heading with a stray `
[broken after heading](missing-heading.md) and another `

| table cell with an unmatched ` |
| [broken between table rows](missing-table.md) and another `
MD
if node "$repo/scripts/check-docs.mjs" --root . >prose.log 2>&1; then exit 1; fi
grep -Fq 'README.md:2  dead link  -> missing-item.md' prose.log
grep -Fq 'README.md:6  dead link  -> missing-nested.md' prose.log
grep -Fq 'README.md:9  dead link  -> missing-heading.md' prose.log
grep -Fq 'README.md:12  dead link  -> missing-table.md' prose.log
cat > README.md <<'MD'
# Heading with `<a id="not-an-anchor">` in inline code

[broken fragment](#not-an-anchor)

<a id="real-anchor"></a>

[valid fragment](#real-anchor)
MD
if node "$repo/scripts/check-docs.mjs" --root . >anchor.log 2>&1; then exit 1; fi
grep -Fq 'dead anchor  -> #not-an-anchor' anchor.log
sed '/broken fragment/d' README.md > README.fixed.md
mv README.fixed.md README.md
node "$repo/scripts/check-docs.mjs" --root .
echo 'documentation gate rejection tests passed'
