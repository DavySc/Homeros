;; Org's own org--latex-preview-region, image making stubbed: the overlays it leaves
;; and the fragments it asked an image for.  emacs -Q --batch -l real.el FILE...
(require 'org)
(require 'ox-latex)
;; the PR oracle's own settings (Davy's entities, org_advice.el), so only the walk differs
(setq org-pretty-entities t org-hide-emphasis-markers t org-use-sub-superscripts '{})
(setq org-entities-user
      (mapcar (lambda (e) (list (car e) (concat "\\" (car e)) t (cdr e) (car e) (car e) (cdr e)))
              '(("top" . "⊤") ("bot" . "⊥") ("sqsubseteq" . "⊑") ("sqsubset" . "⊏") ("sqsupseteq" . "⊒")
                ("sqsupset" . "⊐") ("sqcup" . "⊔") ("sqcap" . "⊓") ("bigvee" . "⋁") ("bigwedge" . "⋀")
                ("subseteq" . "⊆") ("supseteq" . "⊇") ("mapsto" . "↦") ("models" . "⊨") ("vdash" . "⊢")
                ("implies" . "⟹") ("iff" . "⟺") ("mid" . "∣"))))
(load "/home/claude/pr323/tools/org_advice.el" nil t)
(defvar rv-made nil)
(advice-add 'org-create-formula-image :override (lambda (&rest _) nil))
(advice-add 'org--make-preview-overlay :before (lambda (b e &rest _) (push (cons b e) rv-made)))
(setq org-preview-latex-image-directory (file-name-as-directory (make-temp-file "rv" t)))
(dolist (f command-line-args-left)
  (with-temp-buffer
    (let ((coding-system-for-read 'utf-8-unix)) (insert-file-contents f))
    (princ (format "== %s\n" f))
    (condition-case err
        (let ((org-inhibit-startup t)) (org-mode)
          (font-lock-ensure)
          (with-silent-modifications (remove-text-properties (point-min) (point-max) '(syntax-table nil)))
          (setq rv-made nil)
          (org--latex-preview-region (point-min) (point-max))
          (dolist (x (sort (reverse rv-made) (lambda (x y) (< (car x) (car y)))))
            (princ (format "!made %d %d\n" (1- (position-bytes (car x))) (1- (position-bytes (cdr x))))))
          (dolist (o (sort (seq-filter (lambda (o) (eq (overlay-get o 'org-overlay-type) 'org-latex-overlay)) (overlays-in (point-min) (point-max)))
                           (lambda (x y) (< (overlay-start x) (overlay-start y)))))
            (princ (format "!ov %d %d\n" (1- (position-bytes (overlay-start o))) (1- (position-bytes (overlay-end o)))))))
      (error (princ (format "!error %S\n" err))))))
(setq command-line-args-left nil)
