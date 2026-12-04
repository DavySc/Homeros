# Bombus, Davy's SQL formatter and linter (github.com/DavySc/Bombus), at the
# commit Homeros is tested against.  To update: put the new commit in rev,
# run src/sqlfmt/record.sh > tests/test_sqlfmt.txt, then `make check`
# (build.mk fetches and builds the new commit by itself).
builtins.fetchGit {
  url = "https://github.com/DavySc/Bombus";
  rev = "2a99642490fcec48e15d5cadb16a5029f221d147";
}
