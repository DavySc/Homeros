;;; -*- lexical-binding: t -*-
;; Org's org-todo and structure commands as the oracle for org_todo_step
;; and org_struct (package 16), with Davy's settings and keys (kittymax's
;; kitty-org.el): for each FILE, the command in FILE.cmd, "POS STEPS" (POS a
;; byte from 0, the cursor; r and l org-todo 'right and 'left at it, the
;; others as org-struct-keys says, which move it), then "== name" and the
;; buffer after each step, each followed by "--", and for a structure step
;; " POINT" (a byte from 0) or " error".  A note a state asks for (@) is
;; stored empty at once, as C-c C-c on the note buffer.  The clock stands
;; at 2026-11-19 17:30; run with TZ=UTC.
;; emacs -Q --batch -l tools/org_todo.el FILE...
(require 'org)
(setq-default indent-tabs-mode nil)   ; Davy's (kitty-core.el)
(advice-add 'org-list-to-lisp :override (lambda (&rest _) (error "list")))   ; SPC o * on an item: org_struct does not copy org-list-to-subtree (Org's exporter)
;; org-list-insert-item keeps its structure by arithmetic; when that disagrees
;; with the list read again from the text (a split item whose sublist moves to
;; the new item: seeds 71 and 73, "[X]X] f"), Org writes at stale positions.
;; Often it writes nothing there.  The step is compared all the same; a
;; "!stale" line after it lets org_conform.py count a text that differs from
;; that step on as no answer (Org's bug), and only that.  One such step is a
;; difference Homeros keeps on purpose, its answer being the one Org gives
;; once it reads the list again: T at the end of "- [ ] a" over
;; "  - [ ] b\n    - [X] c" leaves b unchecked under a checked parent in Org,
;; checked in Homeros (test_org holds it).
;; Before inserting, org-list-insert-item deletes from the item's end to the
;; cursor's line, taking that for blank lines; a line indented as the list's
;; top item ends the list though in-item still finds the item, and Org deletes
;; the user's text ("\t- a\n  - c\n     \tmore", M in "more").  Homeros keeps
;; it: "!lost" marks the step as "!stale" does.
;; A list with a bullet or counter over 21 digits, which Org counts on in
;; bignums, Homeros refuses with an error (test_org holds it); x on a
;; heading whose subtree holds such a list is refused with it.
(defvar org-stale nil)
(advice-add 'org-list-insert-item :before   ; its own choice of item, then its test before the deletion
            (lambda (pos struct &rest _)
              (let* ((item (catch :exit
                             (let (i)
                               (pcase-dolist (`(,s ,_ ,_ ,_ ,_ ,_ ,e) struct) (cond ((> s pos) (throw :exit i)) ((< e pos) nil) (t (setq i s))))
                               (or i (caar (reverse struct))))))
                     (end (org-list-get-item-end item struct)))
                (when (and (< end pos) (string-match-p "[^ \t\n]" (buffer-substring-no-properties (1- end) (save-excursion (goto-char pos) (line-end-position)))))
                  (setq org-stale 'lost)))))
(advice-add 'org-list-insert-item :filter-return
            (lambda (struct)
              (let ((ends (lambda (st) (mapcar (lambda (e) (list (car e) (nth 1 e) (nth 6 e))) st))))
                (unless (equal (funcall ends struct) (funcall ends (save-excursion (goto-char (caar struct)) (org-list-struct))))
                  (setq org-stale (or org-stale t))))
              struct))
(advice-add 'y-or-n-p :override (lambda (&rest _) t))   ; "Continue?" after ten repeats: yes (the coordinator's call while Davy's card is open)
(setq org-todo-keywords '((sequence "TODO(t)" "NEXT(n)" "WAIT(w@)" "|" "DONE(d!)" "CANCELLED(c@)"))
      org-log-done 'time org-log-into-drawer t org-enforce-todo-dependencies t
      org-auto-align-tags nil org-tags-column 0 org-insert-heading-respect-content t)
(defconst org-struct-keys   ; kitty-org.el's keys
  '((?< . (lambda () (when (org-at-heading-p) (save-excursion (org-do-promote)))))   ; << on a heading
    (?> . (lambda () (when (org-at-heading-p) (save-excursion (org-do-demote)))))    ; >> on a heading
    (?K . org-move-subtree-up) (?J . org-move-subtree-down)   ; SPC o K, SPC o J
    (?h . org-insert-heading-respect-content)                 ; SPC o i h
    (?t . org-insert-todo-heading-respect-content)            ; SPC o i t
    (?T . org-insert-todo-heading)                            ; SPC o i T
    (?* . org-toggle-heading)                                 ; SPC o *
    (?M . (lambda () (if (org-at-table-p) (error "table") (org-meta-return))))   ; SPC RET; in a table org_struct stops (no table editing)
    (?x . org-toggle-checkbox)                                ; C-SPC
    (?P . org-priority-up) (?p . org-priority-down)           ; ciR, cir
    (?} . org-next-visible-heading) (?{ . org-previous-visible-heading)
    (?\] . org-forward-heading-same-level) (?\[ . org-backward-heading-same-level)
    (?u . outline-up-heading)))
(defconst org-todo-now (encode-time '(0 30 17 19 11 2026 nil nil 0)))
;; nil is now to Emacs's time functions in C too, which current-time does not reach
(dolist (f '((float-time 0) (decode-time 0) (format-time-string 1) (time-less-p 0 1) (time-subtract 0 1)
             (time-add 0 1) (time-convert 0) (time-equal-p 0 1)))
  (advice-add (car f) :filter-args
              (let ((ks (cdr f)))
                (lambda (args)
                  (let ((a (copy-sequence args)))
                    (dolist (k ks a)
                      (when (and (< k (length a)) (null (nth k a))) (setf (nth k a) org-todo-now))))))))
(defun org-todo-step (dir)
  (org-todo dir)
  (when (memq 'org-add-log-note post-command-hook)
    (let ((this-command org-log-note-this-command)) (org-add-log-note))
    (when (get-buffer "*Org Note*") (with-current-buffer "*Org Note*" (org-store-log-note)))))
(defvar buf nil)   ; the text's buffer: an error in the note leaves *Org Note* current
(dolist (f command-line-args-left)
  (let ((cmd (with-temp-buffer (insert-file-contents (concat f ".cmd")) (split-string (buffer-string)))))
    (with-temp-buffer
      (setq buf (current-buffer))
      (let ((coding-system-for-read 'utf-8-unix)) (insert-file-contents f))
      (let ((org-inhibit-startup t)) (delay-mode-hooks (org-mode)))
      (princ (format "== %s\n" (file-name-nondirectory f)))
      (cl-letf (((symbol-function 'current-time) (lambda () org-todo-now))
                ((symbol-function 'message) #'ignore))
        (let ((at (string-to-number (car cmd))))   ; the cursor: where a structure command leaves point
          (catch 'stop   ; Org stops org-todo at an error: no more steps, the text as it left it
            (dolist (d (string-to-list (cadr cmd)))
              (goto-char (or (byte-to-position (1+ at)) (point-max)))
              (let ((k (cdr (assq d org-struct-keys))))
                (if k
                    (condition-case err   ; a structure command's error leaves the cursor and goes on
                        (progn (org-fold-show-all) (setq org-stale nil)   ; Homeros folds nothing: the drawer a note opened is not hidden
                               (let ((last-command 'none)) (if (commandp k) (call-interactively k) (funcall k)))   ; not a repeat of the key
                               (setq at (1- (position-bytes (point))))
                               (princ (buffer-string)) (princ (format "-- %d\n" at)) (when org-stale (princ (if (eq org-stale 'lost) "!lost\n" "!stale\n"))))
                      (error (if (memq (car err) '(error user-error outline-before-first-heading))   ; the last: outline-up-heading's "Before first heading"
                                 (progn (princ (buffer-string)) (princ "-- error\n"))
                               (princ (format "!error %S\n" err)) (throw 'stop nil))))   ; Org's own bug (seed 45, a wrong-type-argument): no answer
                  (condition-case err
                      (progn (org-todo-step (if (eq d ?r) 'right 'left))
                             (princ (buffer-string)) (princ "--\n"))
                    (error (princ (with-current-buffer buf (buffer-string))) (princ (format "--\n!error %S\n" err)) (throw 'stop nil))))))))))))
(setq command-line-args-left nil)
