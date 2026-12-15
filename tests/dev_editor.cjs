// Exercise the generated extension in a small, offline VS Code API stub.
const assert = require('node:assert/strict')
const path = require('node:path')
const extension = require('node:module').createRequire(path.join(process.argv[2], 'extension.js'))
const source = require('node:fs').readFileSync(extension.resolve('./extension.js'), 'utf8')
const api = {
  languages: {
    registerCompletionItemProvider: (_, provider) => provider,
    registerHoverProvider: (_, provider) => provider
  },
  CompletionItemKind: { Function: 1, Field: 2 },
  CompletionItem: class { constructor(label) { this.label = label } },
  Range: class { constructor(start) { this.start = start } },
  Hover: class { constructor(text) { this.text = text } }
}
const plugin = {}
require('node:vm').runInNewContext(source, {
  exports: plugin, require: name => name === 'vscode' ? api : extension(name)
})
const subscriptions = []
plugin.activate({ subscriptions })
const [completion, hover] = subscriptions
const complete = text => completion.provideCompletionItems({ lineAt: () => ({ text }) }, {
  line: 0, character: text.length, translate: (_, delta) => text.length + delta
})
assert.ok(complete('  surf').some(item => item.label === 'surface'))
assert.equal(complete('# stream.').length, 0)
const field = complete('assert stream.surf').find(item => item.label === 'stream.surface_ready')
assert.equal(field.range.start, 'assert '.length)
const doc = { getWordRangeAtPosition: () => ({}), getText: () => field.label }
assert.ok(hover.provideHover(doc, {}).text.includes(field.documentation))
