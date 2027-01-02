#!/usr/bin/python3
"""A stand-in for csharp-ls (0.28.0) in test_tools_cmake: its recorded
documentSymbol answer for s/tests/T.cs (test_tools_cmake_cs.json), and gd
into framework code as it answers once the client asks for csharp:/ URIs
(experimental.csharp.metadataUris; else no place, measured): the URI, then
csharp/metadata's decompiled source (shortened). By hand, after the
reviews of PR 335: U.cs's symbols, answered late (a generic class, a name
outside ASCII, a class in an interface, as csharp-ls names them); E.cs's an
error holding a %; gd in V1.cs, V2.cs and V3.cs a decompiled file named out
of the folder (by its assembly, the assembly "..", its symbol), in
W.cs two places in two framework files."""
import json, os, sys, time
i, o = sys.stdin.buffer, sys.stdout.buffer
here = os.path.dirname(os.path.realpath(__file__))
uris = False
def sym(name, kind, a, z, line, col, kids=None, detail=None):
    s = {'name': name, 'kind': kind, 'range': {'start': {'line': a, 'character': 0}, 'end': {'line': z, 'character': 0}},
         'selectionRange': {'start': {'line': line, 'character': col}, 'end': {'line': line, 'character': col + 1}}}
    if kids: s['children'] = kids
    if detail: s['detail'] = detail
    return s
src = 'namespace System;\n\n' + ''.join('// %d\n' % k for k in range(10)) + 'public sealed partial class String\n{\n}\n'
while True:
    n = 0
    while (l := i.readline().strip()):
        if l.lower().startswith(b'content-length'): n = int(l.split(b':')[1])
    if not n: break
    m = json.loads(i.read(n))
    if 'id' not in m or 'method' not in m: continue
    meth, p = m['method'], m.get('params') or {}
    file = p.get('textDocument', {}).get('uri', '')
    if meth == 'initialize':
        uris = p['capabilities'].get('experimental', {}).get('csharp', {}).get('metadataUris') is True
        r = {'capabilities': {'documentSymbolProvider': True, 'definitionProvider': True, 'textDocumentSync': 2}}
    elif meth == 'textDocument/documentSymbol' and file.endswith('/E.cs'):
        b = json.dumps({'jsonrpc': '2.0', 'id': m['id'], 'error': {'code': -32603, 'message': 'bad %s%s%s%s%n'}}).encode()
        o.write(b'Content-Length: %d\r\n\r\n' % len(b) + b); o.flush()
        continue
    elif meth == 'textDocument/documentSymbol' and file.endswith('/U.cs'):
        time.sleep(0.3)   # the cursor moves meanwhile
        r = [sym('U.cs', 1, 0, 17, 0, 0, [sym('Tests', 3, 0, 17, 0, 10, [
            sym('Gen', 5, 2, 6, 2, 13, [sym('InGeneric()', 6, 4, 5, 4, 23)]),
            sym('Überprüfung', 5, 6, 10, 6, 13, [sym('Prüft()', 6, 8, 9, 8, 23)]),
            sym('I', 11, 10, 17, 10, 17, [sym('Deep', 5, 12, 16, 12, 17, [sym('T3()', 6, 14, 15, 14, 27)])])], 'Shop.Tests')])]
    elif meth == 'textDocument/documentSymbol': r = json.load(open(os.path.join(here, 'test_tools_cmake_cs.json')))
    elif meth == 'textDocument/definition':
        one = lambda f, l: {'uri': 'csharp:' + os.environ['T'] + '/s/tests/T.csproj/decompiled/' + f,
                            'range': {'start': {'line': l, 'character': 28}, 'end': {'line': l, 'character': 34}}}
        r = ([] if not uris else [one('System.String.cs', 12), one('System.Int32.cs', 12)] if file.endswith('/W.cs')
             else [one('Evil%s.cs' % file[-4], 12)] if file[-6:-4] == '/V' else [one('System.String.cs', 12)])
    elif meth == 'csharp/metadata':
        name = file.rsplit('/', 1)[-1][:-3]
        a, n = {'Evil1': ('../../evil', 'pwned'), 'Evil2': ('..', 'pwned'), 'Evil3': ('System.Runtime', '../pwned')}.get(name, ('System.Runtime', name))
        r = {'projectName': 'T', 'assemblyName': a, 'symbolName': n, 'source': src}
    else: r = None
    b = json.dumps({'jsonrpc': '2.0', 'id': m['id'], 'result': r}).encode()
    o.write(b'Content-Length: %d\r\n\r\n' % len(b) + b); o.flush()
