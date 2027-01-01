"""A ClickHouse server behind a proxy, for tests/flow_sql_ch.txt: for half a
second every KILL QUERY finds nothing, as when it reaches another server than
the statement (PR 389's review) or comes before it.  Its port goes into the
file chport, a byte for each KILL into chkills."""
import http.client, http.server, time

kills = []


class H(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def do_POST(self):
        body = self.rfile.read(int(self.headers["Content-Length"]))
        if body.startswith(b"KILL"):
            kills.append(time.monotonic())
            with open("chkills", "w") as f:
                f.write("k" * len(kills))
            if kills[-1] - kills[0] < 0.5:
                body = body.replace(b"homeros-", b"nobody-")
        c = http.client.HTTPConnection("127.0.0.1", 8123)
        c.request("POST", self.path, body, {k: v for k, v in self.headers.items() if k.startswith("X-")})
        r = c.getresponse()
        answer = r.read()
        self.send_response(r.status)
        for k, v in r.getheaders():
            if k.startswith("X-"):
                self.send_header(k, v)
        self.send_header("Transfer-Encoding", "chunked")
        self.end_headers()
        self.wfile.write((b"%x\r\n%s\r\n" % (len(answer), answer) if answer else b"") + b"0\r\n\r\n")


s = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H)
with open("chport", "w") as f:
    f.write(str(s.server_address[1]))
s.serve_forever()
