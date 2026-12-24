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

# --- what a review changes, kept while the server runs. ~/forgehost.lose:
# the next change is made but its answer never comes; ~/forgehost.push: a
# command that runs while a vote is made, the author's push

made = {"threads": [], "answers": {}, "settled": {}, "vote": 0}

def once(name):
    try:
        with open(home + "forgehost." + name) as f:
            text = f.read()
        os.remove(home + "forgehost." + name)
        return text or "yes"
    except FileNotFoundError:
        return ""

def change_github(asked):
    q, v = asked["query"], asked["variables"]
    if "olveReviewThread(" in q:
        made["settled"][v["i"]] = "unresolve" not in q
        return {"data": {}}
    if v["c"] != commit_of("refs/pull/412/head"):
        return {"data": None, "errors": [{"message": "commitOID is not part of the pull request"}]}
    for t in v["t"]:
        made["threads"].append(on(t["path"], t["line"], [comment(100 + len(made["threads"]), "sam", t["body"], 0)], side=t["side"], node=f"new{len(made['threads'])}"))
    for i in range(sum(k[0] == "i" for k in v)):
        made["answers"].setdefault(v[f"i{i}"], []).append(comment(200 + i, "sam", v[f"a{i}"], 0))
    if v["e"] == "APPROVE":
        made["vote"] = 1
    return {"data": {"addPullRequestReview": {"clientMutationId": None}}}

def change_azure(method, path, body):
    path = path.split("?")[0]
    if "/reviewers/" in path:
        if once_push := once("push"):
            subprocess.run(once_push, shell=True, check=True, cwd=os.environ["FLOW_DIR"], capture_output=True)
        made["vote"] = body["vote"]
    elif method == "PATCH":
        made["settled"][path.split("/")[-1]] = body["status"]
    elif path.endswith("/comments"):
        made["answers"].setdefault(path.split("/")[-2], []).append(body)
    else:
        made["threads"].append(body)
    return {}

def github(asked):
    if "pullRequest(number" in asked:
        return pull_github()
    if '"mutation' in asked:
        return change_github(json.loads(asked))
    return {"data": {"viewer": {"login": "sam"},
        "repository": {"url": "https://github.com/acme/ledger", "defaultBranchRef": {"name": "main", "target": commit("FAILURE", ("tests", "FAILURE"))}, "ref": None},
        "asked": {"nodes": [pr(412, "Batch the ledger import", "anna", "SUCCESS"), pr(409, "Retry on deadlock", "piet", "FAILURE")]},
        "mine": {"nodes": [pr(405, "Faster month close", "sam", "PENDING", [said("piet", "Why twice?"), said("sam", "Done")])]},
        "todo": {"nodes": [{"number": 399, "title": "Import from the bank", "url": "https://github.com/acme/ledger/issues/399",
                            "body": "Every morning.", "createdAt": ago(9 * DAY), "author": {"login": "anna"}}]}}}

# --- one pull request (flow_pr.txt) ----------------------------------------
# its diff is Git's: the flow's repository has the commits, as refs/pull/412

def commit_of(ref):
    return subprocess.run(["git", "-C", os.environ["FLOW_DIR"] + "/hub.git", "rev-parse", ref], capture_output=True, text=True).stdout.strip()

def comment(number, who, text, minutes=120):
    return {"databaseId": number, "author": {"login": who}, "body": text, "createdAt": ago(minutes)}

def on(path, line, comments, side="RIGHT", resolved=False, outdated=False, node=None):
    node = node or f"node{comments[0]['databaseId']}"
    return {"id": node, "isResolved": made["settled"].get(node, resolved), "isOutdated": outdated, "path": path, "line": line, "originalLine": line or 4,
            "diffSide": side, "comments": {"nodes": comments + made["answers"].get(node, [])}}

def pull_github():
    """~/forgehost.pr, when it is there, has fields to answer in place of these"""
    new = json.load(open(home + "forgehost.pr")) if os.path.exists(home + "forgehost.pr") else {}
    return {"data": {"viewer": {"login": "sam"}, "repository": {"pullRequest": dict({"id": "PR_1", "isCrossRepository": False, "title": "Batch the ledger import", "state": "OPEN", "isDraft": False,
        "body": "Imports now go in batches of 500 rows.", "createdAt": ago(2 * DAY), "author": {"login": "anna"},
        "headRefName": "import-batches", "baseRefName": "main", "mergeable": "MERGEABLE", "reviewDecision": "REVIEW_REQUIRED",
        "headRefOid": commit_of("refs/pull/412/head"), "baseRefOid": commit_of("main"),
        "baseRef": {"refUpdateRule": {"requiredApprovingReviewCount": 2}}, "latestOpinionatedReviews": {"nodes": [{"author": {"login": "sam"}, "state": "APPROVED"}] if made["vote"] else []},
        "commits": {"nodes": [{"commit": {"statusCheckRollup": {"state": "SUCCESS"}}}]},
        "comments": {"nodes": [comment(1, "piet", "Good idea.")]}, "reviews": {"nodes": [comment(2, "piet", "")]},
        "reviewThreads": {"nodes": [
            on("import.sql", 2, [comment(3, "piet", "What happens when @total is NULL?")]),
            on("import.sql", 2, [comment(4, "anna", "It never ended.")], side="LEFT"),
            on("import.sql", None, [comment(5, "piet", "Name this better."), comment(6, "anna", "Renamed.")], resolved=True, outdated=True),
            on("gone.sql", 7, [comment(7, "piet", "Still needed?")])] + made["threads"]}}, **new)}}}

def pull_azure():
    def said(who, text, kind="text"):
        return {"author": who, "commentType": kind, "content": text, "publishedDate": ago(120)}
    def thread(number, status, where, *comments):
        return {"id": number, "status": made["settled"].get(str(number), status), "threadContext": where,
                "comments": list(comments) + [said(ME, c["content"]) for c in made["answers"].get(str(number), [])]}
    def rule(kind, status, **settings):
        return {"status": status, "configuration": {"isEnabled": True, "isBlocking": True, "settings": settings,
                "type": {"id": kind, "displayName": "Work item linking"}}}
    return [
        ("policy/evaluations?artifactId=vstfs:///CodeReview/CodeReviewId/0a1b/412&", {"value": [
            rule("fa4e907d-c16b-4a4c-9dfa-4906e5d171dd", "approved", minimumApproverCount=2),
            rule("0609b952-1397-4640-95ec-e00a01b2c241", "running", buildDefinitionId=7),
            rule("40e92b44-2fe1-4dd6-b3d8-74a9c21d0c6e", "rejected")]}),
        ("pullRequests/412/threads?$iteration=2&", {"value": [
            thread(1, "pending", {"filePath": "/import.sql", "rightFileStart": {"line": 2, "offset": 1}, "rightFileEnd": {"line": 2, "offset": 9}},
                   said(PIET, "What happens when @total is NULL?"), dict(said(PIET, "Sent too soon"), isDeleted=True)),
            thread(2, "active", {"filePath": "/import.sql", "leftFileStart": {"line": 2, "offset": 1}, "leftFileEnd": {"line": 2, "offset": 9}},
                   said(ANNA, "It never ended.")),
            thread(3, "fixed", None, said(PIET, "Good idea.")),
            thread(4, "active", None, said(ANNA, "Piet voted 10", "system"))] + [
                thread(100 + i, "active", t["threadContext"], said(ME, t["comments"][0]["content"])) for i, t in enumerate(made["threads"])]}),
        ("pullRequests/412/iterations/2/changes", {"changeEntries": [{"changeTrackingId": 1, "item": {"path": "/import.sql"}},
                                                                     {"changeTrackingId": 2, "item": {"path": "/notes.txt"}}]}),
        ("pullRequests/412/iterations", {"value": [
            {"id": 1, "sourceRefCommit": {"commitId": "0" * 40}, "commonRefCommit": {"commitId": "0" * 40}},
            {"id": 2, "sourceRefCommit": {"commitId": commit_of("import-batches")}, "commonRefCommit": {"commitId": commit_of("main")}}]}),
        ("pullRequests/412?", dict(az_pr(412, "Batch the ledger import", ANNA, (ME, made["vote"]), (PIET, 10)), status="active",
                                   repository={"project": {"id": "0a1b"}})),
    ]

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
    return pull_azure() + [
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

class Site(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def answer(self):
        global ended
        asked = self.rfile.read(int(self.headers.get("Content-Length", 0))).decode()
        with open(home + "forgehost.log", "a") as f:
            f.write(f"{self.command} {self.headers['Host']}{self.path}\n")
        if self.command != "GET":
            with open(home + "forgehost.sent", "a") as f:
                f.write(f"{self.command} {self.path.split('?')[0]} {asked}\n")
        hub = self.headers["Host"] == "api.github.com"
        known = self.headers.get("Authorization") == ("Bearer made-up" if hub else "Basic c2FtOm1hZGUtdXA=")
        other = self.headers.get("Authorization", "").startswith("Basic" if hub else "Bearer")
        if other:
            open(home + "other-login.log", "a").write(self.headers["Host"] + "\n")
        code, body = 404, {"message": "Not here"}
        if ended or not known:
            code, body, ended = (401, {"message": "Bad credentials"}, False) if hub else (302, {}, False)
        elif hub:
            code, body = 200, github(asked)
        elif self.command != "GET" and "/pullRequests/" in self.path:
            code, body = 200, change_azure(self.command, self.path, json.loads(asked))
        else:
            for part, a in azure():
                if part in self.path:
                    code, body = 200, a
                    break
        if ("mutation" in asked or self.command in ("PUT", "PATCH") or "/threads" in self.path and self.command == "POST") and once("lose"):
            self.connection.unwrap().close()
            return
        text = json.dumps(body).encode() if code != 302 else b"<html>Object moved</html>"
        self.send_response(code)
        self.send_header("Content-Length", str(len(text)))
        self.end_headers()
        self.wfile.write(text)

    do_GET = do_POST = do_PUT = do_PATCH = answer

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
