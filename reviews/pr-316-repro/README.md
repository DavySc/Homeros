Repro files of reviews/pr-316.md. Every name and number in them is made up.

- `test_forge_stale.c` (finding 1): copy to `tests/`, build as the Makefile's `tests` macro does, run with
  `ASAN_OPTIONS=quarantine_size_mb=0:thread_local_quarantine_size_kb=0` (ASan's quarantine hides the reused address). Exit 1: the old page's answer is on screen.
- `curl_probe_server.py` (findings 2 and 5): two plain HTTP servers on 127.0.0.1:18081 and :18082 that log each request's Authorization and body to `/tmp/e/log.txt`.
  The config lines given to `curl -q --noproxy '*' -K -` are in the report.
- `test_forge_mark.c` (finding 3): copy to `tests/`, `make test TESTS=forge_mark`.
- `plant.sh` (finding 4): `plant.sh NAME FILE OLD NEW` plants one change, runs test_forge and flow_inbox, and puts the file back.
- `flow_pushurl.txt` (finding 6): `build/san/flow build/san/homeros reviews/pr-316-repro/flow_pushurl.txt`, then read the stand-in's log.
- `test_forge_deep.c`, `answers-six-levels` (finding 9): copy the test to `tests/`, run it with the answers file as its argument.
