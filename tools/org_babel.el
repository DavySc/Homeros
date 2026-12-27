;;; -*- lexical-binding: t -*-
;; Org's Babel as the oracle for org_src, org_result and org_table (package
;; 16): for each FILE, FILE.cmd holds "POS KIND" (POS a byte from 0) and
;; then a result's lines.  Prints "== name", then for the source block at
;; POS its language, the header arguments org-babel-keys names as ":KEY
;; VALUE", its body between "body" and "--", and the buffer after
;; org-babel-insert-result with :results replace: KIND t the lines as a
;; table (cells between tabs, the first the names, a | as \vert{}), m the
;; lines as text, d in a drawer.  "none" when POS is in no source block.
;; Its indentation is kept in the body, as org_src does.
;; emacs -Q --batch -l tools/org_babel.el FILE...
(require 'org)
(require 'ob-sql)
(setq org-src-preserve-indentation t)
(setq-default indent-tabs-mode nil)   ; Davy's (kitty-core.el)
(defconst org-babel-keys '(:dbconnection :dbbliss :eval :engine))
(dolist (f command-line-args-left)
  (let* ((cmd (with-temp-buffer (let ((coding-system-for-read 'utf-8-unix)) (insert-file-contents (concat f ".cmd"))) (split-string (buffer-string) "\n")))
         (at (split-string (car cmd))) (lines (butlast (cdr cmd))) (kind (cadr at)))
    (with-temp-buffer
      (let ((coding-system-for-read 'utf-8-unix)) (insert-file-contents f))
      (org-mode)
      (princ (format "== %s\n" (file-name-nondirectory f)))
      (goto-char (or (byte-to-position (1+ (string-to-number (car at)))) (point-max)))
      (cl-letf (((symbol-function 'message) #'ignore))
        (condition-case err
            (let ((info (and (eq (org-element-type (org-element-at-point)) 'src-block)
                             (progn (goto-char (org-element-post-affiliated (org-element-at-point))) (org-babel-get-src-block-info t)))))
              (if (not info) (princ "none\n")
                (princ (format "%s\n" (or (car info) "")))
                (dolist (k org-babel-keys)
                  (when (assq k (nth 2 info)) (princ (format "%s %s\n" k (or (cdr (assq k (nth 2 info))) "")))))
                (princ (format "body\n%s\n--\n" (nth 1 info)))
                (pcase kind
                  ("t" (let ((rows (mapcar (lambda (l) (split-string (string-replace "|" "\\vert{}" l) "\t")) lines)))
                         (org-babel-insert-result (cons (car rows) (cons 'hline (cdr rows))) '("replace") info)))
                  ("m" (org-babel-insert-result (mapconcat #'identity lines "\n") '("replace") info))
                  ("d" (org-babel-insert-result (mapconcat #'identity lines "\n") '("replace" "drawer") info)))
                (princ (buffer-string)) (princ "\n--\n")))
          (error (princ (format "!error %s\n" (error-message-string err)))))))))
