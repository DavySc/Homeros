# Zydis, the x86 decoder and formatter the Disassembly window uses
# (github.com/zyantific/zydis), with Zycore, its submodule, at the release
# Homeros is tested against; Davy's choice on 2026-12-12 (vendored, in
# process).  To update: put the new release's commit in rev and run
# `make check`.
builtins.fetchGit {
  url = "https://github.com/zyantific/zydis";
  rev = "a2278f1d254e492f6a6b39f6cb5d1f5d515659dc";   # v4.1.1
  submodules = true;
}
