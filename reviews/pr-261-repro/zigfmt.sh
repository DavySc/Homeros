#!/bin/sh
# zig fmt (0.17.1) leaves each of these layouts as it is (no output from
# --check, exit 0), so the finder meets them in files written with :w.
d=$(mktemp -d) && cd "$d" || exit 1
printf 'test "c" { // why\n    _ = 1;\n}\n\ntest "e" {}\n\ntest "a\\tb" {\n    _ = 1;\n}\n\ntest "\\x41b" {\n    _ = 1;\n}\n' > a.zig
cat a.zig
zig fmt --check a.zig; echo "zig fmt --check: exit $?"
rm -rf "$d"
