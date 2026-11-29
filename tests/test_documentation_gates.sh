#!/bin/sh
# Exercise rejection paths in private repositories: an unstaged correction
# must not hide a broken staged document, and a rejected record must not
# overwrite its evidence. An orphan scene must fail even if a comment names it.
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
printf '# landform_replay\n' >> Makefile
if sh tests/test_scene_reachability.sh >scene.log 2>&1; then exit 1; fi
grep -q 'scenes nothing invokes' scene.log
echo 'documentation gate rejection tests passed'
