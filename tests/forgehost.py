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

def issue(number, title, state, *who, **more):
    return dict({"number": number, "title": title, "state": state, "url": f"https://github.com/Acme/ledger/issues/{number}",
                 "assignees": {"nodes": [{"login": w} for w in who]}}, **more)

def github_issue():
    """Issue 399 (story.c)"""
    said = [{"author": {"__typename": t, "login": w}, "body": b, "createdAt": ago(a)} for t, w, b, a in (
        ("User", "anna", "Can you start this week?", 3 * DAY), ("User", "sam", "Yes, with the *largest* bank.", DAY + 90), ("Bot", "stale", "No news", 60))]
    pulls = [{"number": n, "title": t, "url": f"https://github.com/acme/{r}/pull/{n}", "state": s, "isDraft": n == 406, "reviewDecision": d,
              "commits": {"nodes": [{"commit": {"statusCheckRollup": {"state": c}}}]}} for n, t, r, s, d, c in (
        (405, "Faster month close", "ledger", "OPEN", "CHANGES_REQUESTED", "PENDING"), (406, "Try the bank's test server", "ledger", "OPEN", "REVIEW_REQUIRED", "SUCCESS"), (12, "Read the bank's file", "tools", "MERGED", None, "SUCCESS"))]
    return {"data": {"viewer": {"login": "sam"}, "repository": {"issue": issue(399, "Import from the bank", "OPEN", "sam",
        body="Every morning, before anyone starts.", createdAt=ago(9 * DAY), author={"login": "anna"}, milestone={"title": "January"},
        issueType={"name": "Feature"}, parent=issue(390, "Less typing", "OPEN"), subIssuesSummary={"completed": 1},
        subIssues={"totalCount": 2, "nodes": [issue(400, "Parse the file", "CLOSED", "anna"), issue(401, "Match the invoices", "OPEN")]},
        closedByPullRequestsReferences={"nodes": pulls}, comments={"totalCount": 3, "nodes": said})}}}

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

def link(rel, url):
    return {"rel": rel, "url": url, "attributes": {}}

def azure_story(asked):
    """User Story 1799 with what stands around it, and its task 1801
    (story.c); asked: the question's body"""
    child, parent, api = "System.LinkTypes.Hierarchy-Forward", "System.LinkTypes.Hierarchy-Reverse", "https://dev.azure.com/acme/_apis/wit/workItems/"
    story = item(1799, "User Story", "Active", "Export per customer", 2, System_AssignedTo=ME, System_IterationPath="web\\2026\\Sprint 26",
        System_Description="<div>As a bookkeeper I want <b>one file</b> per customer &amp; month.</div>")
    story["fields"].update({"Microsoft.VSTS.Scheduling.StoryPoints": 5.0,
        "Microsoft.VSTS.Common.AcceptanceCriteria": "- One file per customer\n- 10,000 rows in 5 seconds, `<b>` and all"})
    pull = "vstfs:///Git/PullRequestId/p%2Fabc%2F"
    story.update(rev=60, multilineFieldsFormat={"System.Description": "html", "Microsoft.VSTS.Common.AcceptanceCriteria": "markdown"}, relations=[
        link(child, api + "1811"), link(child, api + "1801"), link(child, api + "1813"), link(parent, api + "1702"),
        link("ArtifactLink", pull + "412"), link("ArtifactLink", pull + "413"), link("ArtifactLink", pull + "77"), link("ArtifactLink", pull + "78"), link("ArtifactLink", "vstfs:///Git/Commit/p%2Fabc%2F123")])
    task = item(1801, "Task", "Active", "Write the export view", System_AssignedTo=ME, System_IterationPath="web")
    task.update(rev=1, relations=[link(parent, api + "1799")])
    feature = item(1702, "Feature", "Active", "Customer reporting", System_IterationPath="web")
    feature.update(rev=1, relations=[link(child, api + "1799")])
    kin = [item(1811, "Task", "Closed", "Add the export view", System_AssignedTo=ANNA), item(1801, "Task", "Active", "Write the export view", System_AssignedTo=ME),
           item(1813, "Task", "New", "Test with 10,000 rows"), item(1702, "Feature", "Active", "Customer reporting"), item(1799, "User Story", "Active", "Export per customer")]
    def pr(number, title, status, repo, *votes):
        return dict(az_pr(number, title, ANNA, *votes), status=status, repository={"remoteUrl": f"https://acme@dev.azure.com/acme/web/_git/{repo}"})
    def update(rev, who, at, **fields):
        return {"id": rev, "rev": rev, "revisedBy": who, "revisedDate": "9999-01-01T00:00:00Z",
                "fields": dict({"System.ChangedDate": {"newValue": ago(at)}}, **{"System." + k: {"newValue": v} for k, v in fields.items()})}
    return [
        ("workitems/1799?", story), ("workitems/1801?", task), ("workitems/1702?", feature),
        ("workItems/1799/comments", {"totalCount": 3, "comments": [
            {"createdBy": ANNA, "createdDate": ago(DAY + 90), "format": "html", "text": "<p>Can we leave out closed customers?</p>"},
            {"createdBy": ME, "createdDate": ago(3 * DAY), "format": "markdown", "text": "It is **a CSV file**."},
            {"createdBy": ANNA, "createdDate": ago(4 * DAY), "format": "html", "text": "<div>Which format?</div>"}]}),
        ("workItems/1801/comments", {"totalCount": 1, "comments": [{"createdBy": ME, "createdDate": ago(DAY + 90), "format": "markdown", "text": "The view is there."}]}),
        ("workItems/1702/comments", {"totalCount": 1, "comments": [{"createdBy": ANNA, "createdDate": ago(DAY + 90), "format": "markdown", "text": "Who takes this?"}]}),
        ("workItems/1799/updates?$skip=10&", {"value": [
            update(51, PIET, 9 * DAY, State="New"), *(update(i, PIET, 8 * DAY, Title="Export") for i in range(52, 58)),
            update(58, PIET, 3 * DAY, IterationPath="web\\2026\\Sprint 26"), update(59, ANNA, 2 * DAY, State="Active", AssignedTo=ME), update(60, ANNA, DAY, CommentCount=2)]}),
        ("workItems/1702/updates?$skip=0&", {"value": []}),
        ("workItems/1801/updates?$skip=0&", {"value": [update(1, ANNA, 5 * DAY, State="New")]}),
        ("workitemsbatch", {"value": [i for i in kin if asked and i["id"] in json.loads(asked)["ids"]]}),
        ("_apis/git/pullrequests/412?", pr(412, "Batch the ledger import", "active", "ledger", (ME, 0), (PIET, 10))),
        ("_apis/git/pullrequests/413?", pr(413, "Export in one query", "active", "ledger", (PIET, 10), (ANNA, -10))),
        ("_apis/git/pullrequests/77?", pr(77, "Customer numbers", "completed", "shared")),
        ("_apis/git/pullrequests/78?", pr(78, "Export by hand", "abandoned", "ledger")),
        ("builds?branchName=refs/pull/412/merge", {"value": [build(95, "refs/pull/412/merge", "succeeded")]}),
        *((f"builds?branchName=refs/pull/{n}/merge", {"value": []}) for n in (77, 78, 413)),
    ]

class Site(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def answer(self):
        global ended
        asked = self.rfile.read(int(self.headers.get("Content-Length", 0)))
        with open(home + "forgehost.log", "a") as f:
            f.write(f"{self.command} {self.headers['Host']}{self.path}\n")
        hub = self.headers["Host"] == "api.github.com"
        known = self.headers.get("Authorization") == ("Bearer made-up" if hub else "Basic c2FtOm1hZGUtdXA=")
        other = self.headers.get("Authorization", "").startswith("Basic" if hub else "Bearer")
        if other:
            open(home + "other-login.log", "a").write(self.headers["Host"] + "\n")
        code, body = 404, {"message": "Not here"}
        if ended or not known:
            code, body, ended = (401, {"message": "Bad credentials"}, False) if hub else (302, {}, False)
        elif hub:
            code, body = 200, github_issue() if b"issue(number" in asked else github()
        else:
            # the story's batch asks for who has each task, the inbox's does not
            for part, a in (azure_story(asked) if b"AssignedTo\"]" in asked or not asked else []) + azure():
                if part in self.path:
                    code, body = 200, a
                    break
        text = json.dumps(body).encode() if code != 302 else b"<html>Object moved</html>"
        self.send_response(code)
        self.send_header("Content-Length", str(len(text)))
        self.end_headers()
        self.wfile.write(text)

    do_GET = do_POST = answer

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
