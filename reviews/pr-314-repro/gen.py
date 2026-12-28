#!/usr/bin/env python3
"""Review of PR 314: answers a site could give, as seed files for show.c.
gen.py NAME > file.  Every name and number is made up.
Second pass (8f2853b5): the history is asked first in its round, so its answer comes first here."""
import json, sys
RS = "\x1e"
def out(*answers):
    sys.stdout.buffer.write(b"\x80N" + b"".join((a if isinstance(a, bytes) else json.dumps(a).encode()) + (RS + "%03d\n" % c).encode() for a, c in answers))
ME = {"id": "11", "displayName": "Sam"}
TYPES = {"value": [{"name": t, "states": [{"name": "New", "category": "Proposed"}, {"name": "Active", "category": "InProgress"}, {"name": "Closed", "category": "Completed"}]} for t in ("User Story", "Task")]}
def story(relations, title="Export per customer", state="Active", **more):
    f = {"System.Id": 1799, "System.WorkItemType": "User Story", "System.State": state, "System.Title": title, "System.AssignedTo": ME}
    f.update(more)
    return {"id": 1799, "fields": f, "rev": 3, "relations": relations}
def link(rel, url): return {"rel": rel, "url": url, "attributes": {}}
PRL = "vstfs:///Git/PullRequestId/p%2Fabc%2F"
def pr(n, title="A pull request", repo="https://acme@dev.azure.com/acme/web/_git/ledger"):
    return {"pullRequestId": n, "title": title, "status": "active", "isDraft": False, "reviewers": [], "repository": {"remoteUrl": repo}}
LOG = {"value": [{"id": 2, "rev": 2, "revisedBy": ME, "fields": {"System.ChangedDate": {"newValue": "2027-01-13T08:00:00Z"}, "System.State": {"newValue": "Active"}}}]}
TALK = {"totalCount": 0, "comments": []}
first = lambda s: [({"authenticatedUser": ME}, 200), (s, 200), (TYPES, 200), (TALK, 200)]
name = sys.argv[1]
if name == "many-prs":      # n pull requests linked: argv[2]
    n = int(sys.argv[2])
    out(*first(story([link("ArtifactLink", PRL + str(100 + i)) for i in range(n)])),
        (LOG, 200), *[x for i in range(n) for x in ((pr(100 + i, "Pull request %d" % i), 200), ({"value": []}, 200))])
elif name == "other-project":
    out(*first(story([link("ArtifactLink", PRL + "77")])), (LOG, 200), (pr(77, "In another project", "https://dev.azure.com/acme/other/_git/tools"), 200), ({"value": []}, 200))
elif name == "controls":    # what a title can carry to the screen
    t = "safe\u001b[31mESC \u009b31mC1 \u007fDEL \u202eRLO \u0000NUL end"
    out(*first(story([], title=t)), (LOG, 200))
elif name == "long-state":  # a state name longer than the screen's own copy of it
    out(*first(story([], state="\u00e9" * 100)), (LOG, 200))
elif name == "many-kids":
    n = int(sys.argv[2])
    kids = [{"id": 5000 + i, "fields": {"System.Id": 5000 + i, "System.WorkItemType": "Task", "System.State": "New", "System.Title": "Task %d" % i}} for i in range(n)]
    out(*first(story([link("System.LinkTypes.Hierarchy-Forward", "https://dev.azure.com/acme/_apis/wit/workItems/%d" % (5000 + i)) for i in range(n)])),
        (LOG, 200), ({"value": kids}, 200))
elif name == "kids-refused":   # the batch call refused (more than 200 ids)
    n = int(sys.argv[2])
    out(*first(story([link("System.LinkTypes.Hierarchy-Forward", "https://dev.azure.com/acme/_apis/wit/workItems/%d" % (5000 + i)) for i in range(n)])),
        (LOG, 200), ({"message": "VS403474: The count of work items 201 exceeds the max of 200."}, 400))
elif name == "html":
    d = "<p>Keep &#8217;quotes&#8217; &#x27;x&#x27; and a<b>b</b></p><style>p{color:red}</style><script>alert(1)</script><a href=\"https://evil.example/\">the build</a> 1 < 2 <ul><li>one<li>two</ul>"
    out(*first(story([], **{"System.Description": d})), (LOG, 200))
