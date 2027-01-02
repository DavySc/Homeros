/* Files: load into memory (never mmap, DESIGN.md) and save safely.
   Linux save follows Save.tla "ok": identity check, temp file in the
   same directory, fsync, swap atomically with renameat2(RENAME_EXCHANGE),
   then check what came out, fsync the directory.  Package 11 (src/file/)
   adds the in-place fallback for hard links and read-only directories and
   the Windows path (MoveFileExW, DESIGN.md "Save, Windows"). */
#ifndef FILE_H
#define FILE_H
#include <stddef.h>
#include "text.h"
#ifdef _WIN32
#include <limits.h>
#undef PATH_MAX   /* mingw's is MAX_PATH, in UTF-16 units: as UTF-8, 3 bytes each */
#define PATH_MAX (3 * 260)
#endif

typedef struct {
	int exists;
	unsigned long long dev, ino, size;
	long long mtime_ns;
} FileId;

/* Reads the whole file into *data (malloc'd; free it).  A missing file gives
   0 bytes and id->exists = 0.  0 ok, -1 error (errno set). */
int file_load(const char *path, char **data, size_t *n, FileId *id);
/* The file as a text, its line ends as file_eol() leaves them (*dos), read a
   block at a time, so the bytes are in memory once; *n is the file's size on
   disk in bytes (before any CR is dropped).  A missing file gives an empty
   text and id->exists = 0.  NULL on error. */
Text *file_text(const char *path, int *dos, size_t *n, FileId *id);
/* path's FileId without reading it (the image cache looks on every
   lookup; on Windows only this module turns UTF-8 paths into wide ones).
   A missing file gives id->exists = 0.  0 ok, -1 error (errno set). */
int file_id(const char *path, FileId *id);
/* the same file, unchanged since */
int file_same(const FileId *a, const FileId *b);

/* Neovim's 'fileformats' "unix,dos" ("dos,unix" on Windows), as readfile()
   decides: dos when the data has a LF and every LF follows a CR; data with
   no LF takes the first entry (dos on Windows, unix elsewhere).  For dos it
   drops the CR before each LF in place and shrinks *n.  1 dos, 0 unix. */
int file_eol(char *data, size_t *n);
/* drops the CR before each LF in place, whatever the other lines end with
   (file_eol's dos case; a formatter's answer, whose changed lines may end
   otherwise than the rest); the new length */
size_t file_crlf(char *data, size_t n);

enum {
	SAVE_OK,
	SAVE_CHANGED,  /* changed on disk since it was loaded or saved (a file deleted
	                  since is made again): nothing written */
	SAVE_KEPT,     /* written, but what it replaced was not what we loaded; that
	                  version is kept at the path written to kept */
	SAVE_ERR,      /* nothing replaced; errno set */
	SAVE_UNSYNCED  /* written, but its directory would not sync, so a power loss
	                  may still undo it; errno set.  Never on Windows, which
	                  has no such sync */
};
/* Writes the first n bytes of t to path, each LF as CR LF if dos.  id is
   what we last loaded or saved there and is updated on success (its size is
   the bytes written).  force skips the identity check (:w!). */
int file_save(const char *path, const Text *t, size_t n, int dos, FileId *id,
              int force, char *kept, size_t keptsz);

/* Outside changes: inotify on the file's directory (FindFirstChangeNotificationW
   on Windows), so a file replaced by rename is still seen; a path ending in
   the separator is a directory, watched itself (the file manager's).
   Returns an fd for loop_watch, -1 on error: the same fd for every file. */
int  file_watch(const char *path);
/* A buffer is done with file_watch's fd: 1 when that closed it (loop_unwatch
   it), else 0.  On Windows a directory's handle closes with its last
   buffer, as an open one keeps the folder's parent from being renamed
   (and, under Wine, removed); inotify's fd and watches hold nothing and
   stay. */
int  file_unwatch(int fd);
/* Reads the fd's pending events.  1 if path no longer matches id, 0 if it
   does, -1 on error.  A stat decides, not the events, so our own saves never
   count (they update id).  The core warns at the first edit after a 1 and a
   plain save over it is refused as before (DESIGN.md "External change"). */
int  file_watch_read(int fd, const char *path, const FileId *id);

/* Neovim's stdpath() for homeros, which 0 "data", 1 "state", 2 "config",
   followed by name (which starts with the separator), into f, n bytes,
   truncated: $XDG_DATA_HOME/homeros (default ~/.local/share/homeros),
   $XDG_STATE_HOME (~/.local/state), $XDG_CONFIG_HOME (~/.config); on
   Windows %LOCALAPPDATA%\homeros-data for data and state and
   %LOCALAPPDATA%\homeros for config (an XDG variable set there wins, as in
   Neovim). */
void file_stdpath(char *f, size_t n, int which, const char *name);
/* mkdir -p of the directories in f (a file's path; '\\' also on Windows), mode
   0700; f is unchanged after.  A directory that cannot be made shows as the
   file's open failing. */
void file_mkdirs(char *f);
/* What is kept for the file at path, in $XDG_STATE_HOME/homeros/<kind>/ (0600)
   under its full name as its journal is.  keep: the n bytes at p in place of
   what was there; neither synced nor renamed into place, since once the
   file is saved the undo file from before is for another text: a crash may
   leave a part of them, so they carry a sum of their own (UndoKeep.tla
   "torn").  The one cost: a crash while the same text is written again loses
   its undo.  kept: into *data as file_load, no bytes if there is none.  0 ok,
   -1 error. */
int file_keep(const char *kind, const char *path, const char *p, size_t n);
int file_kept(const char *kind, const char *path, char **data, size_t *n);
/* removes the file at path (UTF-8): 0, or -1 with errno set; unlink on POSIX,
   DeleteFileW on Windows, where remove() takes the ANSI code page and so
   misses a non-ASCII name.  src/file removes files only through it, but for
   win.c's save, whose temp name is UTF-16 already. */
int file_remove(const char *path);
/* a rename, never onto a file that is there: -1, EEXIST.  On a file system
   without the flag (NFS) it looks, then renames, so a file made between the
   two is lost (Save.tla's check-then-rename window).  POSIX only: on
   Windows MoveFileExW without MOVEFILE_REPLACE_EXISTING refuses by itself */
int file_move(const char *from, const char *to);
/* Neovim's full name of a buffer (fix_fname()) into out, PATH_MAX bytes: the
   directory resolved (symlinks too), the last part as typed, so a symlink or
   a file not made yet keeps its name; GetFullPathNameW on Windows.  The
   directory must exist.  0 ok, -1 error. */
int  file_full(const char *path, char *out);
/* file_full, but a last part that is a symlink is resolved too (on Linux), as
   by realpath: the file a save writes.  It may not exist yet; a full
   path whose directory is gone stays as given.  0 ok, -1 error.  (thread
   0's, agreed 2026-12-27) */
int  file_real(const char *path, char *out);
/* The project of file (absolute, PATH_MAX): into out the nearest directory
   above it holding one of marks (".git": lspconfig's root_pattern,
   projectile's root); 0, or -1 with out the file's own directory. */
int  file_root(const char *file, const char *const *marks, char *out);

/* Crash journal (Vim's swap file; Neovim's place for it): the buffer as it
   was when journalling started (its base: the bytes, the core's state flags
   and the FileId they belong to), then every change since, appended as it
   happens and made durable at most a second later.  One per edited file in
   $XDG_STATE_HOME/homeros/journal/ (default ~/.local/state), named by the
   file's full path with '/' as '%'; a lock keeps a second editor out.
   Removed on a clean close; what a crash leaves is recovered at the next open,
   even if the file changed meanwhile, because the base is in the journal. */
typedef struct Journal Journal;
/* Opens path's journal.  0: nothing left behind.  1: recovered: *t (the
   caller frees it), *state and *id are the crashed session's text, flags and
   the file identity it was based on (keep that id, so a plain save refuses to
   overwrite a file changed since); the journal continues from there.
   -1: error; errno EWOULDBLOCK when another editor journals this file. */
int  journal_open(const char *path, Journal **j, Text **t,
                  unsigned *state, FileId *id);
/* What the journals of a text without a name are kept as: a buffer's text, or
   a session's layout (session.h), in $XDG_STATE_HOME/homeros/<kind>/. */
#define JOURNAL_TEXT "journal"
#define JOURNAL_SESSION "session"
/* The journal of a text without a name, which has a number for its path: n as
   journal_left gives it, or 0 for the first number that is free and holds no
   text.  Returns as journal_open. */
int  journal_nameless(const char *kind, int n, Journal **j, Text **t, unsigned *state, FileId *id);
/* The texts crashes left that no editor holds: fn (or NULL) gets the full
   path of each and n 0, or path NULL and the number n (above) of one without
   a name, and may open it.  Returns how many.  Journals without a text in
   them are removed.  None is locked while
   it is read, so no editor is kept from its own. */
int  journal_left(const char *kind, void (*fn)(void *ctx, const char *path, int n), void *ctx);
/* Before each change of the buffer (an edit, an undo or redo step): the first
   after journal_open or journal_saved records t, state and id as the base;
   later calls do nothing.  0 ok, -1 write error. */
int  journal_base(Journal *j, const Text *t, unsigned state, const FileId *id);
/* Each change (just before or after it is made): bytes [pos, pos + ndel)
   of the old text become ins; state is the core's flags.  0 ok, -1 write
   error. */
int  journal_edit(Journal *j, size_t pos, size_t ndel, const char *ins,
                  size_t nins, unsigned state);
void journal_saved(Journal *j);       /* after a save: empty, base again at the next change */
int  journal_due(const Journal *j);   /* ms until journal_sync is due, -1 if nothing is pending */
/* fdatasync what was appended.  0 ok, -1 not durable: warn, and call
   journal_base before the next change. */
int  journal_sync(Journal *j);
int  journal_nr(const Journal *j);    /* its number, 0 for a file's */
/* lets go of it: it stays, for journal_left to find */
void journal_leave(Journal *j);
void journal_close(Journal *j);       /* clean exit: removes the journal */
#endif
