'use strict'
const vscode = require('vscode')
const { fields, commands } = require('./catalog.json')

exports.activate = context => {
  const language = 'voxelcraft-dsl'
  const provider = {
    provideCompletionItems(document, position) {
      const before = document.lineAt(position.line).text.slice(0, position.character)
      if (/^\s*#/.test(before)) return []
      const prefix = before.match(/[\w.]*$/)[0]
      const start = position.translate(0, -prefix.length)
      const atStart = before.trimStart() === prefix
      const choices = atStart ? commands : Object.keys(fields)
      const kind = atStart ? vscode.CompletionItemKind.Function : vscode.CompletionItemKind.Field
      return choices.filter(name => name.startsWith(prefix)).map(name => {
        const item = new vscode.CompletionItem(name, kind)
        item.range = new vscode.Range(start, position)
        item.documentation = fields[name] || 'Voxelcraft debug command'
        return item
      })
    },
    provideHover(document, position) {
      const range = document.getWordRangeAtPosition(position, /[a-z_]\w*(?:\.\w+)+/i)
      if (!range) return
      const name = document.getText(range)
      if (fields[name]) return new vscode.Hover('`' + name + '`\n\n' + fields[name], range)
    }
  }
  context.subscriptions.push(
    vscode.languages.registerCompletionItemProvider(language, provider, '.'),
    vscode.languages.registerHoverProvider(language, provider)
  )
}
