# Bombus, Davy's SQL formatter and linter (github.com/DavySc/Bombus), at the
# commit Homeros is tested against.  To update: put the new commit in rev,
# then (build.mk fetches and builds it; record.py re-records the cases)
#   make build/bombus/libbombus.a && python3 -I src/sqlfmt/record.py > new && mv new tests/test_sqlfmt.txt
# read `git diff tests/test_sqlfmt.txt`, and run `make check`.
builtins.fetchGit {
  url = "https://github.com/DavySc/Bombus";
  rev = "5f9d4e7d9a602359d3d812fbb151bb8eb6aaa18f";
}
