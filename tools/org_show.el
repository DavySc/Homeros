;;; -*- lexical-binding: t -*-
;; Org's own display as the oracle for orgfx_conceal (package 16), with
;; Davy's settings (kittymax's kitty-org.el): org-pretty-entities,
;; org-hide-emphasis-markers, org-use-sub-superscripts '{}.  For each file,
;; "== name", then the runs after fontifying the whole buffer at once:
;; "c BEGIN END STRING" what compose-region shows there, "h BEGIN END"
;; invisible, "u BEGIN END" / "d BEGIN END" raised up / down.  Positions
;; are bytes from 0.  Then orgfx_latex's oracle: org-format-latex's walk
;; (org-latex-preview), "!tex BEGIN END DISPLAY" for each fragment or
;; environment it would cover, in order, and "!hdr VALUE" for each line of
;; org-export's :latex-header (orgfx_latex_header).
;; emacs -Q --batch -l tools/org_show.el FILE...
(require 'org)
(setq org-pretty-entities t org-hide-emphasis-markers t org-use-sub-superscripts '{})
;; Davy's choice (2026-11-21): the lattice and order symbols Org lacks, as
;; org-entities-user entries; src/org/entities.h is generated with them
(setq org-entities-user
      (mapcar (lambda (e) (list (car e) (concat "\\" (car e)) t (cdr e) (car e) (car e) (cdr e)))
              '(("top" . "⊤") ("bot" . "⊥") ("sqsubseteq" . "⊑") ("sqsubset" . "⊏") ("sqsupseteq" . "⊒")
                ("sqsupset" . "⊐") ("sqcup" . "⊔") ("sqcap" . "⊓") ("bigvee" . "⋁") ("bigwedge" . "⋀")
                ("subseteq" . "⊆") ("supseteq" . "⊇") ("mapsto" . "↦") ("models" . "⊨") ("vdash" . "⊢")
                ("implies" . "⟹") ("iff" . "⟺") ("mid" . "∣"))))
(load (expand-file-name "org_advice.el" (file-name-directory load-file-name)) nil t)
;; batch Emacs has no display to compose on: keep what Org asks for, one
;; cons a call, so that \Alpha\Alpha is two runs
(advice-add 'compose-region :before
            (lambda (a z &optional c &rest _) (put-text-property a z 'org-show-c (cons a c))))
(require 'ox-latex)
;; org-latex-preview's overlays: Org's own walk, the image stubbed; an
;; overlay it makes may be deleted by a later one over it (a captioned
;; environment's over its keywords' fragments), so what it leaves is read
(defvar org-show-made nil)
(advice-add 'org-create-formula-image :override #'ignore)
(advice-add 'org-place-formula-image :before
            (lambda (_l blk b e v &rest _)
              (push (list b e (if (or blk (string-match-p "\\`\\(\\$\\$\\|\\\\\\[\\)" v)) 1 0)) org-show-made)))
(setq org-preview-latex-image-directory (file-name-as-directory (make-temp-file "org-show" t)))
(defun org-show-tex ()
  ;; known difference: font-lock lends an unclosed source block's language
  ;; syntax to the text below it (c-mode's "=" is punctuation, so "$v$=" is
  ;; a fragment there); orgfx_latex reads with Org's own syntax table
  (with-silent-modifications (remove-text-properties (point-min) (point-max) '(syntax-table nil)))
  (setq org-show-made nil)
  (org--latex-preview-region (point-min) (point-max))
  (dolist (o (sort (seq-filter (lambda (o) (eq (overlay-get o 'org-overlay-type) 'org-latex-overlay)) (overlays-in (point-min) (point-max)))
                   (lambda (x y) (< (overlay-start x) (overlay-start y)))))
    (let ((b (overlay-start o)) (e (overlay-end o)))
      (princ (format "!tex %d %d %d\n" (1- (position-bytes b)) (1- (position-bytes e))
                     (nth 2 (seq-find (lambda (r) (and (= (car r) b) (= (nth 1 r) e))) org-show-made))))
      (delete-overlay o)))
  (let ((h (plist-get (org-export--get-inbuffer-options (org-export-get-backend 'latex)) :latex-header)))
    (when h (dolist (x (split-string h "\n")) (princ (format "!hdr %s\n" x))))))
(defun org-show-runs (kind prop val)
  (let ((p (point-min)))
    (while (< p (point-max))
      (let ((v (funcall val (get-text-property p prop)))
            (e (next-single-property-change p prop nil (point-max))))
        (when v
          (princ (format "%s %d %d%s\n" kind (1- (position-bytes p)) (1- (position-bytes e))
                         (if (stringp v) (concat " " v) ""))))
        (setq p e)))))
(dolist (file command-line-args-left)
  (with-temp-buffer
    (let ((coding-system-for-read 'utf-8-unix)) (insert-file-contents file))
    (org-mode)
    (princ (format "== %s\n" (file-name-nondirectory file)))
    (condition-case err
        (progn
          (font-lock-ensure)
          (org-show-runs "c" 'org-show-c #'cdr)
          (org-show-runs "h" 'invisible (lambda (v) (and v (not (eq v 'org-fold-outline)) t)))
          (let ((raise (lambda (v) (cadr (assq 'raise (and (consp v) (if (consp (car v)) v (list v))))))))
            (org-show-runs "u" 'display (lambda (v) (let ((r (funcall raise v))) (and r (> r 0)))))
            (org-show-runs "d" 'display (lambda (v) (let ((r (funcall raise v))) (and r (< r 0))))))
          (org-show-tex))
      (error (princ (format "!error %S\n" err))))))
(delete-directory org-preview-latex-image-directory t)
(setq command-line-args-left nil)
