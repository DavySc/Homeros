;;; -*- lexical-binding: t -*-
;; how Org 9.8.7 merges :results (and what it keeps of other keys): emacs -Q --batch -l results.el
(require 'org) (require 'ob-sql)
(dolist (c '("#+PROPERTY: header-args :results silent\n#+begin_src sql :results table\nselect 1\n#+end_src\n"
             "#+PROPERTY: header-args :results append\n#+begin_src sql :results table\nselect 1\n#+end_src\n"
             "#+begin_src sql :results silent :results replace\nselect 1\n#+end_src\n"
             "#+begin_src sql :results append :results replace\nselect 1\n#+end_src\n"
             "* h\n:PROPERTIES:\n:header-args: :results none\n:END:\n#+begin_src sql :results value\nselect 1\n#+end_src\n"
             "#+begin_src sql :eval query\nselect 1\n#+end_src\n"
             "#+begin_src sql :results file :file out.txt\nselect 1\n#+end_src\n"
             "#+begin_src sql :colnames no :results raw\nselect 1\n#+end_src\n"
             "#+begin_src sql :session s :dir /tmp :cache yes\nselect 1\n#+end_src\n"))
  (with-temp-buffer (insert c) (org-mode) (goto-char (point-min)) (re-search-forward "begin_src")
    (let ((p (nth 2 (org-babel-get-src-block-info t))))
      (princ (format "%S\n  results=%S result-params=%S\n" c (cdr (assq :results p)) (cdr (assq :result-params p)))))))
