# Bombus, Davy's SQL formatter and linter (github.com/DavySc/Bombus), at the
# commit Homeros is tested against.  To update: put the new commit in rev,
# then (build.mk fetches and builds it; record.py re-records the cases)
#   make build/bombus/libbombus.a && python3 -I src/sqlfmt/record.py > new && mv new tests/test_sqlfmt.txt
# read `git diff tests/test_sqlfmt.txt`, and run `make check`.
builtins.fetchGit {
  url = "https://github.com/DavySc/Bombus";
  rev = "2714491a9b62f5fd2b054b47c2a51d4159d422f2";
}
