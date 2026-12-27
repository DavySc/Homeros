#!/usr/bin/python3
import json, os, sys, time
i, o = sys.stdin.buffer, sys.stdout.buffer
mode = os.environ.get('CSLS_MODE', '')
src = 'namespace System;\n\n' + ''.join('// %d\n' % k for k in range(10)) + 'public sealed partial class String\n{\n}\n'
def say(m, r=None, err=None):
    d = {'jsonrpc': '2.0', 'id': m['id']}
    if err: d['error'] = err
    else: d['result'] = r
    b = json.dumps(d).encode()
    o.write(b'Content-Length: %d\r\n\r\n' % len(b) + b); o.flush()
while True:
    n = 0
    while (l := i.readline().strip()):
        if l.lower().startswith(b'content-length'): n = int(l.split(b':')[1])
    if not n: break
    m = json.loads(i.read(n))
    if 'id' not in m or 'method' not in m: continue
    meth = m['method']
    if meth == 'initialize': say(m, {'capabilities': {'documentSymbolProvider': True, 'definitionProvider': True, 'referencesProvider': True, 'textDocumentSync': 2}})
    elif meth == 'textDocument/documentSymbol':
        if mode == 'err': say(m, err={'code': -32603, 'message': 'bad %s%s%s%s%s%s%s%s%n'})
        else: say(m, [])
    elif meth in ('textDocument/definition', 'textDocument/references'):
        if mode == 'slow': time.sleep(10)
        r = [{'uri': 'csharp:/metadata/projects/T/assemblies/System.Runtime/symbols/System.String.cs', 'range': {'start': {'line': 12, 'character': 28}, 'end': {'line': 12, 'character': 34}}}]
        if mode == 'two': r.append({'uri': 'csharp:/metadata/projects/T/assemblies/System.Runtime/symbols/System.Object.cs', 'range': {'start': {'line': 3, 'character': 2}, 'end': {'line': 3, 'character': 4}}})
        say(m, r)
        if mode == 'die2': os._exit(0)
    elif meth == 'csharp/metadata':
        if mode == 'die': sys.exit(0)
        if mode == 'null': say(m, None)
        elif mode == 'evil': say(m, {'projectName': 'T', 'assemblyName': '../../../../evil', 'symbolName': '../pwned', 'source': src})
        elif mode == 'err2': say(m, err={'code': -1, 'message': 'no'})
        else: say(m, {'projectName': 'T', 'assemblyName': 'System.Runtime', 'symbolName': 'System.String', 'source': src})
    else: say(m, None)
