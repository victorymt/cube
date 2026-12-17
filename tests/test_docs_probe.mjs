// Run with node --test tests/test_docs_probe.mjs. The stub records every DSL
// file and models abort-on-error, without opening a window or a GPU context.
import assert from 'node:assert/strict'
import { spawnSync } from 'node:child_process'
import { existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from 'node:fs'
import { tmpdir } from 'node:os'
import { join } from 'node:path'
import { test } from 'node:test'
import { fileURLToPath } from 'node:url'

const probe = fileURLToPath(new URL('../scripts/docs-probe.mjs', import.meta.url))
const ready = 'DEBUG_CONTROL ready mode=dsl commands=surface,stream'
const commands = [
  { command: 'surface debug home', expect: 'DEBUG_CONTROL surface debug ok' },
  { command: 'stream audit 2', expect: 'DEBUG_CONTROL stream audit' }
]

function run(t, { fields = ['a', 'b', 'c'], smoke = commands, flags = [], display = true, fault = '' } = {}) {
  const root = mkdtempSync(join(tmpdir(), 'probe fixture '))
  t.after(() => rmSync(root, { recursive: true, force: true }))
  for (const dir of ['docs', 'scripts', 'tmp']) mkdirSync(join(root, dir))
  const doc = ['## Runtime namespaces', ...fields.map(name => '| `' + name + '` | number |'), ready]
  writeFileSync(join(root, 'docs/debug-dsl.md'), doc.join('\n'))
  const registry = { documents: { 'docs/debug-dsl.md': { probe: { commands: smoke } } } }
  writeFileSync(join(root, 'docs/doc-claims.json'), JSON.stringify(registry))
  writeFileSync(join(root, 'scripts/run-scene.sh'), `
set -eu
while (($#)); do
  case $1 in
    --scene-file) scene=$2 ;;
    --run-dir) out=$2 ;;
  esac
  shift 2
done
printf '%s\\n' "$scene" >> attempts
if [[ -n \${out:-} ]]; then mkdir -p "$out"; exec > "$out/game.log"; fi
if [[ $FAULT != no-ready ]]; then echo "${ready}$([[ $FAULT == drift ]] && echo ',new')"; fi
n=0
while IFS= read -r line; do
  ((++n))
  echo "$line" >> executed
  case "$line" in
    'let '*' = gone.'*)
      echo "DEBUG_SCRIPT error source=file line=$n column=1 code=undefined message=undefined variable '\${line##* }'"
      exit 3 ;;
    'let '*) [[ $FAULT != crash ]] || exit 9 ;;
    '${commands[0].command}')
      if [[ $FAULT == command ]]; then echo "DEBUG_SCRIPT error source=file line=$n column=1 code=callback"; exit 3; fi
      if [[ $FAULT == mixed ]] && grep -q '^let ' "$scene"; then exit 9; fi
      echo '${commands[0].expect}' ;;
    '${commands[1].command}') [[ $FAULT == silent ]] || echo '${commands[1].expect}' ;;
    'exit 0') [[ $FAULT == incomplete ]] || echo 'DEBUG_SCRIPT exit code=0' ;;
  esac
done < "$scene"
`)
  const result = spawnSync(process.execPath, [probe, '--root', root, '--binary', process.execPath, '--json', ...flags], {
    encoding: 'utf8', env: { ...process.env, TMPDIR: join(root, 'tmp'), FAULT: fault,
      XDG_RUNTIME_DIR: root, WAYLAND_DISPLAY: display ? 'stub' : '' }
  })
  assert.equal(result.error, undefined)
  assert.equal(result.stderr, '')
  const path = join(root, 'attempts')
  const attempts = existsSync(path) ? readFileSync(path, 'utf8').trimEnd().split('\n') : []
  const executed = attempts.length ? readFileSync(join(root, 'executed'), 'utf8') : ''
  return { ...JSON.parse(result.stdout), code: result.status, attempts, executed, tmp: join(root, 'tmp') }
}

test('one boot covers every unique field, ready and smoke commands in order', t => {
  const fields = Array.from({ length: 526 }, (_, i) => `sample.field_${i}`)
  fields.push('a.b', 'a_b', 'probe_a_b')
  const result = run(t, { fields: [...fields, 'a.b'], flags: ['--keep', '--verbose'] })
  assert.equal(result.code, 0)
  assert.equal(result.status, 'passed')
  assert.equal(result.resolved, fields.length)
  assert.equal(result.attempts.length, 1)
  const text = readFileSync(result.attempts[0], 'utf8')
  const lets = [...text.matchAll(/^let (\S+) = (\S+)$/gm)]
  assert.deepEqual(lets.map(row => row[2]), fields)
  const vars = new Set(lets.map(row => row[1]))
  assert.equal(vars.size, fields.length)
  assert.ok(fields.every(name => !vars.has(name)))
  assert.ok(text.endsWith('surface debug home\nstream audit 2\nexit 0\n'))
  assert.ok(result.messages.includes(`probed ${fields.length}/${fields.length}`))
})

test('explicit batches cap field count and cleanup removes temporary files', t => {
  const result = run(t, { flags: ['--batch', '2', '--verbose'], smoke: [] })
  assert.equal(result.code, 0)
  assert.equal(result.resolved, 3)
  assert.equal(result.attempts.length, 2)
  assert.ok(result.messages.includes('probed 2/3'))
  assert.deepEqual(readdirSync(result.tmp), [])
})

test('each undefined field has its own documentation line and later fields run', t => {
  const result = run(t, { fields: ['a', 'gone.x', 'gone.y', 'b'], flags: ['--keep'] })
  assert.equal(result.code, 1)
  assert.equal(result.resolved, 2)
  assert.equal(result.failures.length, 2)
  assert.match(result.failures[0], /debug-dsl.md:3 +gone.x/)
  assert.match(result.failures[1], /debug-dsl.md:4 +gone.y/)
  assert.match(result.executed, / = b\n/)
  assert.match(result.executed, /stream audit 2\n/)
})

test('when both fields and commands fail the probe executes every later check', t => {
  const result = run(t, { fields: ['gone.x'], fault: 'command' })
  assert.equal(result.code, 1)
  assert.equal(result.resolved, 0)
  assert.equal(result.failures.length, 2)
  assert.match(result.failures[0], /debug-dsl.md:2 +gone.x/)
  assert.match(result.failures[1], /surface debug home.*code=callback/)
  assert.match(result.executed, /stream audit 2\nexit 0/)
})

test('a large namespace splits before the file loader byte limit', t => {
  const fields = Array.from({ length: 1100 }, (_, i) => `name_${i}_${'a'.repeat(960)}`)
  const result = run(t, { fields, flags: ['--keep'] })
  assert.equal(result.code, 0)
  assert.equal(result.resolved, fields.length)
  assert.equal(result.attempts.length, 2)
  for (const attempt of result.attempts) assert.ok(readFileSync(attempt).length <= 1024 * 1024)
  assert.equal(result.executed.match(/^stream audit 2$/gm)?.length, 1)
})

test('ready and command replies remain mandatory', t => {
  for (const [fault, diagnostic] of [['no-ready', /printed no/], ['drift', /drifted/],
    ['silent', /stream audit 2/], ['command', /code=callback/]]) {
    const result = run(t, { fault })
    assert.equal(result.code, 1)
    assert.equal(result.resolved, 3)
    assert.match(result.failures.join('\n'), diagnostic)
  }
})

test('a crash or missing DSL exit fails even when isolated retries succeed', t => {
  for (const fault of ['crash', 'incomplete', 'mixed']) {
    const result = run(t, { fault })
    assert.equal(result.code, 1)
    assert.equal(result.status, 'failed')
    assert.match(result.failures.join('\n'), /did not finish/)
    if (fault === 'crash') assert.equal(result.resolved, 0)
  }
})

test('invalid batch sizes and missing display never start the game', t => {
  for (const flags of [['--batch'], ['--batch', '0'], ['--batch', '1.5'], ['--batch', 'bad']]) {
    const result = run(t, { flags })
    assert.equal(result.code, 2)
    assert.equal(result.attempts.length, 0)
  }
  for (const required of [false, true]) {
    const result = run(t, { display: false, flags: required ? ['--require-display'] : [] })
    assert.equal(result.code, required ? 1 : 0)
    assert.equal(result.status, required ? 'failed' : 'skipped')
    assert.equal(result.attempts.length, 0)
  }
})
