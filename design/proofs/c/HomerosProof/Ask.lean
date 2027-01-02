import HomerosProof.Stat

/-! # What src/file/file.c asks of the system and of state.c, and how its calls are read as steps of the model -/

namespace Homeros.Reader.Sv

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv} {f : function} {Q : Post} {e : env} {le : temp_env} {m m' : mem}

/-! ## The steps -/

/-- What was done, `l`, is a run of the model from `p` to `q`.  A `check` is an fstat, and a call that failed and that the C does not look at is no step. -/
inductive Path {P : Type} (G : P → Act → P → Prop) : P → List Act → P → Prop
  | nil {p} : Path G p [] p
  | step {p q r a l} : G p a q → Path G q l r → Path G p (a :: l) r
  | check {p q r i y l} : G p (.check i y) q → Path G q l r → Path G p (.fstat i y :: l) r
  | skip {p r l} : Path G p l r → Path G p (.fail :: l) r

theorem Path.append {P : Type} {G : P → Act → P → Prop} {p q r l l'} (h : Path G p l q) (h' : Path G q l' r) : Path G p (l ++ l') r := by
  induction h with
  | nil => exact h'
  | step g _ ih => exact .step g (ih h')
  | check g _ ih => exact .check g (ih h')
  | skip _ ih => exact .skip (ih h')

theorem Path.one {P : Type} {G : P → Act → P → Prop} {p q a} (g : G p a q) : Path G p [a] q := .step g .nil

/-- A run can be stopped anywhere. -/
theorem Path.cut {P : Type} {G : P → Act → P → Prop} {p r l l'} (h : Path G p (l ++ l') r) : ∃ q, Path G p l q ∧ Path G q l' r := by
  generalize hk : l ++ l' = k at h
  induction h generalizing l with
  | @nil p => obtain ⟨rfl, rfl⟩ := List.append_eq_nil_iff.1 hk; exact ⟨p, .nil, .nil⟩
  | @step p q r a k g h ih =>
    cases l with
    | nil => exact ⟨p, .nil, by cases hk; exact .step g h⟩
    | cons b l => cases hk; obtain ⟨q', h1, h2⟩ := ih rfl; exact ⟨q', .step g h1, h2⟩
  | @check p q r i y k g h ih =>
    cases l with
    | nil => exact ⟨p, .nil, by cases hk; exact .check g h⟩
    | cons b l => cases hk; obtain ⟨q', h1, h2⟩ := ih rfl; exact ⟨q', .check g h1, h2⟩
  | @skip p r k h ih =>
    cases l with
    | nil => exact ⟨p, .nil, by cases hk; exact .skip h⟩
    | cons b l => cases hk; obtain ⟨q', h1, h2⟩ := ih rfl; exact ⟨q', .skip h1, h2⟩

/-! ## The calls -/

/-- The string `s` at `b`. -/
def Str (m : mem) (b : block) (s : FPath) : Prop := Held m b 0 (s ++ [0]) ∧ 0 ∉ s

theorem Str.keep {W} {b : block} {s : FPath} (h : Str m b s) (w : Only W m m') (hW : ∀ i, ¬ W b i) : Str m' b s := ⟨h.1.only w fun i _ => hW i, h.2⟩

/-- A call that writes only what is the system's. -/
structure Sy (O : Fs xi ge) (m m' : mem) : Prop where
  only : Only (SysW O.sig O.err) m m'
  er : Er O.err m → Er O.err m'
/-- One that also writes `n` bytes at `b`. -/
structure Sy' (O : Fs xi ge) (b : block) (n : Nat) (m m' : mem) : Prop where
  only : Only (fun b' i => SysW O.sig O.err b' i ∨ Span b 0 n b' i) m m'
  er : Er O.err m → Er O.err m'

/-- A new descriptor `fd` for file `i`. -/
structure New (O : Fs xi ge) (fd i : Nat) (m m' : mem) : Prop where
  lt : fd < 2 ^ 31
  free : O.open_ m fd = none
  is_ : O.open_ m' fd = some (i, 0)
  rest : ∀ g, g ≠ fd → O.open_ m' g = O.open_ m g

abbrev bad (v : val) : Prop := v = .Vint (ir (-1))
abbrev good (v : val) : Prop := v = .Vint (ir 0)

/-- As the headers declare `open`: two parameters, then `...`. -/
abbrev vfun (args : List type) (res : type) : type := .Tfunction args res { cc_vararg := some (zOfInt 2), cc_unproto := false, cc_structret := false }

structure CallsV (xi : ExternalCalls) (ge : genv) (id : ident) (targs : List type) (tres : type) (S : FunSpec) : Prop where
  ex : ∃ b fd, Genv.find_symbol ge.genv_genv id = some b ∧ Genv.find_funct ge.genv_genv (.Vptr b Ptrofs.zero) = some fd ∧ type_of_fundef fd = vfun targs tres ∧ Satisfies xi ge fd S

theorem wp_callsV {optid : Option ident} {id : ident} {S : FunSpec} {targs : List type} {tres : type} {al : List expr} {vargs : List val} (hn : CallsV xi ge id targs tres S)
    (he : PTree.get id e = none) (hargs : Exec.evalExprlist ge e le m al targs = some vargs) (hpre : S.pre vargs m)
    (h : ∀ t v m', S.post vargs m t v m' → Q.normal t e (set_opttemp optid v le) m') : Wp xi ge f (skip1 (.Scall optid (.Evar id (vfun targs tres)) al)) Q e le m := by
  obtain ⟨b, fd, hsym, hfun, hty, hS⟩ := hn.ex
  apply wp_seq; apply wp_skip
  refine wp_call (vf := .Vptr b Ptrofs.zero) (vargs := vargs) fd S hS rfl ?_ hargs hfun hty hpre h
  simp only [Exec.evalExpr, Exec.lvalOfVar, he, hsym]; rfl

/-- The calls, each with every answer it may give.  `acts` says what was done to the files. -/
structure Ask (O : Fs xi ge) : Prop where
  /-- open, of a file that is there: for reading (O_CLOEXEC), or for both -/
  open_ : ∀ (pb : block) (p : FPath) (fl : Int), fl = 524288 ∨ fl = 524290 → CallsV xi ge (idOf 104) [tptr tschar, tint] tint
    { pre := fun args m => args = [.Vptr pb (ofs 0), .Vint (ir fl)] ∧ Str m pb p
      post := fun _ m t v m' => Sy O m m' ∧ ((bad v ∧ O.acts t = [.openf p none] ∧ O.open_ m' = O.open_ m) ∨ ∃ fd i : Nat, v = .Vint (ir fd) ∧ New O fd i m m' ∧ O.acts t = [.openf p (some i)]) }
  fstat : ∀ (fd i o : Nat) (sb : block), Calls xi ge (idOf 115) [tint, tptr tSt] tint
    { pre := fun args m => args = [.Vint (ir fd), .Vptr sb (ofs 0)] ∧ O.open_ m fd = some (i, o) ∧ Room m sb 0 144 ∧ sb ≠ O.sig ∧ sb ≠ O.err
      post := fun _ m t v m' => Sy' O sb 144 m m' ∧ O.open_ m' = O.open_ m ∧ ((bad v ∧ O.acts t = [.fstat i none]) ∨ ∃ x, good v ∧ O.acts t = [.fstat i (some x)] ∧ StAt m' sb x) }
  close : ∀ (fd : Nat), Calls xi ge (idOf 121) [tint] tint
    { pre := fun args m => args = [.Vint (ir fd)] ∧ ∃ x, O.open_ m fd = some x
      post := fun _ m t _ m' => Sy O m m' ∧ O.acts t = [] ∧ O.open_ m' fd = none ∧ ∀ g, g ≠ fd → O.open_ m' g = O.open_ m g }
  fsync : ∀ (fd i o : Nat), Calls xi ge (idOf 129) [tint] tint
    { pre := fun args m => args = [.Vint (ir fd)] ∧ O.open_ m fd = some (i, o)
      post := fun _ m t v m' => Sy O m m' ∧ O.open_ m' = O.open_ m ∧ ((good v ∧ O.acts t = [.sync i]) ∨ (bad v ∧ O.acts t = [.fail])) }
  ftruncate : ∀ (fd i o k : Nat), Calls xi ge (idOf 130) [tint, tlong] tint
    { pre := fun args m => args = [.Vint (ir fd), .Vlong (lr k)] ∧ k < 2 ^ 63 ∧ O.open_ m fd = some (i, o)
      post := fun _ m t v m' => Sy O m m' ∧ O.open_ m' = O.open_ m ∧ ((good v ∧ O.acts t = [.cut i k]) ∨ (bad v ∧ O.acts t = [.fail])) }
  /-- lseek, to the start -/
  lseek : ∀ (fd i o : Nat), Calls xi ge (idOf 120) [tint, tlong, tint] tlong
    { pre := fun args m => args = [.Vint (ir fd), .Vlong (lr (0 : Nat)), .Vint (ir 0)] ∧ O.open_ m fd = some (i, o)
      post := fun _ m t v m' => Sy O m m' ∧ (∀ g, g ≠ fd → O.open_ m' g = O.open_ m g) ∧
        ((v = .Vlong (lr (0 : Nat)) ∧ O.acts t = [] ∧ O.open_ m' fd = some (i, 0)) ∨ (v = .Vlong (lr (-1)) ∧ O.acts t = [.fail] ∧ O.open_ m' fd = some (i, o))) }
  pread : preadFn O
  /-- state.c: `file_remove`, unlink -/
  remove : ∀ (pb : block) (p : FPath), Calls xi ge (idOf 75) [tptr tschar] tint
    { pre := fun args m => args = [.Vptr pb (ofs 0)] ∧ Str m pb p
      post := fun _ m t v m' => Sy O m m' ∧ O.open_ m' = O.open_ m ∧ ((good v ∧ O.acts t = [.del p]) ∨ (bad v ∧ O.acts t = [.fail])) }
  /-- state.c: a new file, under a name that is not `p` -/
  backup : ∀ (pb bb : block) (p : FPath), Calls xi ge (idOf 79) [tptr tschar, tptr tschar, tulong] tint
    { pre := fun args m => args = [.Vptr pb (ofs 0), .Vptr bb (ofs 0), .Vlong (lr (4096 : Nat))] ∧ Str m pb p ∧ Room m bb 0 4096 ∧ bb ≠ pb ∧ bb ≠ O.sig ∧ bb ≠ O.err
      post := fun _ m t v m' => Sy' O bb 4096 m m' ∧ ((bad v ∧ (∃ b, O.acts t = [.make b none]) ∧ O.open_ m' = O.open_ m) ∨
        ∃ (fd j : Nat) (b : FPath), v = .Vint (ir fd) ∧ New O fd j m m' ∧ O.acts t = [.make b (some j)] ∧ b ≠ p ∧ Str m' bb b) }
  /-- state.c: the directory that holds the name -/
  syncdir : ∀ (pb : block) (p : FPath), Calls xi ge (idOf 82) [tptr tschar] tint
    { pre := fun args m => args = [.Vptr pb (ofs 0)] ∧ Str m pb p
      post := fun _ m t v m' => Sy O m m' ∧ O.open_ m' = O.open_ m ∧ ((good v ∧ O.acts t = [.syncdir p]) ∨ (bad v ∧ O.acts t = [.fail])) }
  /-- state.c: a copy of a string, cut to `n` - 1 bytes -/
  copy : ∀ (kb pb : block) (n : Nat) (p : FPath), Calls xi ge (idOf 81) [tptr tschar, tulong, tptr tschar] .Tvoid
    { pre := fun args m => args = [.Vptr kb (ofs 0), .Vlong (lr n), .Vptr pb (ofs 0)] ∧ Str m pb p ∧ Room m kb 0 n ∧ kb ≠ pb ∧ 0 < n ∧ n < 2 ^ 63
      post := fun _ m t _ m' => t = E0 ∧ Wrote kb 0 n m m' ∧ Str m' kb (p.take (n - 1)) }
  /-- journal.c: the same file, unchanged -/
  same : ∀ (ab bb : block) (x y : Option Fid), Calls xi ge (idOf 83) [tptr tFid, tptr tFid] tint
    { pre := fun args m => args = [.Vptr ab (ofs 0), .Vptr bb (ofs 0)] ∧ IdAt m ab x ∧ IdAt m bb y ∧ (∀ z, x = some z → FidOk z) ∧ ∀ z, y = some z → FidOk z
      post := fun _ m t v m' => t = E0 ∧ m' = m ∧ v = Val.of_bool (decide (x = y)) }

/-! ## Runs of whole loops -/

section
variable {path : FPath} {new : List UInt8} {seen : Option Fid} {force : Prop}
open Disk.Place

theorem Wrs.fill {i : Nat} {y : Fid} {k : Option (Bak FPath)} {q : List UInt8} {l : List Act} (h : Wrs i 0 q l) (hq : q <+: new) : Path (Go path new seen force) (.fill i y k 0) l (.fill i y k q.length) := by
  induction h with
  | nil => exact .nil
  | @snoc s l p h ih =>
    rw [List.length_append]
    refine (ih ((List.prefix_append _ _).trans hq)).append (.one ?_)
    rw [Nat.zero_add]
    exact .fill (by obtain ⟨r, rfl⟩ := hq; exact ⟨r, by simp⟩)

/-- A piece of what was read, written. -/
theorem Wrs.copy {i j : Nat} {y : Fid} {b : FPath} {r q : List UInt8} {n o : Nat} {l : List Act} (h : Wrs j o q l) (ho : o = n) (hq : q <+: r) :
    Path (Go path new seen force) (.copy i y b j n r) l (.copy i y b j (n + q.length) (r.drop q.length)) := by
  subst ho
  induction h with
  | nil => exact .nil
  | @snoc s l p h ih =>
    rw [List.length_append]
    refine (ih ((List.prefix_append _ _).trans hq)).append (.one ?_)
    have := Go.wrote (path := path) (new := new) (seen := seen) (force := force) (i := i) (y := y) (b := b) (j := j) (k := o + s.length) (r := r.drop s.length) (s := p) (by obtain ⟨r, rfl⟩ := hq; exact ⟨r, by simp⟩)
    rwa [List.drop_drop, Nat.add_assoc] at this

theorem Cpy.copy {i j : Nat} {y : Fid} {b : FPath} {s : List UInt8} {l : List Act} (h : Cpy i j 0 s l) : Path (Go path new seen force) (.copy i y b j 0 []) l (.copy i y b j s.length []) := by
  induction h with
  | nil => exact .nil
  | @snoc s l r l' h hr hw ih =>
    refine ih.append (.step (.read hr) ?_)
    have := Wrs.copy (path := path) (new := new) (seen := seen) (force := force) (i := i) (y := y) (b := b) (n := s.length) hw (Nat.zero_add _) (List.prefix_refl r)
    rwa [List.drop_length, ← List.length_append] at this

theorem Wrs.back {i : Nat} {y : Fid} {k : Bak FPath} {r q : List UInt8} {n o : Nat} {l : List Act} (h : Wrs i o q l) (ho : o = n) (hq : q <+: r) :
    Path (Go path new seen force) (.back i y k n r) l (.back i y k (n + q.length) (r.drop q.length)) := by
  subst ho
  induction h with
  | nil => exact .nil
  | @snoc s l p h ih =>
    rw [List.length_append]
    refine (ih ((List.prefix_append _ _).trans hq)).append (.one ?_)
    have := Go.rewrote (path := path) (new := new) (seen := seen) (force := force) (i := i) (y := y) (k := k) (n := o + s.length) (r := r.drop s.length) (s := p) (by obtain ⟨r, rfl⟩ := hq; exact ⟨r, by simp⟩)
    rwa [List.drop_drop, Nat.add_assoc] at this

theorem Cpy.back {i : Nat} {y : Fid} {k : Bak FPath} {s : List UInt8} {l : List Act} (h : Cpy k.j i 0 s l) : Path (Go path new seen force) (.back i y k 0 []) l (.back i y k s.length []) := by
  induction h with
  | nil => exact .nil
  | @snoc s l r l' h hr hw ih =>
    refine ih.append (.step (.reread hr) ?_)
    have := Wrs.back (path := path) (new := new) (seen := seen) (force := force) (i := i) (y := y) (k := k) (n := s.length) hw (Nat.zero_add _) (List.prefix_refl r)
    rwa [List.drop_length, ← List.length_append] at this
end

end Homeros.Reader.Sv
