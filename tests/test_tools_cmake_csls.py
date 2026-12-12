#!/usr/bin/python3
"""A stand-in for csharp-ls (0.28.0) in test_tools_cmake: its recorded
documentSymbol answer for s/tests/T.cs (test_tools_cmake_cs.json), and gd
into framework code as it answers once the client asks for csharp:/ URIs
(experimental.csharp.metadataUris; else no place, measured): the URI, then
csharp/metadata's decompiled source (shortened)."""
import json, os, sys
i, o = sys.stdin.buffer, sys.stdout.buffer
here = os.path.dirname(os.path.realpath(__file__))
uris = False
src = 'namespace System;\n\n' + ''.join('// %d\n' % k for k in range(10)) + 'public sealed partial class String\n{\n}\n'
while True:
    n = 0
    while (l := i.readline().strip()):
        if l.lower().startswith(b'content-length'): n = int(l.split(b':')[1])
    if not n: break
    m = json.loads(i.read(n))
    if 'id' not in m or 'method' not in m: continue
    meth, p = m['method'], m.get('params') or {}
    if meth == 'initialize':
        uris = p['capabilities'].get('experimental', {}).get('csharp', {}).get('metadataUris') is True
        r = {'capabilities': {'documentSymbolProvider': True, 'definitionProvider': True, 'textDocumentSync': 2}}
    elif meth == 'textDocument/documentSymbol': r = json.load(open(os.path.join(here, 'test_tools_cmake_cs.json')))
    elif meth == 'textDocument/definition':
        r = [{'uri': 'csharp:' + os.environ['T'] + '/s/tests/T.csproj/decompiled/System.String.cs',
              'range': {'start': {'line': 12, 'character': 28}, 'end': {'line': 12, 'character': 34}}}] if uris else []
    elif meth == 'csharp/metadata':
        r = {'projectName': 'T', 'assemblyName': 'System.Runtime', 'symbolName': 'System.String', 'source': src}
    else: r = None
    b = json.dumps({'jsonrpc': '2.0', 'id': m['id'], 'result': r}).encode()
    o.write(b'Content-Length: %d\r\n\r\n' % len(b) + b); o.flush()
