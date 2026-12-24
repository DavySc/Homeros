#!/bin/bash
# F3: gd before any F5 in the buffer (no results buffer yet): next()'s mark is allocated and dropped, 16 bytes a gd (LeakSanitizer at exit)
cd "$(dirname "$0")"; unset ASAN_OPTIONS
./p.sh ms 'exec sp_who
exec sp_help
' 0 6 '<gd><q><go:1,6><gd>' | grep -E "leak|sql.c|SUMMARY"
