#!/bin/sh
# reviewer: a dotnet whose msbuild -getProperty:TargetPath prints nothing and exits 0
case "$*" in *-getProperty:TargetPath*) exit 0;; esac
exec /tmp/pr/tools-env/bin/dotnet "$@"
