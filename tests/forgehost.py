#!/usr/bin/env python3
"""A stand-in for GitHub and Azure DevOps, for the flows (every name and
number is made up).  forgehost.py [denied] writes ~/.curlrc, which sends
every address curl is given here, serves until ~/forgehost.stop exists, and
logs each question to ~/forgehost.log.  It answers in the two sites' own
formats, only to the login the flow's credential helper gives (one site's sent to the
other is noted in ~/other-login.log); "denied"
turns the first login down, as when a token has ended."""
import http.server, json, os, pathlib, ssl, subprocess, sys, threading, time

home = os.path.expanduser("~") + "/"
ended = "denied" in sys.argv

began = last = time.time()

def ago(minutes, since=began):
    return time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(since - minutes * 60))

def later():
    """the time of a new comment: later than the one before, as a person's is"""
    global last
    last = max(time.time(), last + 1)
    return ago(0, last)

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
# the next change is made but its answer never comes; ~/forgehost.drop: it is
# not even made, and these comments are, [login, text, line or thread] each;
# ~/forgehost.push: a command that runs while a vote is made, the author's push

made = {"threads": [], "answers": {}, "settled": {}, "vote": 0}

def knob(name):
    """What the flow wrote to ~/forgehost.NAME, None without it"""
    try:
        with open(home + "forgehost." + name) as f:
            return f.read().strip()
    except FileNotFoundError:
        return None

def once(name):
    """The same, taken away: "yes" for an empty file, "" without it"""
    text = knob(name)
    if text is None:
        return ""
    pathlib.Path(home + "forgehost." + name).unlink(missing_ok=True)   # curl asks several at once
    return text or "yes"

def change_github(asked):
    q, v = asked["query"], asked["variables"]
    if others := once("drop"):
        for who, text, at in json.loads(others):
            new = comment(300 + len(made["threads"]), who, text, later())
            made["answers"].setdefault(at, []).append(new) if isinstance(at, str) else made["threads"].append(on("import.sql", at, [new]))
        return None
    if "olveReviewThread(" in q:
        made["settled"][v["i"]] = "unresolve" not in q
        return {"data": {}}
    if v["c"] != commit_of("refs/pull/412/head"):
        return {"data": None, "errors": [{"message": "commitOID is not part of the pull request"}]}
    for t in v["t"]:
        made["threads"].append(on(t["path"], t["line"], [comment(100 + len(made["threads"]), "sam", t["body"], later())], side=t["side"], node=f"new{len(made['threads'])}"))
    for i in range(sum(k[0] == "i" for k in v)):
        made["answers"].setdefault(v[f"i{i}"], []).append(comment(200 + i, "sam", v[f"a{i}"], later()))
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
        made["answers"].setdefault(path.split("/")[-2], []).append(dict(body, at=later()))
    else:
        made["threads"].append(dict(body, at=later()))
    return {}

def github(asked):
    if b"pullRequest(number" in asked:
        return pull_github()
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

def comment(number, who, text, at=None):
    return {"databaseId": number, "author": {"login": who}, "body": text, "createdAt": at or ago(120)}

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
    def said(who, text, kind="text", at=None):
        return {"author": who, "commentType": kind, "content": text, "publishedDate": at or ago(120)}
    def thread(number, status, where, *comments):
        return {"id": number, "status": made["settled"].get(str(number), status), "threadContext": where,
                "comments": list(comments) + [said(ME, c["content"], at=c["at"]) for c in made["answers"].get(str(number), [])]}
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
                thread(100 + i, "active", t["threadContext"], said(ME, t["comments"][0]["content"], at=t["at"])) for i, t in enumerate(made["threads"])]}),
        ("pullRequests/412/iterations/2/changes", {"changeEntries": [{"changeTrackingId": 1, "item": {"path": "/import.sql"}},
                                                                     {"changeTrackingId": 2, "item": {"path": "/notes.txt"}}]}),
        ("pullRequests/412/iterations", {"value": [
            {"id": 1, "sourceRefCommit": {"commitId": "0" * 40}, "commonRefCommit": {"commitId": "0" * 40}},
            {"id": 2, "sourceRefCommit": {"commitId": commit_of("import-batches")}, "commonRefCommit": {"commitId": commit_of("main")}}]}),
        ("pullRequests/412?", dict(az_pr(412, "Batch the ledger import", ANNA, (ME, made["vote"]), (PIET, 10)), status="active",
                                   repository={"project": {"id": "0a1b"}})),
    ]

def issue(number, title, state, *who, **more):
    was = changed.get(number, {})
    return dict({"number": number, "title": was.get("title", title), "state": was.get("state", state).upper(), "url": f"https://github.com/Acme/ledger/issues/{number}",
                 "assignees": {"nodes": [{"login": w} for w in was.get("who", who)]}}, **dict(more, **{k: v for k, v in was.items() if k == "body"}))

# --- changes (story.c sends them), kept while this runs ------------------------

changed, talk, tasks, hub_talk, hub_tasks = {}, [], [], [], []      # by item: its fields; comments; new tasks
revs = {1799: 60}

def someone(hub):
    """The flow has somebody else give story 1799 or issue 399 the title in ~/forgehost.other"""
    if title := once("other"):
        set_(*((399, "title") if hub else (1799, "System.Title")), title)

def set_(number, field, value):
    changed.setdefault(number, {})[field] = value
    revs[number] = revs.get(number, 1) + 1

def now(i):
    """Azure DevOps' item i as it is after the changes"""
    f = dict(i["fields"], **changed.get(i["id"], {}))
    return dict(i, rev=revs.get(i["id"], 1), fields={k: v for k, v in f.items() if v is not None},
                multilineFieldsFormat=dict(i.get("multilineFieldsFormat", {}), **f.pop("formats", {})))

def az_change(path, ops):
    """What Azure DevOps answers to a change of a work item or a comment"""
    if "/comments?format=0&" in path:
        talk.append((int(path.split("workitems/")[1].split("/")[0]), ops["text"]))
        return 200, {"text": ops["text"]}
    number, fields = 1820 + len(tasks) if "/$Task?" in path else int(path.split("workitems/")[1].split("?")[0]), {}
    for o in ops:
        kind, name = o["path"][1:].split("/", 1) if o["path"].count("/") > 1 else (o["path"][1:], "")
        if o["path"] == "/rev" and o["value"] != revs.get(number, 1):
            return 412, {"message": "VS403208: This work item was changed by someone else"}
        if kind == "fields":
            who = [w for w in (ME, ANNA, PIET) if o["value"] in (w["uniqueName"], f"{w['displayName']}<{w['uniqueName']}>")]
            with open(home + "forgehost.said", "w") as f:
                f.write(o["value"])
            fields[name] = o["value"] if name != "System.AssignedTo" else who[0] if who else None if not o["value"] else 1 / 0
        if kind == "multilineFieldsFormat":
            fields.setdefault("formats", {})[name] = o["value"].lower()
        if kind == "relations" and o["value"] == {"rel": "System.LinkTypes.Hierarchy-Reverse", "url": "https://dev.azure.com/acme/_apis/wit/workItems/1799"}:
            tasks.append(number)
    if "/$Task?" in path and (number not in tasks or fields["System.IterationPath"] != "web\\2026\\Sprint 26"):
        return 400, {"message": "A task of no story"}
    changed.setdefault(number, {}).update(fields)
    revs[number] = revs.get(number, 1) + 1
    return 200, {"id": number}

def hub_change(method, path, asked):
    """What GitHub answers to a change of an issue, and to reading one alone"""
    if path == "/graphql":
        new = asked["variables"]["i"]
        assert new["repositoryId"] == "R_1" and new["parentIssueId"] == "I_399"
        hub_tasks.append(new["title"])
        return {"data": {"createIssue": {"issue": {"number": 402}}}}
    number = int(path.split("/issues/")[1].split("/")[0])
    was = changed.setdefault(number, {})
    if path.endswith("/comments"):
        hub_talk.append((number, asked["body"]))
    elif path.endswith("/assignees"):
        has = was.setdefault("who", ["sam"] if number == 399 else [])
        was["who"] = has + asked["assignees"] if method == "POST" else [w for w in has if w not in asked["assignees"]]
    elif method == "PATCH":
        was.update(asked)
    return dict({"title": "Import from the bank", "body": "Every morning, before anyone starts."}, **was)

def github_issue():
    """Issue 399 (story.c)"""
    said = [{"author": {"__typename": t, "login": w}, "body": b, "createdAt": ago(a)} for t, w, b, a in (
        ("User", "anna", "Can you start this week?", 3 * DAY), ("User", "sam", "Yes, with the *largest* bank.", DAY + 90), ("Bot", "stale", "No news", 60), *(("User", "sam", t, 1) for n, t in hub_talk if n == 399))]
    pulls = [{"number": n, "title": t, "url": f"https://github.com/acme/{r}/pull/{n}", "state": s, "isDraft": n == 406, "reviewDecision": d,
              "commits": {"nodes": [{"commit": {"statusCheckRollup": {"state": c}}}]}} for n, t, r, s, d, c in (
        (405, "Faster month close", "ledger", "OPEN", "CHANGES_REQUESTED", "PENDING"), (406, "Try the bank's test server", "ledger", "OPEN", "REVIEW_REQUIRED", "SUCCESS"), (12, "Read the bank's file", "tools", "MERGED", None, "SUCCESS"))]
    return {"data": {"viewer": {"login": "sam"}, "repository": {"id": "R_1", "assignableUsers": {"nodes": [{"login": w} for w in ("anna", "piet", "sam")]},
        "issue": issue(399, "Import from the bank", "OPEN", "sam", id="I_399",
        body="Every morning, before anyone starts.", createdAt=ago(9 * DAY), author={"login": "anna"}, milestone={"title": "January"},
        issueType={"name": "Feature"}, parent=issue(390, "Less typing", "OPEN"), subIssuesSummary={"completed": 1},
        subIssues={"totalCount": 2, "nodes": [issue(400, "Parse the file", "CLOSED", "anna"), issue(401, "Match the invoices", "OPEN"), *(issue(402, t, "OPEN") for t in hub_tasks)]},
        closedByPullRequestsReferences={"nodes": pulls}, comments={"totalCount": len(said), "nodes": said})}}}

# --- Azure DevOps ----------------------------------------------------------

ME, ANNA, PIET = ({"id": i, "displayName": n, "uniqueName": n.lower() + "@acme.example"} for i, n in (("11", "Sam"), ("22", "Anna"), ("33", "Piet")))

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
        ("connectionData", {"authenticatedUser": {"id": "11", "properties": {"Account": {"$type": "System.String", "$value": ME["uniqueName"]}} if knob("noaccount") is None else {}}}),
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

def link(rel, url):
    return {"rel": rel, "url": url, "attributes": {}}

def azure_story(asked):
    """User Story 1799 with what stands around it, and its task 1801
    (story.c); asked: the question's body"""
    child, parent, api = "System.LinkTypes.Hierarchy-Forward", "System.LinkTypes.Hierarchy-Reverse", "https://dev.azure.com/acme/_apis/wit/workItems/"
    story = item(1799, "User Story", "Active", "Export per customer", 2, System_AssignedTo=ME, System_IterationPath="web\\2026\\Sprint 26", System_AreaPath="web",
        System_Description="<div>As a bookkeeper I want <b>one file</b> per customer &amp; month.</div>")
    story["fields"].update({"Microsoft.VSTS.Scheduling.StoryPoints": 5.0,
        "Microsoft.VSTS.Common.AcceptanceCriteria": "- One file per customer\n- 10,000 rows in 5 seconds, `<b>`\tand all"})
    pull = "vstfs:///Git/PullRequestId/p%2Fabc%2F"
    story.update(multilineFieldsFormat={"System.Description": "html", "Microsoft.VSTS.Common.AcceptanceCriteria": "markdown"}, relations=[
        link(child, api + "1811"), link(child, api + "1801"), link(child, api + "1813"), link(parent, api + "1702"), *(link(child, f"{api}{t}") for t in tasks),
        link("ArtifactLink", pull + "412"), link("ArtifactLink", pull + "413"), link("ArtifactLink", pull + "77"), link("ArtifactLink", pull + "78"), link("ArtifactLink", "vstfs:///Git/Commit/p%2Fabc%2F123")])
    task = item(1801, "Task", "Active", "Write the export view", System_AssignedTo=ME, System_IterationPath="web")
    task.update(relations=[link(parent, api + "1799")])
    feature = item(1702, "Feature", "Active", "Customer reporting", System_IterationPath="web")
    feature.update(relations=[link(child, api + "1799")])
    kin = [item(1811, "Task", "Closed", "Add the export view", System_AssignedTo=ANNA), item(1801, "Task", "Active", "Write the export view", System_AssignedTo=ME),
           item(1813, "Task", "New", "Test with 10,000 rows"), item(1702, "Feature", "Active", "Customer reporting"), item(1799, "User Story", "Active", "Export per customer"),
           *(item(t, "Task", "New", "") for t in tasks)]
    def pr(number, title, status, repo, *votes):
        return dict(az_pr(number, title, ANNA, *votes), status=status, repository={"remoteUrl": f"https://acme@dev.azure.com/acme/web/_git/{repo}"})
    def update(rev, who, at, **fields):
        return {"id": rev, "rev": rev, "revisedBy": who, "revisedDate": "9999-01-01T00:00:00Z",
                "fields": dict({"System.ChangedDate": {"newValue": ago(at)}}, **{"System." + k: {"newValue": v} for k, v in fields.items()})}
    def comments(number, *old):
        both = [(ME, 1, "markdown", t) for n, t in reversed(talk) if n == number] + list(old)
        return {"totalCount": len(both), "comments": [{"createdBy": w, "createdDate": ago(a), "format": f, "text": t} for w, a, f, t in both]}
    return [
        ("workitems/1799?", now(story)), ("workitems/1801?", now(task)), ("workitems/1702?", now(feature)),
        ("projects/web?", {"id": "p", "name": "web", "defaultTeam": {"id": "t1", "name": "web Team"}}),
        ("projects/web/teams/t1/members?", {"value": [{"identity": w} for w in (ANNA, ME, PIET, {"id": "44", "displayName": "[web]\\Readers", "uniqueName": "x", "isContainer": True})]}),
        ("workItems/1799/comments", comments(1799, (ANNA, DAY + 90, "html", "<p>Can we leave out closed customers?</p>"),
            (ME, 3 * DAY, "markdown", "It is **a CSV file**."), (ANNA, 4 * DAY, "html", "<div>Which format?</div>"))),
        ("workItems/1801/comments", comments(1801, (ME, DAY + 90, "markdown", "The view is there."))),
        ("workItems/1702/comments", comments(1702, (ANNA, DAY + 90, "markdown", "Who takes this?"))),
        (f"workItems/1799/updates?$skip={revs[1799] - 50}&", {"value": [
            update(51, PIET, 9 * DAY, State="New"), *(update(i, PIET, 8 * DAY, Title="Export") for i in range(52, 58)),
            update(58, PIET, 3 * DAY, IterationPath="web\\2026\\Sprint 26"), update(59, ANNA, 2 * DAY, State="Active", AssignedTo=ME), update(60, ANNA, DAY, CommentCount=2)]}),
        ("workItems/1702/updates?$skip=0&", {"value": []}),
        ("workItems/1801/updates?$skip=0&", {"value": [update(1, ANNA, 5 * DAY, State="New")]}),
        ("workitemsbatch", {"value": [now(i) for i in kin if asked and i["id"] in json.loads(asked)["ids"]]}),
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
        review = b"mutation" in asked and b"Review" in asked if hub else self.command != "GET" and "/pullRequests/" in self.path
        if review:
            with open(home + "forgehost.sent", "a") as f:
                f.write(f"{self.command} {self.path.split('?')[0]} {asked.decode()}\n")
        known = self.headers.get("Authorization") == ("Bearer made-up" if hub else "Basic c2FtOm1hZGUtdXA=")
        other = self.headers.get("Authorization", "").startswith("Basic" if hub else "Bearer")
        if other:
            open(home + "other-login.log", "a").write(self.headers["Host"] + "\n")
        someone(hub)
        slow = (knob("slow") or "").split()   # a method, and seconds unless 2
        if slow[:1] == [self.command]:
            once("slow")
            time.sleep(float((slow + [2])[1]))
        code, body = 404, {"message": "Not here"}
        if self.headers["Host"] == LOGS:
            hub, known = True, "Authorization" not in self.headers
        if ended or not known or self.command == knob("ended"):
            code, body, ended = (401, {"message": "Bad credentials"}, False) if hub else (302, {}, False)
        elif hub and self.command == "GET" and os.path.exists(home + "forgehost.fail"):
            os.remove(home + "forgehost.fail")
            code, body = 500, {"message": "Server is busy"}
        elif (a := gh_builds(self.command, self.headers["Host"], self.path) if hub else az_builds(self.command, self.path)) is not None:
            code, body = 302 if isinstance(a, str) and a.startswith("https:") else 200, a
        elif review:
            code, body = 200, change_github(json.loads(asked)) if hub else change_azure(self.command, self.path, json.loads(asked))
        elif hub and (self.path != "/graphql" or b"mutation" in asked):
            code, body = 200, hub_change(self.command, self.path, json.loads(asked or "{}"))
        elif not hub and (self.command == "PATCH" or "/$Task?" in self.path or "/comments?format" in self.path):
            assert self.headers["Content-Type"] == ("application/json" if "/comments?" in self.path else "application/json-patch+json")
            code, body = az_change(self.path, json.loads(asked))
        elif hub:
            code, body = 200, github_issue() if b"issue(number" in asked else github(asked)
        else:
            # the story's batch asks for who has each task, the inbox's does not
            for part, a in (azure_story(asked) if b"AssignedTo\"]" in asked or not asked else []) + azure():
                if part in self.path:
                    code, body = 200, a
                    break
        if body is None or (review and once("lose")):
            self.connection.unwrap().close()
            return
        text = (body if isinstance(body, str) else json.dumps(body)).encode() if code != 302 else b"<html>Object moved</html>"
        self.send_response(code)
        if code == 302 and body:
            self.send_header("Location", body)
        self.send_header("Content-Length", str(len(text)))
        self.end_headers()
        self.wfile.write(text)

    do_GET = do_POST = do_PUT = do_PATCH = do_DELETE = answer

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
