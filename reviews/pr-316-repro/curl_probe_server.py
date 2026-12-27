import http.server, sys, threading
log = open('/tmp/e/log.txt', 'a')
class H(http.server.BaseHTTPRequestHandler):
    def go(self):
        body = self.rfile.read(int(self.headers.get('Content-Length', 0)))
        log.write(f"port={self.server.server_port} {self.command} {self.path} host={self.headers.get('Host')} auth={self.headers.get('Authorization')} body={body!r}\n"); log.flush()
        if self.path.startswith('/redir'):
            self.send_response(302); self.send_header('Location', self.path.split('to=')[1]); self.send_header('Content-Length', '0'); self.end_headers(); return
        t = b'{"ok":1}'
        self.send_response(200); self.send_header('Content-Length', str(len(t))); self.end_headers(); self.wfile.write(t)
    do_GET = do_POST = do_PATCH = go
    def log_message(self, *a): pass
for port in (18081, 18082):
    s = http.server.ThreadingHTTPServer(('127.0.0.1', port), H)
    threading.Thread(target=s.serve_forever, daemon=True).start()
import time; time.sleep(600)
