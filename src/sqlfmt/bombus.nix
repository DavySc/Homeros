# Bombus, Davy's SQL formatter and linter (github.com/DavySc/Bombus), at the
# commit Homeros is tested against.  To update: put the new commit in rev,
# then (build.mk fetches and builds it; record.py re-records the cases)
#   make build/bombus/libbombus.a && python3 -I src/sqlfmt/record.py > new && mv new tests/test_sqlfmt.txt
# read `git diff tests/test_sqlfmt.txt`, and run `make check`.
builtins.fetchGit {
  url = "https://github.com/DavySc/Bombus";
  rev = "a611a7f69437642f784ea665c7acb0486e572616";
}
