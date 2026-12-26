#!/usr/bin/env python3
"""PR 319 review: tests/forgehost.py with one thing changed, named by $R319:
  nostage     Azure DevOps' timeline has no Stage record (jobs and tasks only)
  notimeline  Azure DevOps' timeline is not there (404)
  blip        GitHub does not answer the second reading of the build that runs again (404, once)
usage: R319=... FORGEHOST=.../tests/forgehost.py python3 host.py"""
import os, sys
src = open(os.environ["FORGEHOST"]).read()
how = os.environ.get("R319", "")
def swap(a, b):
    global src
    assert a in src, a
    src = src.replace(a, b)
if how == "nostage":
    swap('record("s1", None, "Stage", "All tests", "failed", 18, identifier="Test"), ', '')
elif how == "notimeline":
    swap('if "builds/90/timeline" in path:', 'if "builds/90/timeline-gone" in path:')
elif how == "blip":
    swap('how = None if reads < 2 else "success"', 'how = None if reads < 2 else "success"\n            if reads == 2: return None')
sys.argv = [os.environ["FORGEHOST"]]
exec(compile(src, os.environ["FORGEHOST"], "exec"))
