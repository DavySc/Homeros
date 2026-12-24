#!/bin/sh
# What real zig (0.17.1) does with the commands SPC m n and SPC m m build
# (reviews/pr-261.md): run in a new folder, prints each command and its end.
set -u
d=$(mktemp -d) && cd "$d" || exit 1
zig version
echo "--- 1 zig build has no --test-filter (so SPC m n uses zig test FILE)"
zig build --help 2>&1 | grep -c -- --test-filter
echo "--- 2 the filter is a substring: SPC m n on \"twice\" also runs \"twice more\""
printf 'const std = @import("std");\ntest "twice" {\n    try std.testing.expect(true);\n}\n\ntest "twice more" {\n    try std.testing.expect(false);\n}\n' > a.zig
zig test a.zig --test-filter twice 2>&1 | tail -3
echo "--- 3 a name with \\t: the PR's filter is atb, which matches nothing, and zig says all passed"
printf 'const std = @import("std");\ntest "a\\tb" {\n    try std.testing.expect(false);\n}\n' > b.zig
zig test b.zig --test-filter atb 2>&1 | tail -2
echo "    with the name as Zig reads it:"
zig test b.zig --test-filter "$(printf 'a\tb')" 2>&1 | tail -2
echo "--- 4 a project file that imports a file above its folder: zig test FILE from the root fails"
mkdir -p p/src/sub && : > p/build.zig
printf 'pub fn two() u8 {\n    return 2;\n}\n' > p/src/util.zig
printf 'const util = @import("../util.zig");\ntest "u" {\n    try @import("std").testing.expect(util.two() == 2);\n}\n' > p/src/sub/c.zig
(cd p && zig test "$PWD/src/sub/c.zig" --test-filter u 2>&1 | head -3)
echo "--- 5 zig build-exe FILE -femit-bin=OUT in the file's folder: what it leaves there"
mkdir q out && printf 'pub fn main() void {}\n' > q/m.zig
(cd q && zig build-exe "$PWD/m.zig" "-femit-bin=$d/out/m-1234" 2>&1 | tail -2; ls -A)
ls -A out
echo "--- 6 zig test FILE in the file's folder: what it leaves there"
(cd q && printf 'test "t" {}\n' > t.zig && zig test "$PWD/t.zig" 2>&1 | tail -1; ls -A)
rm -rf "$d"
