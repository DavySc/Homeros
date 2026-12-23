Repro files of the review of PR 264 (head ec2d2735). The scripts were run from scratch folders and keep their
/tmp/rv paths: set them to yours first (pty1.py's folder on sys.path, the editor as an absolute path).

- lsp-message.py, lsp-width.py (with pty1.py, which needs `pip install pyte`): B1 and B2. bin/clangd for the
  "a clangd on PATH" side is any script that reads its input (`exec cat >/dev/null`).
- probe.py: B4, N1, N2, N3: makes tests/test_rvp.c from tests/test_debug_front.c; `make -s test TESTS=rvp`.
- my-plants.txt, my-plants-result.txt: B3, in tools/planted.sh's format.
- back.c, cmp.py: the back-decode rule against objdump (python3 cmp.py /usr/bin/python3.12 20000 1).
- branch.py: the status line's branch on main and on the head, with no key and after jj (make flows).
