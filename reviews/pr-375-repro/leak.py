# Everything the editor writes to the terminal, read strictly: CSI sequences, OSC 2 and
# OSC 52 ended by BEL or ST, CR LF, and UTF-8 text without control characters.  Anything
# else is reported.  The file's name and text hold terminal commands; the keys walk the
# places that show a name or text: status line, messages, tab line, file manager, pickers,
# command line, search, the terminal pane.
import os, sys, tempfile, re
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from drive import run
H = sys.argv[1]
def strict(out):
    bad = []; i = 0; n = len(out)
    while i < n:
        b = out[i]
        if b == 27:
            if out[i+1:i+2] == b'[':
                j = i + 2
                while j < n and not (0x40 <= out[j] <= 0x7e): j += 1
                i = j + 1; continue
            if out[i+1:i+2] == b']':
                j = i + 2
                while j < n and out[j] != 7 and out[j:j+2] != b'\x1b\\': j += 1
                body = out[i+2:j]
                if not re.fullmatch(rb'2;[^\x00-\x1f\x7f]*|52;c;[A-Za-z0-9+/=]*', body) or re.search(rb'\xc2[\x80-\x9f]', body): bad.append(('OSC', out[i:j+2][:60]))
                elif body.startswith(b'52;'): bad.append(('CLIP', body[:40])) if b'ZXZpbA' in body else None
                i = j + (1 if out[j:j+1] == b'\x07' else 2); continue
            bad.append(('ESC', out[max(0, i-20):i+20])); i += 1; continue
        if b in (13, 10) and i >= n - 400: i += 1; continue   # the shell's lines after the editor left
        if b < 32 or b == 127: bad.append(('C0', out[max(0, i-20):i+20])); i += 1; continue
        if b == 0xc2 and i + 1 < n and out[i+1] < 0xa0: bad.append(('C1', out[max(0, i-20):i+20])); i += 2; continue
        if b >= 0x80:
            k = 2 if b >> 5 == 6 else 3 if b >> 4 == 14 else 4 if b >> 3 == 30 else 0
            try: out[i:i+k].decode('utf-8') if k else (_ for _ in ()).throw(UnicodeDecodeError('utf-8', b'', 0, 1, ''))
            except UnicodeDecodeError: bad.append(('NOT-UTF8', out[max(0, i-20):i+20])); i += 1; continue
            i += k; continue
        i += 1
    return bad
evil = b'\x1b]52;c;ZXZpbA==\x07'
names = [b'a' + evil + b'b', b'n\x7f\xc2\x9b0;x\xc2\x9c', b'q\x1bcq', b'r\x1b[2Jr\x08\x08', b'l\nm', b'\x9d52;c;ZXZpbA==\x9c', b't\tt\x07', b'e\xcc\x81\x1b]2;z\x07']
text = b'line ' + evil + b'\x7f\xc2\x9b\x1bc \x9b\n' + b'\x1b[31mred\x0b\x0c\x00x\n' + b'e\xcc\x81\x1b\xcc\x81 \xe2\x80\x8d\x1b zwj\n'
total = 0
for nm in names:
    d = tempfile.mkdtemp()
    env = dict(os.environ, HOME=d, XDG_STATE_HOME=d, XDG_DATA_HOME=d, XDG_CONFIG_HOME=d, TERM='xterm-256color', SHELL='/bin/sh')
    open(os.path.join(d.encode(), nm), 'wb').write(text)
    open(d + '/plain.txt', 'w').write('x\n')
    os.mkdir(os.path.join(d.encode(), b'dir' + nm))
    keys = [b':w\r', b'yy', b'jyy', b'p', b'/\x16\x1b]52;c;ZXZpbA==\x16\x07\r', b'/nothere\x16\x1bc\r', b':echo "\x16\x1bc"\r', b':ls\r', b'\r', b':e plain.txt\r', b'\x1e', b':e \t', b'\t', b'\x1b', b' e', b'j', b'j', b'\r', b'\x1b', b' 52', b'gt', b'gt', b' ff', nm[:1], b'\r', b'\x1b', b' fg', b'line', b'\x1b', b':vsplit\r', b':split\r', b'ix\x16\x1b]52;c;ZXZpbA==\x16\x07\x1b', b'v$', b'\x1b', b':s/x/\x16\x1bc/\r', b'u', b'qaq', b'g\x07', b'ga', b'\x1a'[:0] or b'K',
            b'\x1b', b'\x1c' + b'.', b"printf '\\033]52;c;ZXZpbA==\\a\\033]2;T\\a\\233\\n'; ls\r", 0.5, b'\x1b']
    out = run([H.encode(), b'-t', nm], keys, env=env, cwd=d, settle=0.25)
    bad = strict(out); total += len(bad)
    print(nm, len(out), 'bytes;', len(bad), 'bad', bad[:3])
print('total bad:', total)
