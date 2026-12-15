"""Generate a standalone VS Code language extension from the checked-out DSL."""
import json
from pathlib import Path
import shutil
import subprocess
import tempfile

from .common import HOME
from .dsl import build_checker, catalog

LANG = 'voxelcraft-dsl'
SNIPPETS = {
    'wait until': 'wait until ${1:stream.surface_ready} timeout ${2:1800}',
    'wait frames': 'wait frames ${1:30}',
    'assert': 'assert ${1:game.screen == "playing"}',
    'let': 'let ${1:origin} = ${2:player.position}',
    'repeat': 'repeat ${1:2} {\n  ${2:screenshot}\n}',
    'surface address': 'surface address ${1:0} ${2:4095} ${3:2048} ${4:1} ${5:0} ${6:-0.8}',
    'exit': 'exit ${1:0}',
}


def lookup(args):
    for name, description in sorted(catalog().items()):
        if args.query.lower() in name:
            print(f'{name}\t{description}')


def generate(args):
    with tempfile.TemporaryDirectory() as tmp:
        binary = Path(tmp) / 'parser'
        build_checker(binary)
        groups = subprocess.check_output([binary], input=b'exit 0\n').decode().splitlines()[0]
        commands = groups.split('\t')[-1].split(',')
    names = catalog()
    package = dict(name=LANG, displayName='Voxelcraft Debug DSL', version='0.1.0',
                   publisher='voxelcraft', engines={'vscode': '^1.75.0'}, main='./extension.js',
                   activationEvents=[f'onLanguage:{LANG}'], contributes={
                       'languages': [dict(id=LANG, aliases=['Voxelcraft DSL'], extensions=['.dsl'],
                                          configuration='./language.json')],
                       'grammars': [dict(language=LANG, scopeName='source.voxelcraft',
                                         path='./dsl.tmLanguage.json')],
                       'snippets': [dict(language=LANG, path='./snippets.json')],
                   })
    grammar = dict(scopeName='source.voxelcraft', patterns=[
        dict(name='comment.line.number-sign', match=r'^\s*#.*$'),
        dict(name='string.quoted.double', match=r'"(?:[^"\\]|\\.)*"'),
        dict(name='keyword.control', match=r'\b(?:let|assert|wait|until|timeout|frames|repeat|exit)\b'),
        dict(name='support.function', match=r'^\s*(?i:' + '|'.join(commands) + r')\b'),
        dict(name='variable.other.property', match=r'\b[a-z_]\w*(?:\.\w+)+'),
        dict(name='constant.language', match=r'\b(?:true|false)\b'),
        dict(name='constant.numeric', match=r'(?<!\w)-?\d+(?:\.\d+)?(?:[eE][+-]?\d+)?\b'),
    ])
    dest = args.output
    if dest:
        dest = dest.absolute()
        dest.mkdir(parents=True)
    else:
        HOME.mkdir(parents=True, exist_ok=True)
        dest = Path(tempfile.mkdtemp(prefix='editor-', dir=HOME))
    files = {'package.json': package, 'dsl.tmLanguage.json': grammar,
             'language.json': {'comments': {'lineComment': '#'}, 'brackets': [['{', '}'], ['[', ']'], ['(', ')']]},
             'snippets.json': {k: dict(prefix=k, body=v.splitlines()) for k, v in SNIPPETS.items()},
             'catalog.json': dict(fields=names, commands=commands)}
    for name, data in files.items():
        (dest / name).write_text(json.dumps(data, ensure_ascii=False, indent=2) + '\n')
    shutil.copyfile(Path(__file__).with_name('extension.js'), dest / 'extension.js')
    print(dest)
