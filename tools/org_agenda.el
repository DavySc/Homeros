;;; -*- lexical-binding: t; coding: utf-8 -*-
;; Org's agenda as the oracle for org_agenda (package 16), with Davy's
;; settings (kittymax's kitty-org.el and kitty-org-tools.el): for each
;; DIR, the .org files in it in name order are the agenda files and
;; DIR/cmd says what to show, "NOW KEY [ARG]": NOW in local minutes since
;; 1970, KEY a (week agenda), d (day agenda), t (TODO list), m (tags match
;; ARG), M (the same, TODO entries only).  Prints "== DIR", the agenda's
;; text, "--", then for each line the file and byte (from 0) of its
;; org-marker, or "-", and "--".  Run with TZ=UTC.
;; emacs -Q --batch -l tools/org_agenda.el DIR...
(let ((command-line-args-left nil)) (load (expand-file-name "org_todo.el" (file-name-directory load-file-name)) nil t))
(set-language-environment "UTF-8")   ; the files' bytes and the output: UTF-8
(setq text-quoting-style 'curve)     ; as Davy's graphical Emacs shows the headers' quotes, whatever the locale
(require 'org-agenda)
(require 'org-habit)
(setq org-agenda-start-with-log-mode t
      org-agenda-skip-deadline-if-done t
      org-agenda-skip-scheduled-if-done t
      org-agenda-tags-column 0
      org-agenda-block-separator ?─
      org-deadline-warning-days 5
      org-agenda-window-setup 'current-window
      org-habit-graph-column 50
      org-habit-preceding-days 21
      org-habit-following-days 7
      org-habit-show-habits-only-for-today t
      org-agenda-sticky nil
      ;; Davy's Emacs is graphical: the time grid and now line it draws there
      org-agenda-time-grid '((daily today require-timed) (800 1000 1200 1400 1600 1800 2000)
                             " ┄┄┄┄┄ " "┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄")
      org-agenda-current-time-string "← now ───────────────────────────────────────────────")
;; "now" with no time given (format-time-string with one argument, as the
;; time grid's now line asks), which org_todo.el's advice cannot fill
(advice-add 'format-time-string :filter-args
            (lambda (args) (if (cdr args) args (list (car args) org-todo-now))))
(dolist (dir command-line-args-left)
  (let* ((cmd (with-temp-buffer   ; "NOW KEY REST": REST the day offset of a and d, the match of m and M, blanks and all
                (insert-file-contents (expand-file-name "cmd" dir))
                (string-match "\\`\\([0-9]+\\) \\(.\\) ?\\(.*\\)" (buffer-string))
                (list (match-string 1 (buffer-string)) (match-string 2 (buffer-string)) (match-string 3 (buffer-string)))))
         (day (and (member (nth 1 cmd) '("a" "d")) (not (string= (nth 2 cmd) ""))
                   (+ (time-to-days (seconds-to-time (* 60 (string-to-number (car cmd))))) (string-to-number (nth 2 cmd)))))
         (org-agenda-files (directory-files dir t "\\.org\\'"))
         (key (nth 1 cmd)))
    (setq org-todo-now (seconds-to-time (* 60 (string-to-number (car cmd)))))
    (princ (format "== %s\n" (file-name-nondirectory (directory-file-name dir))))
    (cl-letf (((symbol-function 'current-time) (lambda () org-todo-now))
              ((symbol-function 'message) #'ignore))
      (condition-case err
          (progn
            (pcase key
              ("a" (org-agenda-list nil day 'week))
              ("d" (org-agenda-list nil day 'day))
              ("t" (org-todo-list))
              ("m" (org-tags-view nil (nth 2 cmd)))
              ("M" (org-tags-view t (nth 2 cmd))))
            (princ (buffer-substring-no-properties (point-min) (point-max)))
            (princ "\n--\n")
            (goto-char (point-min))
            (while (not (eobp))
              (let ((m (get-text-property (point) 'org-marker)))
                (princ (if (markerp m)
                           (format "%s %d\n" (file-name-nondirectory (buffer-file-name (marker-buffer m)))
                                   (1- (with-current-buffer (marker-buffer m) (position-bytes m))))
                         "-\n")))
              (forward-line 1))
            (princ "--\n"))
        (error (princ (format "!error %S\n--\n" err)))))
    (dolist (b (buffer-list))   ; the next DIR reads its files afresh
      (when (buffer-file-name b) (with-current-buffer b (set-buffer-modified-p nil)) (kill-buffer b)))))
(setq command-line-args-left nil)
