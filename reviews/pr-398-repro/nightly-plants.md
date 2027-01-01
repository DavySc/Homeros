What each planted change was (tree: head 42caa87c merged with main d1d731e5; `night.sh NAME` after the edit):

| Name | Change |
|---|---|
| control | none |
| header-file | `include/file.h`: a struct and a function declaration before `file_id` |
| newfn | `journal.c`: a struct and two functions before `journal_due` |
| n1-saved | `journal_saved` no longer clears `based` |
| n2-saved-newfn | the same, and a struct and a function before `sums` |
| n3-file_same | `file_same` no longer compares the size |
| n4-struct | `struct Journal`: an `int` before `fd` |
| n7-fsync | `journal_sync` calls `fsync` for `fdatasync` |
| n8-comment | a comment inside `journal_sync` shortened |
| n9-fl-newfn | `file.c`: a struct and a function before `file_id` |
| n10-u16 | `u16.c`: two functions before `step` |
