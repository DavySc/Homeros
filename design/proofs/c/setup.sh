#!/bin/sh
# setup.sh: fetches the generic part of kim-em/nauty-verified (Apache 2.0) at the commit the proofs were made with, and fits it to them (nauty.patch)
set -e
cd "$(dirname "$0")"
at=919bc6dfe684dadb04d85f52780ebea22c214818
test "$(cat NautyVerified/.at 2>/dev/null)" = "$at $(sha256sum < nauty.patch)" && exit
rm -rf NautyVerified .nauty
git init -q .nauty
git -C .nauty fetch -q --depth 1 https://github.com/kim-em/nauty-verified $at
git -C .nauty checkout -q FETCH_HEAD -- NautyVerified
mv .nauty/NautyVerified . && rm -rf .nauty
patch -sp1 < nauty.patch
echo "$at $(sha256sum < nauty.patch)" > NautyVerified/.at
