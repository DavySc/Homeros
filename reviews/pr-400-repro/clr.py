# Speaks homeros-clr's session messages directly (session.h, ask.h): a halt harness for the review of PR 400.
import os, struct, subprocess, select, time, sys
OPEN, RUN, HALT, QUIT, ASK = range(5)
KINDS = {}
def kinds(root):
    import re
    t = open(root + '/src/debug/engine/target.h').read()
    names = re.findall(r'\bTARGET_[A-Z_]+\b', t[t.index('enum {'):t.index('typedef struct { int kind')])
    seen = []
    for n in names:
        if n not in seen: seen.append(n)
    return seen
class Clr:
    def __init__(self, exe, dll, args, root='/home/claude/Homeros', env=None):
        self.names = kinds(root)
        e = dict(os.environ); e.update(env or {})
        self.p = subprocess.Popen([exe], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=e, cwd=os.path.dirname(dll))
        self.buf = b''
        line = ('dotnet "%s" %s' % (dll, args)).encode() + b'\0'
        self.send(struct.pack('<4I', OPEN, 0, 0, 0) + line)
    def send(self, m): self.p.stdin.write(struct.pack('<I', len(m)) + m); self.p.stdin.flush()
    def run(self, how=0, thread=0, at=()):
        m = struct.pack('<4I', RUN, how, thread, len(at)) + b''.join(struct.pack('<Q', a) for a in at) + bytes([255] * len(at))
        self.send(m)
    def halt(self): self.send(struct.pack('<4I', HALT, 0, 0, 0))
    def quit(self): self.send(struct.pack('<4I', QUIT, 0, 0, 0))
    def ask(self, kind, thread=0, text=b'', most=64, tag=7, frame=0, first=0):
        self.send(struct.pack('<4I', ASK, 0, 0, 0) + struct.pack('<6IQ', kind, thread, frame, 0, most, tag, first) + text)
    def event(self, timeout=10):
        """next event: dict, or None at the timeout, or 'eof'"""
        end = time.time() + timeout
        while True:
            if len(self.buf) >= 4:
                n = struct.unpack('<I', self.buf[:4])[0]
                if len(self.buf) >= 4 + n:
                    m = self.buf[4:4 + n]; self.buf = self.buf[4 + n:]
                    kind, thread, addr, code, text, unh, gone, asked, stale, said, tag, answer = struct.unpack('<iIQQQ?7x4?II4x', m[:56])
                    return dict(kind=self.names[kind] if 0 <= kind < len(self.names) else kind, thread=thread, addr=addr, code=code, gone=gone, asked=asked, stale=stale, said=said, tag=tag, extra=m[56:56 + answer])
            left = end - time.time()
            if left <= 0: return None
            r, _, _ = select.select([self.p.stdout], [], [], left)
            if r:
                d = os.read(self.p.stdout.fileno(), 65536)
                if not d: return 'eof'
                self.buf += d
    def stop(self, timeout=10):
        """next event that is not program output or an answer"""
        end = time.time() + timeout
        while True:
            e = self.event(max(0, end - time.time()))
            if e is None or e == 'eof' or not (e['said'] or e['asked']): return e
    def answer(self, timeout=10):
        end = time.time() + timeout
        while True:
            e = self.event(max(0, end - time.time()))
            if e is None or e == 'eof' or e['asked']: return e
    def stack(self, thread):
        self.ask(0, thread)
        e = self.answer()
        if not isinstance(e, dict): return e
        x = e['extra']; out = []
        for i in range(0, len(x), 392):
            addr, line = struct.unpack('<QI', x[i:i + 12])
            name = x[i + 12:i + 104].split(b'\0')[0].decode(); mod = x[i + 104:i + 136].split(b'\0')[0].decode()
            out.append('%s!%s:%d' % (mod, name, line))
        return out
    def threads(self):
        self.ask(4); e = self.answer()
        return list(struct.unpack('<%dI' % (len(e['extra']) // 4), e['extra'])) if isinstance(e, dict) else e
    def places(self, text):
        self.ask(5, text=text.encode() + b'\0'); e = self.answer()
        return list(struct.unpack('<%dQ' % (len(e['extra']) // 8), e['extra'])) if isinstance(e, dict) else e
    def end(self):
        try: self.quit(); self.p.stdin.close()
        except Exception: pass
        try: self.p.wait(15)
        except Exception: self.p.kill()
        return self.p.stderr.read().decode(errors='replace')
