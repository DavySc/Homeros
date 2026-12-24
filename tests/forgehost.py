#!/usr/bin/env python3
"""A stand-in for GitHub and Azure DevOps, for the flows (every name and
number is made up).  forgehost.py [denied] writes ~/.curlrc, which sends
every address curl is given here, serves until ~/forgehost.stop exists, and
logs each question to ~/forgehost.log.  It answers in the two sites' own
formats, only to the login the flow's credential helper gives (one site's sent to the
other is noted in ~/other-login.log); "denied"
turns the first login down, as when a token has ended."""
import http.server, json, os, ssl, subprocess, sys, threading, time

home = os.path.expanduser("~") + "/"
ended = "denied" in sys.argv

def ago(minutes):
    return time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(time.time() - minutes * 60))

DAY = 24 * 60

# --- GitHub ----------------------------------------------------------------

def commit(state, *checks):
    return {"messageHeadline": "Close the ledger faster", "committedDate": ago(40), "statusCheckRollup": {
        "state": state, "contexts": {"nodes": [
            {"name": n, "status": "COMPLETED", "conclusion": c, "checkSuite": {"workflowRun": {"databaseId": 23456789012}}} for n, c in checks]}}}

def pr(number, title, who, state, threads=(), **more):
    return dict({"number": number, "title": title, "url": f"https://github.com/acme/ledger/pull/{number}",
        "body": "Imports now go in batches of 500 rows, so a failed batch no longer rolls back the whole file.",
        "isDraft": False, "createdAt": ago(2 * DAY), "headRefName": "import-batches", "baseRefName": "main",
        "mergeable": "MERGEABLE", "reviewDecision": "REVIEW_REQUIRED", "author": {"login": who},
        "files": {"totalCount": 1, "nodes": [{"path": "src/import.sql", "additions": 18, "deletions": 6}]},
        "comments": {"nodes": []}, "reviewThreads": {"nodes": list(threads)},
        "commits": {"nodes": [{"commit": commit(state, ("tests", state), ("docs", "SUCCESS"))}]}}, **more)

def said(who, text):
    return {"isResolved": False, "path": "src/close.c", "comments": {"nodes": [
        {"author": {"__typename": "User", "login": who}, "body": text}]}}

def github():
    return {"data": {"viewer": {"login": "sam"},
        "repository": {"url": "https://github.com/acme/ledger", "defaultBranchRef": {"name": "main", "target": commit("FAILURE", ("tests", "FAILURE"))}, "ref": None},
        "asked": {"nodes": [pr(412, "Batch the ledger import", "anna", "SUCCESS"), pr(409, "Retry on deadlock", "piet", "FAILURE")]},
        "mine": {"nodes": [pr(405, "Faster month close", "sam", "PENDING", [said("piet", "Why twice?"), said("sam", "Done")])]},
        "todo": {"nodes": [{"number": 399, "title": "Import from the bank", "url": "https://github.com/acme/ledger/issues/399",
                            "body": "Every morning.", "createdAt": ago(9 * DAY), "author": {"login": "anna"}}]}}}

# --- Azure DevOps ----------------------------------------------------------

ME, ANNA, PIET = ({"id": i, "displayName": n} for i, n in (("11", "Sam"), ("22", "Anna"), ("33", "Piet")))

def az_pr(number, title, who, *reviewers):
    return {"pullRequestId": number, "title": title, "createdBy": who, "creationDate": ago(2 * DAY), "description": "Batches of 500 rows.",
            "sourceRefName": "refs/heads/import-batches", "targetRefName": "refs/heads/main", "mergeStatus": "succeeded",
            "isDraft": False, "reviewers": [dict(w, vote=v) for w, v in reviewers]}

def item(number, kind, state, title, comments=0, **fields):
    return {"id": number, "fields": dict({"System.Id": number, "System.WorkItemType": kind, "System.State": state, "System.Title": title,
            "System.CommentCount": comments}, **{k.replace("_", "."): v for k, v in fields.items()})}

def build(number, branch, result):
    return {"id": number, "status": "completed" if result else "inProgress", "result": result, "queueTime": ago(12),
            "definition": {"id": 7, "name": "nightly"}, "sourceBranch": branch}

def states(*pairs):
    return [{"name": n, "category": c} for n, c in pairs]

AGILE = states(("New", "Proposed"), ("Active", "InProgress"), ("Closed", "Completed"))

def azure():
    return [
        ("connectionData", {"authenticatedUser": ME}),
        ("pullRequests/405/threads", {"value": [
            {"id": 1, "status": "active", "threadContext": {"filePath": "/src/close.c"}, "comments": [
                {"author": PIET, "commentType": "text", "content": "Why twice?"}]},
            {"id": 2, "status": "fixed", "comments": [{"author": PIET, "commentType": "text", "content": "Settled"}]}]}),
        ("pullrequests?", {"value": [az_pr(412, "Batch the ledger import", ANNA, (ME, 0), (PIET, 10)), az_pr(409, "Retry on deadlock", PIET, (ME, 0)),
                                     az_pr(405, "Faster month close", ME), az_pr(404, "Not yours", PIET, (ANNA, 0))]}),
        ("git/repositories/ledger", {"id": "abc", "defaultBranch": "refs/heads/main"}),
        ("workitemtypes", {"value": [{"name": n, "states": AGILE} for n in ("User Story", "Bug", "Task")]}),
        ("wiql", {"workItems": [{"id": i} for i in (1799, 1801, 1834, 1790, 1700)]}),
        ("workitemsbatch", {"value": [
            item(1799, "User Story", "Active", "Export per customer", 2, System_Description="<div>As a bookkeeper I want <b>one file</b> per customer &amp; month.</div>"),
            item(1801, "Task", "Active", "Write the export view", System_Parent=1799),
            item(1834, "Bug", "Active", "Totals differ after a rollback"),
            item(1790, "User Story", "New", "Import from the bank"),
            item(1700, "User Story", "Closed", "Long done", 3)]}),
        ("workItems/1799/comments", {"comments": [{"createdBy": ANNA, "text": "<p>Can we leave out closed customers?</p>"}]}),
        ("build/builds?", {"value": [build(90, "refs/heads/main", "failed"), build(89, "refs/heads/main", "succeeded"),
                                     build(88, "refs/pull/409/merge", "failed"), build(87, "refs/pull/405/merge", None)]}),
    ]

# --- builds (tests/flow_build.txt) -----------------------------------------
# The flow's repository p has the commits: the last one's build failed, the
# one two before it passed.  Asked to run its failed jobs again it runs, and
# has passed the second time it is asked for after that.

LOGS = "logs.example"      # where GitHub keeps a job's log: no login may come there
reads = None               # how often the build was asked for since it runs again

def sha(rev):
    return subprocess.run(["git", "-C", os.environ["FLOW_DIR"] + "/p", "rev-parse", rev], check=True, capture_output=True, text=True).stdout.strip()

def log(where, *lines):
    return "\ufeff" + "".join(f"2026-12-24T10:39:{i:02}.1234567Z {line}\r\n" for i, line in enumerate((
        "##[group]Run make test", "make test", "##[endgroup]", f"{where}src/close.c:2:5: warning: unused 'n'",
        "\x1b[31mtwo tests\x1b[0m", *lines, "##[error]Process completed with exit code 2.")))

def gh_job(number, name, how, *steps):
    at = {"started_at": ago(18), "completed_at": ago(12)}
    return dict(at, id=number, name=name, status="completed", conclusion=how,
                steps=[dict(at, name=n, status="completed", conclusion=c) for n, c in steps])

def gh_builds(method, host, path):
    global reads
    if host == LOGS:
        return log("/home/runner/work/ledger/ledger/", "/home/runner/work/ledger/ledger/src/close.c:4:9: error: 'totl' undeclared")
    if path.endswith("/runs/23456789012/rerun-failed-jobs") and method == "POST":
        reads = 0
        return {}
    if path.endswith("/runs/23456789012"):
        how = "failure"
        if reads is not None:
            reads += 1
            how = None if reads < 2 else "success"
        return {"name": "ledger-ci", "head_branch": "main", "head_sha": sha("HEAD"), "status": "completed" if how else "in_progress",
                "conclusion": how, "workflow_id": 7, "created_at": ago(18), "run_started_at": ago(18), "updated_at": ago(12)}
    if "/runs/23456789012/jobs" in path:
        bad = "failure" if reads is None else "success"
        return {"jobs": [gh_job(71, "docs", "success", ("Build the manual", "success")),
                         gh_job(72, "tests", bad, ("Check out", "success"), ("Run make test", bad), ("Upload", "skipped"))]}
    if "/workflows/7/runs?branch=main&status=success" in path:
        return {"workflow_runs": [{"head_sha": sha("HEAD~2"), "updated_at": ago(3 * DAY)}]}
    if path.endswith("/jobs/72/logs"):
        return f"https://{LOGS}/72?sig=x"

def az_builds(method, path):
    global reads
    if "builds/90/stages/Test?" in path and method == "PATCH":
        reads = 0
        return {}
    if "builds/90?" in path:
        how = "failed"
        if reads is not None:
            reads += 1
            how = None if reads < 2 else "succeeded"
        return {"definition": {"id": 7, "name": "nightly"}, "sourceBranch": "refs/heads/main", "sourceVersion": sha("HEAD"),
                "status": "completed" if how else "inProgress", "result": how, "queueTime": ago(18), "startTime": ago(18), "finishTime": ago(12)}
    if "builds/90/timeline" in path:
        def record(i, up, kind, name, result, start, **more):
            return dict({"id": i, "parentId": up, "type": kind, "name": name, "state": "completed", "result": result,
                         "startTime": ago(start), "finishTime": ago(12), "log": {"id": 12}}, **more)
        return {"records": [record("t2", "j1", "Task", "Test the ledger", "failed", 15), record("j1", "p1", "Job", "Linux", "failed", 18),
                            record("s1", None, "Stage", "All tests", "failed", 18, identifier="Test"), record("p1", "s1", "Phase", "x", "failed", 18),
                            record("s2", None, "Stage", "Lint", "succeeded", 19, identifier="Lint"),
                            record("t1", "j1", "Task", "Compile", "succeeded", 17), record("c1", "s1", "Checkpoint", "x", "succeeded", 18)]}
    if "definitions=7&branchName=refs/heads/main&resultFilter=succeeded" in path:
        return {"value": [{"sourceVersion": sha("HEAD~2"), "finishTime": ago(3 * DAY)}]}
    if "builds/90/logs/12?" in path:
        return log("/__w/1/s/", "Failed Totals.Round")
    if "test/runs?buildUri=vstfs:///Build/Build/90&" in path:
        return {"value": [{"id": 5}]}
    if "test/Runs/5/results?outcomes=Failed" in path:
        return {"value": [{"testCaseTitle": "Totals round up", "errorMessage": "Expected 3, got 2\r\nat x", "stackTrace":
                           "   at Check.Equal() in D:\\a\\1\\s\\lib\\check.cs:line 9\r\n   at Totals.Round() in D:\\a\\1\\s\\src\\close.c:line 4"}]}

class Site(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def answer(self):
        global ended
        self.rfile.read(int(self.headers.get("Content-Length", 0)))
        with open(home + "forgehost.log", "a") as f:
            f.write(f"{self.command} {self.headers['Host']}{self.path}\n")
        hub = self.headers["Host"] == "api.github.com"
        known = self.headers.get("Authorization") == ("Bearer made-up" if hub else "Basic c2FtOm1hZGUtdXA=")
        other = self.headers.get("Authorization", "").startswith("Basic" if hub else "Bearer")
        if other:
            open(home + "other-login.log", "a").write(self.headers["Host"] + "\n")
        code, body = 404, {"message": "Not here"}
        if self.headers["Host"] == LOGS:
            hub, known = True, "Authorization" not in self.headers
        if ended or not known:
            code, body, ended = (401, {"message": "Bad credentials"}, False) if hub else (302, {}, False)
        elif (a := gh_builds(self.command, self.headers["Host"], self.path) if hub else az_builds(self.command, self.path)) is not None:
            code, body = 302 if isinstance(a, str) and a.startswith("https:") else 200, a
        elif hub and "graphql" in self.path:
            code, body = 200, github()
        elif hub:
            pass
        else:
            for part, a in azure():
                if part in self.path:
                    code, body = 200, a
                    break
        text = (body if isinstance(body, str) else json.dumps(body)).encode() if code != 302 else b"<html>Object moved</html>"
        self.send_response(code)
        if code == 302 and body:
            self.send_header("Location", body)
        self.send_header("Content-Length", str(len(text)))
        self.end_headers()
        self.wfile.write(text)

    do_GET = do_POST = do_PATCH = answer

    def log_message(self, *a):
        pass

subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "2", "-subj", "/CN=stand-in",
                "-keyout", home + "key.pem", "-out", home + "cert.pem"], check=True, capture_output=True)
server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Site)
tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
tls.load_cert_chain(home + "cert.pem", home + "key.pem")
server.socket = tls.wrap_socket(server.socket, server_side=True)
if os.fork():          # the flow goes on once the server listens
    os._exit(0)
os.setsid()
for fd in range(3):
    os.dup2(os.open(os.devnull, os.O_RDWR), fd)
with open(home + ".curlrc", "w") as f:
    f.write(f'connect-to = "::127.0.0.1:{server.server_port}"\nnoproxy = "*"\ninsecure\n')
threading.Thread(target=server.serve_forever, daemon=True).start()
end = time.time() + 600
while time.time() < end and not os.path.exists(home + "forgehost.stop"):
    time.sleep(0.05)
