import HomerosProof.InPlace

/-! # `save_in_place`: after a write that failed, the copy is put back -/

namespace Homeros.Reader.Sv

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv} {f : function} {Q : Post} {e : env} {le : temp_env} {m m' m₀ m₁ : mem}

/-! ## `&&` chains -/

/-- `x == 0`, as a `bool`. -/
abbrev is0 (r : Nat) (ty : type) : expr := .Ecast (.Ebinop .Oeq (tmp r ty) (ci 0 tint) tint) tbool
abbrev andS (X r Y : Nat) (ty : type) (id : ident) (targs : List type) (al : List expr) : statement :=
  .Sifthenelse (tmp X tint) (.Ssequence (skip1 (.Scall (some (idOf r)) (.Evar id (tfun targs ty)) al)) (.Sset (idOf Y) (is0 r ty))) (.Sset (idOf Y) (ci 0 tint))

/-- What `r == 0` says. -/
def Zr (ge : genv) (ty : type) (v : val) (b : Bool) : Prop := ∀ m, sem_binary_operation ge.genv_cenv .Oeq v ty (.Vint (ir 0)) tint m = some (Val.of_bool b)

theorem zr_good {v} (h : good v) : Zr ge tint v true := fun _ => by rw [h]; rfl
theorem zr_bad {v} (h : bad v) : Zr ge tint v false := fun _ => by rw [h]; rfl

theorem cast_b (b : Bool) : sem_cast (Val.of_bool b) tint tbool m = some (Val.of_bool b) := by cases b <;> rfl

theorem wp_is0 {r Y : Nat} {ty : type} {v : val} {b : Bool} (hr : PTree.get (idOf r) le = some v) (hz : Zr ge ty v b) (hq : Q.normal E0 e (PTree.set (idOf Y) (Val.of_bool b) le) m) :
    Wp xi ge f (.Sset (idOf Y) (is0 r ty)) Q e le m :=
  wp_set (eval_cast (eval_bin (eval_tmp hr) (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) (hz m)) (cast_b b)) hq

theorem wp_and {X r Y : Nat} {ty : type} {id : ident} {targs : List type} {al : List expr} {g : Bool} (hX : PTree.get (idOf X) le = some (Val.of_bool g))
    (h0 : g = false → Q.normal E0 e (PTree.set (idOf Y) (Val.of_bool false) le) m)
    (h1 : g = true → ∃ (S : FunSpec) (vargs : List val), Calls xi ge id targs ty S ∧ PTree.get id e = none ∧ Exec.evalExprlist ge e le m al targs = some vargs ∧ S.pre vargs m ∧
      ∀ t v m', S.post vargs m t v m' → ∃ b, Zr ge ty v b ∧ Q.normal t e (PTree.set (idOf Y) (Val.of_bool b) (PTree.set (idOf r) v le)) m') :
    Wp xi ge f (andS X r Y ty id targs al) Q e le m := by
  refine wp_if (eval_tmp hX) (Exec.bool_of_bool _ _ _) ?_
  cases g with
  | false => exact wp_set (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]) (h0 rfl)
  | true =>
    obtain ⟨S, vargs, hc, hn, ha, hp, h⟩ := h1 rfl
    apply wp_seq
    refine wp_calls hc hn ha hp fun t v m' hs => ?_
    obtain ⟨b, hz, hq⟩ := h t v m' hs
    refine wp_is0 (v := v) (temps_gss _ _ _) hz ?_
    show Q.normal (t ++ E0) _ _ _
    rw [append_E0]; exact hq

theorem eval_struct {i j : ident} {b : block} (h : PTree.get i e = some (b, .Tstruct j at0)) : Exec.evalExpr ge e le m (.Evar i (.Tstruct j at0)) = some (.Vptr b (ofs 0)) := by
  simp only [Exec.evalExpr, lval_var h]; rfl

theorem Thru.only' {W : block → Z → Prop} (h : Thru (fun _ => False) W m m') : Only W m m' :=
  ⟨Mem.unchanged_on_implies _ _ _ _ h.rest fun _ _ hn hv => ⟨hv, id, hn⟩, fun _ _ _ _ hp => h.perm _ _ _ _ (Mem.perm_valid_block _ _ _ _ _ hp) id hp⟩

theorem In.valid {O : Fs xi ge} {vars V W} (h : In O vars m₀ m₁ V W m) (F : Fr O vars e m₀ m₁ V W) {b : block} (hb : Mem.valid_block m₀ b) : Mem.valid_block m b :=
  Mem.valid_block_unchanged_on _ _ _ _ h.only.rest (Mem.valid_block_unchanged_on _ _ _ _ F.lcl.ent.only.rest hb)

/-- A statement, and what holds after it. -/
theorem wp_run {s : statement} {P : trace → temp_env → mem → Prop} (h : Wp xi ge f s { normal := fun t e' le' m' => e' = e ∧ P t le' m' } e le m) (hq : ∀ t le' m', P t le' m' → Q.normal t e le' m') : Wp xi ge f s Q e le m :=
  wp_conseq (fun _ _ _ _ (h : _ ∧ _) => by rw [h.1]; exact hq _ _ _ h.2) (fun _ _ _ _ (h : False) => h.elim) (fun _ _ _ _ (h : False) => h.elim) (fun _ _ _ (h : False) => h.elim) h

/-! ## The state once the copy is made -/

/-- What the calls after that may write. -/
def Qt (O : Fs xi ge) (V : ident → block) (b : block) (_ : Z) : Prop := b = O.sig ∨ b = O.err ∨ b = V (idOf 131) ∨ b = V (idOf 141) ∨ b = V (idOf 153)

/-- The copy, if there is one, and the file's identity before. -/
structure Bk (V : ident → block) (k : Option (Disk.Place.Bak FPath)) (y : Fid) (le : temp_env) (m : mem) : Prop where
  t144 : PTree.get (idOf 154) le = some (Val.of_bool k.isSome)
  str : ∀ b, k = some b → Str m (V (idOf 151)) b.b
  bef : IdAt m (V (idOf 152)) (some y)
  ok : FidOk y

/-- `b`, a descriptor or -1. -/
structure Bf (O : Fs xi ge) (m₀ : mem) (fd j : Nat) (w : Int) (m : mem) : Prop where
  lo : -2 ^ 31 ≤ w
  hi : w < 2 ^ 31
  op : 0 ≤ w → ∃ fb : Nat, w = fb ∧ (∃ o, O.open_ m fb = some (j, o)) ∧ O.open_ m₀ fb = none ∧ fb ≠ fd

theorem Path.and {O : Fs xi ge} {P : Type} {G : P → Act → P → Prop} {p q r t t'} (h : Path G p (O.acts t) q) (h' : Path G q (O.acts t') r) : Path G p (O.acts (t ++ t')) r := by rw [O.app]; exact h.append h'

theorem Res.pre {O : Fs xi ge} {a : Arg} {p q t t' v} (h : Path a.Go p (O.acts t) q) (h' : Res O a m₀ q t' v m') : Res O a m₀ p (t ++ t') v m' :=
  ⟨h'.1, h'.2.1, h'.2.2.1, h'.2.2.2.elim fun p' h2 => ⟨p', by rw [O.app]; exact h.append h2.1, h2.2⟩⟩

section
variable {O : Fs xi ge} {T : FText xi ge} {a : Arg} {V : ident → block} {fd i : Nat} (C : Cx O T a e m₀ m₁ V fd)

theorem Bk.set {k y} (h : Bk V k y le m) (j : ident) (v : val) (hj : j ≠ idOf 154) : Bk V k y (PTree.set j v le) m := ⟨(temps_gso _ _ hj.symm).trans h.t144, h.str, h.bef, h.ok⟩

include C
theorem Cx.v141 : ∀ i, ¬ Qt O V (V (idOf 151)) i := by
  have h := vb; have I := C.F.lcl.inj
  rintro i (q | q | q | q | q)
  · exact C.F.lcl.old C.F.sig h q
  · exact C.F.lcl.old C.F.verr h q
  · exact absurd (I _ h (idOf 131, tSt) (by decide) q) (by decide)
  · exact absurd (I _ h (idOf 141, tlong) (by decide) q) (by decide)
  · exact absurd (I _ h (idOf 153, tFid) (by decide) q) (by decide)
theorem Cx.v142 : ∀ i, ¬ Qt O V (V (idOf 152)) i := by
  have h : ((idOf 152, tFid) : ident × type) ∈ vars := by decide
  have I := C.F.lcl.inj
  rintro i (q | q | q | q | q)
  · exact C.F.lcl.old C.F.sig h q
  · exact C.F.lcl.old C.F.verr h q
  · exact absurd (I _ h (idOf 131, tSt) (by decide) q) (by decide)
  · exact absurd (I _ h (idOf 141, tlong) (by decide) q) (by decide)
  · exact absurd (I _ h (idOf 153, tFid) (by decide) q) (by decide)
theorem Cx.old {b : block} (hb : Mem.valid_block m₀ b) (h1 : b ≠ O.sig) (h2 : b ≠ O.err) : ∀ i, ¬ Qt O V b i := by
  rintro i (q | q | q | q | q)
  · exact h1 q
  · exact h2 q
  · exact C.F.lcl.old hb (x := (idOf 131, tSt)) (by decide) q.symm
  · exact C.F.lcl.old hb (x := (idOf 141, tlong)) (by decide) q.symm
  · exact C.F.lcl.old hb (x := (idOf 153, tFid)) (by decide) q.symm

theorem Bk.keep {k y} (h : Bk V k y le m) (w : Only (Qt O V) m m') : Bk V k y le m' :=
  ⟨h.t144, fun b hb => (h.str b hb).keep w C.v141, h.bef.keep w fun i _ => C.v142 i, h.ok⟩

theorem At.keep (h : At O a m₀ m₁ V fd i le m) (w : Only (Qt O V) m m') (er : Er O.err m → Er O.err m') (hf : ∀ g, O.open_ m₀ g ≠ none → O.open_ m' g = O.open_ m g) (ho : ∃ o, O.open_ m' fd = some (i, o)) :
    At O a m₀ m₁ V fd i le m' := by
  refine ⟨⟨h.I.only.trans (w.mono fun b i q => ?_), er h.I.er, fun g hg => (hf g hg).trans (h.I.fds g hg)⟩, h.tmp, ho, h.seen.keep w fun i _ => C.old C.vid C.P.is_.1 C.P.is_.2 i⟩
  rcases q with q | q | q | q | q
  · exact .inr (.inl (.inl q))
  · exact .inr (.inl (.inr q))
  · exact .inl ⟨(idOf 131, tSt), by decide, q⟩
  · exact .inl ⟨(idOf 141, tlong), by decide, q⟩
  · exact .inl ⟨(idOf 153, tFid), by decide, q⟩

omit C in
theorem Sy.qt (s : Sy O m m') : Only (Qt O V) m m' := s.only.mono fun _ _ h => h.elim .inl fun h => .inr (.inl h)

/-! ## The copy is put back -/

abbrev errno146 : statement := errG 156 240
abbrev reopen : statement := skip1 (.Sifthenelse (tmp 154 tint) (.Ssequence (skip1 (.Scall (some (idOf 241)) (.Evar (idOf 104) (vfun [tptr tschar, tint] tint)) [bakE, .Ebinop .Oor (ci 0 tint) (ci 524288 tint) tint])) (.Sset (idOf 95) (tmp 241 tint))) .Sskip)
abbrev keepS : statement := skip1 (.Sifthenelse (tmp 154 tint) (skip1 (.Scall none (.Evar (idOf 81) (tfun [tptr tschar, tulong, tptr tschar] .Tvoid)) [tmp 149 (tptr tschar), tmp 150 tulong, bakE])) .Sskip)
abbrev bGe (s1 s2 : statement) : statement := skip1 (.Sifthenelse (.Ebinop .Oge (tmp 95 tint) (ci 0 tint) tint) s1 s2)
abbrev chainU : statement := .Ssequence (.Ssequence (.Ssequence (.Ssequence
  (bGe (.Ssequence (skip1 (.Scall (some (idOf 243)) (.Evar (idOf 120) (tfun [tint, tlong, tint] tlong)) [tmp 136 tint, ci 0 tint, ci 0 tint])) (.Sset (idOf 242) (is0 243 tlong))) (.Sset (idOf 242) (ci 0 tint)))
  (andS 242 245 244 tint (idOf 146) [tint, tint] [tmp 95 tint, tmp 136 tint]))
  (andS 244 247 246 tint (idOf 130) [tint, tlong] [tmp 136 tint, .Ecast (.Efield (.Evar (idOf 152) tFid) (idOf 5) tulong) tlong]))
  (andS 246 249 248 tint (idOf 129) [tint] [tmp 136 tint]))
  (.Sifthenelse (tmp 248 tint) rmBak keepS)
abbrev undoS : statement := .Ssequence errno146 (.Ssequence reopen (.Ssequence chainU tailS))

end

/-- The state while the copy is put back. -/
structure Un (O : Fs xi ge) (a : Arg) (m₀ m₁ : mem) (V : ident → block) (fd i : Nat) (k : Option (Disk.Place.Bak FPath)) (y : Fid) (z : Lib.Integers.int) (j : Nat) (w : Int) (le : temp_env) (m : mem) : Prop where
  at_ : At O a m₀ m₁ V fd i le m
  bk : Bk V k y le m
  t146 : PTree.get (idOf 156) le = some (.Vint z)
  t88 : PTree.get (idOf 95) le = some (.Vint (ir w))
  bf : Bf O m₀ fd j w m

section
variable {O : Fs xi ge} {T : FText xi ge} {a : Arg} {V : ident → block} {fd i : Nat} {k : Option (Disk.Place.Bak FPath)} {y : Fid} {z : Lib.Integers.int} {j : Nat} {w : Int} (C : Cx O T a e m₀ m₁ V fd)

theorem Un.set (h : Un O a m₀ m₁ V fd i k y z j w le m) (x : ident) (v : val) (hx : (idOf 154 :: idOf 156 :: idOf 95 :: (base a fd).map Prod.fst).contains x = false) : Un O a m₀ m₁ V fd i k y z j w (PTree.set x v le) m := by
  simp only [List.contains_cons, Bool.or_eq_false_iff, beq_eq_false_iff_ne] at hx
  exact ⟨h.at_.set _ _ hx.2.2.2, h.bk.set _ _ hx.1, (temps_gso _ _ hx.2.1.symm).trans h.t146, (temps_gso _ _ hx.2.2.1.symm).trans h.t88, h.bf⟩

include C
theorem Un.keep (h : Un O a m₀ m₁ V fd i k y z j w le m) (s : Only (Qt O V) m m') (er : Er O.err m → Er O.err m') (hf : ∀ g, g ≠ fd → O.open_ m' g = O.open_ m g) (ho : ∃ o, O.open_ m' fd = some (i, o)) :
    Un O a m₀ m₁ V fd i k y z j w le m' :=
  ⟨h.at_.keep C s er (fun g hg => hf g fun e => hg (e ▸ C.fresh)) ho, h.bk.keep C s, h.t146, h.t88, h.bf.lo, h.bf.hi, fun h0 => by
    obtain ⟨fb, h1, h2, h3, h4⟩ := h.bf.op h0; exact ⟨fb, h1, by rw [hf fb h4]; exact h2, h3, h4⟩⟩

/-- How `Go` moves while the copy is put back: `g` says that nothing failed yet. -/
abbrev orStuck (i : Nat) (y : Fid) (b : Disk.Place.Bak FPath) (p : Disk.Place.Pc FPath Fid) (g : Bool) : Disk.Place.Pc FPath Fid := if g then p else .stuck i y b

/-- The four calls that put the copy back, its removal or its name kept, and the end. -/
theorem wp_chainU {b : Disk.Place.Bak FPath} (hj : b.j = j) (hcf : ∀ fa i oa fb j o, Calls xi ge (idOf 146) [tint, tint] tint (copySpec' O fa i oa fb j o)) (hsz : y.size < 2 ^ 63) (h : Un O a m₀ m₁ V fd i (some b) y z j w le m) :
    Wp xi ge fl.fn.save_in_place (.Ssequence chainU tailS) { normal := fun _ _ _ _ => False, ret := Res O a m₀ (orStuck i y b (.back i y b 0 []) (decide (0 ≤ w))) } e le m := by
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_seq; apply wp_seq
  -- lseek
  refine wp_run (P := fun t le m => ∃ g, PTree.get (idOf 242) le = some (Val.of_bool g) ∧ (g = true → 0 ≤ w ∧ O.open_ m fd = some (i, 0)) ∧ Un O a m₀ m₁ V fd i (some b) y z j w le m ∧
    Path a.Go (orStuck i y b (.back i y b 0 []) (decide (0 ≤ w))) (O.acts t) (orStuck i y b (.back i y b 0 []) g)) ?_ ?_
  · apply wp_seq; apply wp_skip
    refine wp_if (b := decide (0 ≤ w)) (eval_bin (eval_tmp h.t88) (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) (ge0 h.bf.lo h.bf.hi)) (Exec.bool_of_bool _ _ _) ?_
    by_cases h0 : 0 ≤ w
    · rw [decide_eq_true h0]
      apply wp_seq
      obtain ⟨o, ho⟩ := h.at_.fd_
      refine wp_calls (C.A.lseek fd i o) (C.no (by decide)) (argsC (eval_tmp (h.at_.tmp (idOf 136, .Vint (ir fd)) (by simp [base]))) rfl (argsC (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]) rfl (args1 (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]) rfl))) ⟨rfl, ho⟩ ?_
      rintro t v m1 ⟨s, hf, hv⟩
      have h1 : Un O a m₀ m₁ V fd i (some b) y z j w le m1 := h.keep C (s.qt) s.er hf (hv.elim (fun q => ⟨_, q.2.2⟩) fun q => ⟨_, q.2.2⟩)
      rcases hv with ⟨rfl, a1, o1⟩ | ⟨rfl, a1, o1⟩
      · refine wp_is0 (b := true) (temps_gss _ _ _) (fun _ => rfl) ⟨rfl, true, temps_gss _ _ _, fun _ => ⟨h0, o1⟩, (h1.set _ _ (by simp [base]; decide)).set _ _ (by simp [base]; decide), ?_⟩
        simp only [O.app, O.nil, a1, List.append_nil]; exact .nil
      · refine wp_is0 (b := false) (temps_gss _ _ _) (fun _ => rfl) ⟨rfl, false, temps_gss _ _ _, (by rintro ⟨⟩), (h1.set _ _ (by simp [base]; decide)).set _ _ (by simp [base]; decide), ?_⟩
        simp only [O.app, O.nil, a1, List.append_nil]; exact .one .noback
    · rw [decide_eq_false h0]
      refine wp_set (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]) ⟨rfl, false, temps_gss _ _ _, (by rintro ⟨⟩), h.set _ _ (by simp [base]; decide), ?_⟩
      show Path _ _ (O.acts E0) _; rw [O.nil]; exact .nil
  rintro t1 le m ⟨g, hg, hg', h, P1⟩
  -- copy_fd
  refine wp_run (P := fun t le m => ∃ g', PTree.get (idOf 244) le = some (Val.of_bool g') ∧ Un O a m₀ m₁ V fd i (some b) y z j w le m ∧
    Path a.Go (orStuck i y b (.back i y b 0 []) g) (O.acts t) (orStuck i y b (.level i y b) g')) ?_ ?_
  · refine wp_and hg (fun e => ⟨rfl, false, temps_gss _ _ _, h.set _ _ (by simp [base]; decide), by subst e; rw [O.nil]; exact .nil⟩) fun e => ?_
    subst e
    obtain ⟨h0, o0⟩ := hg' rfl
    obtain ⟨fb, rfl, ⟨ob, hob⟩, hb0, hbf⟩ := h.bf.op h0
    refine ⟨_, _, hcf fb j ob fd i 0, C.no (by decide), argsC (eval_tmp h.t88) rfl (args1 (eval_tmp (h.at_.tmp (idOf 136, .Vint (ir fd)) (by simp [base]))) rfl), ⟨rfl, hbf, hob, o0, h.at_.I.valid C.F C.F.sig, h.at_.I.valid C.F C.F.verr⟩, ?_⟩
    rintro t v m1 ⟨s, er, hf, ho, q, l, hc, hv⟩
    have h1 := h.keep C (m' := m1) ((Thru.only' s).mono fun _ _ h => h.elim .inl fun h => .inr (.inl h)) er hf ho
    subst hj
    rcases hv with ⟨rfl, a1⟩ | ⟨rfl, a1⟩
    · refine ⟨true, zr_good rfl, rfl, true, temps_gss _ _ _, (h1.set _ _ (by simp [base]; decide)).set _ _ (by simp [base]; decide), ?_⟩
      rw [a1]; exact (Cpy.back hc).append (.one .level)
    · refine ⟨false, zr_bad rfl, rfl, false, temps_gss _ _ _, (h1.set _ _ (by simp [base]; decide)).set _ _ (by simp [base]; decide), ?_⟩
      rcases a1 with a1 | ⟨r, p, l', hr, hp, hw, a1⟩
      · rw [a1]; exact (Cpy.back hc).append (.one .noback)
      · rw [a1, List.append_assoc]; exact (Cpy.back hc).append (.step (.reread hr) ((Wrs.back hw (Nat.zero_add _) hp).append (.one .noback)))
  rintro t2 le m ⟨g, hg, h, P2⟩
  -- ftruncate
  refine wp_run (P := fun t le m => ∃ g', PTree.get (idOf 246) le = some (Val.of_bool g') ∧ Un O a m₀ m₁ V fd i (some b) y z j w le m ∧
    Path a.Go (orStuck i y b (.level i y b) g) (O.acts t) (orStuck i y b (.short i y b) g')) ?_ ?_
  · refine wp_and hg (fun e => ⟨rfl, false, temps_gss _ _ _, h.set _ _ (by simp [base]; decide), by subst e; rw [O.nil]; exact .nil⟩) fun e => ?_
    subst e
    obtain ⟨o, ho⟩ := h.at_.fd_
    have ez : Exec.evalExpr ge e le m (.Efield (.Evar (idOf 152) tFid) (idOf 5) tulong) = some (.Vlong (lr y.size)) :=
      (eval_fld (o := 0) (c := .Mint64) C.L.size rfl (eval_struct (C.F.lcl.get (idOf 152, tFid) (by decide))) rfl (by omega)).trans (by rw [Nat.zero_add]; exact h.bk.bef.2.2.2.1)
    refine ⟨_, _, C.A.ftruncate fd i o y.size, C.no (by decide), argsC (eval_tmp (h.at_.tmp (idOf 136, .Vint (ir fd)) (by simp [base]))) rfl (args1 (eval_cast ez rfl) rfl), ⟨rfl, hsz, ho⟩, ?_⟩
    rintro t v m1 ⟨s, hf, hv⟩
    have h1 := h.keep C s.qt s.er (fun g _ => by rw [hf]) (by rw [hf]; exact ⟨o, ho⟩)
    rcases hv with ⟨hv, a1⟩ | ⟨hv, a1⟩
    · refine ⟨true, zr_good hv, rfl, true, temps_gss _ _ _, (h1.set _ _ (by simp [base]; decide)).set _ _ (by simp [base]; decide), ?_⟩
      rw [a1]; exact .one .short
    · refine ⟨false, zr_bad hv, rfl, false, temps_gss _ _ _, (h1.set _ _ (by simp [base]; decide)).set _ _ (by simp [base]; decide), ?_⟩
      rw [a1]; exact .one .nolevel
  rintro t3 le m ⟨g, hg, h, P3⟩
  -- fsync
  refine wp_run (P := fun t le m => ∃ g', PTree.get (idOf 248) le = some (Val.of_bool g') ∧ Un O a m₀ m₁ V fd i (some b) y z j w le m ∧
    Path a.Go (orStuck i y b (.short i y b) g) (O.acts t) (orStuck i y b (.mended i y b) g')) ?_ ?_
  · refine wp_and hg (fun e => ⟨rfl, false, temps_gss _ _ _, h.set _ _ (by simp [base]; decide), by subst e; rw [O.nil]; exact .nil⟩) fun e => ?_
    subst e
    obtain ⟨o, ho⟩ := h.at_.fd_
    refine ⟨_, _, C.A.fsync fd i o, C.no (by decide), args1 (eval_tmp (h.at_.tmp (idOf 136, .Vint (ir fd)) (by simp [base]))) rfl, ⟨rfl, ho⟩, ?_⟩
    rintro t v m1 ⟨s, hf, hv⟩
    have h1 := h.keep C s.qt s.er (fun g _ => by rw [hf]) (by rw [hf]; exact ⟨o, ho⟩)
    rcases hv with ⟨hv, a1⟩ | ⟨hv, a1⟩
    · refine ⟨true, zr_good hv, rfl, true, temps_gss _ _ _, (h1.set _ _ (by simp [base]; decide)).set _ _ (by simp [base]; decide), ?_⟩
      rw [a1]; exact .one .mended
    · refine ⟨false, zr_bad hv, rfl, false, temps_gss _ _ _, (h1.set _ _ (by simp [base]; decide)).set _ _ (by simp [base]; decide), ?_⟩
      rw [a1]; exact .one .noshort
  rintro t4 le m ⟨g, hg, h, P4⟩
  -- the copy goes, or its name is told
  have fin : ∀ {t m p}, Un O a m₀ m₁ V fd i (some b) y z j w le m → Path a.Go (orStuck i y b (.mended i y b) g) (O.acts t) p → (p = .same i ∨ p = .stuck i y b ∧ Str m a.kb (b.b.take (a.ksz - 1))) →
      Wp xi ge fl.fn.save_in_place tailS { normal := fun _ _ _ _ => False, ret := fun t' => Res O a m₀ (orStuck i y b (.back i y b 0 []) (decide (0 ≤ w))) (t1 ++ t2 ++ t3 ++ t4 ++ t ++ t') } e le m := by
    intro t m p h P5 hp
    refine wp_after (wp_tail C h.at_ h.t146 h.t88 h.bf.lo h.bf.hi (fun h0 => ?_) (p := p) ?_) fun t v m' r => .pre ((((P1.and P2).and P3).and P4).and P5) r
    · obtain ⟨fb, h1, ⟨o, h2⟩, h3, h4⟩ := h.bf.op h0; exact ⟨fb, _, h1, h2, h3, h4⟩
    · rcases hp with rfl | ⟨rfl, hs⟩
      · exact .inr (.inr (.inl ⟨_, rfl⟩))
      · exact .inr (.inr (.inr ⟨_, _, _, rfl, hs⟩))
  refine wp_if (eval_tmp hg) (Exec.bool_of_bool _ _ _) ?_
  cases g with
  | true =>
    refine wp_rmBak C (h.bk.str _ rfl) fun t v m1 s hf hv => ?_
    exact fin (h.keep C s.qt s.er (fun g _ => by rw [hf]) (by rw [hf]; exact h.at_.fd_)) (p := .same i) (by
      rcases hv with ⟨-, a1⟩ | ⟨-, a1⟩ <;> rw [a1]
      · exact .one .same
      · exact .one .nosame) (.inl rfl)
  | false =>
    apply wp_seq; apply wp_skip
    refine wp_if (b := true) (eval_tmp h.bk.t144) (Exec.bool_of_bool _ _ _) ?_
    have hv := vb
    have hkv : Mem.valid_block m₀ a.kb := valid_room C.P.rk C.P.k0
    refine wp_calls (C.A.copy a.kb _ a.ksz b.b) (C.no (by decide)) (argsC (eval_tmp (h.at_.tmp (idOf 149, .Vptr a.kb (ofs 0)) (by simp [base]))) rfl (argsC (eval_tmp (h.at_.tmp (idOf 150, .Vlong (lr a.ksz)) (by simp [base]))) rfl (args1 (eval_array (C.F.lcl.get _ hv)) rfl)))
      ⟨rfl, h.bk.str _ rfl, (C.P.rk.keep C.F.lcl.ent.only).keep h.at_.I.only, fun q => C.F.lcl.old hkv hv q.symm, C.P.k0, C.P.k1⟩ ?_
    rintro t v m1 ⟨rfl, w1, hs⟩
    have hf : O.open_ m1 = O.open_ m := O.keep' w1 fun _ q => C.P.ks.1 q.1.symm
    refine fin (t := E0) ⟨⟨h.at_.I.wr C.F w1 (.inr fun i hi => .inr (.inr ⟨rfl, hi⟩)) C.P.ks.1 C.P.ks.2.1, h.at_.tmp, by rw [hf]; exact h.at_.fd_, h.at_.seen.keep w1 fun _ _ q => C.P.ks.2.2 q.1.symm⟩,
      ⟨h.bk.t144, fun c hc => (h.bk.str c hc).keep w1 fun _ q => C.F.lcl.old hkv hv q.1, h.bk.bef.keep w1 fun _ _ q => C.F.lcl.old hkv (x := (idOf 152, tFid)) (by decide) q.1, h.bk.ok⟩, h.t146, h.t88,
      ⟨h.bf.lo, h.bf.hi, by rw [hf]; exact h.bf.op⟩⟩ (p := .stuck i y b) (by rw [O.nil]; exact .nil) (.inr ⟨rfl, hs⟩)

/-- With no copy there is nothing to put back. -/
theorem wp_chain0 (h : Un O a m₀ m₁ V fd i none y z j w le m) (hw : w < 0) : Wp xi ge fl.fn.save_in_place (.Ssequence chainU tailS) { normal := fun _ _ _ _ => False, ret := Res O a m₀ (.torn i) } e le m := by
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_seq; apply wp_seq
  apply wp_seq; apply wp_skip
  refine wp_if (b := decide (0 ≤ w)) (eval_bin (eval_tmp h.t88) (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) (ge0 h.bf.lo h.bf.hi)) (Exec.bool_of_bool _ _ _) ?_
  rw [decide_eq_false (by omega)]
  refine wp_set (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]) ?_
  refine wp_and (g := false) (temps_gss _ _ _) (fun _ => ?_) (by rintro ⟨⟩)
  refine wp_and (g := false) (temps_gss _ _ _) (fun _ => ?_) (by rintro ⟨⟩)
  refine wp_and (g := false) (temps_gss _ _ _) (fun _ => ?_) (by rintro ⟨⟩)
  refine wp_if (b := false) (eval_tmp (temps_gss _ _ _)) (Exec.bool_of_bool _ _ _) ?_
  have h1 := (((h.set (idOf 242) (Val.of_bool false) (by simp [base]; decide)).set (idOf 244) (Val.of_bool false) (by simp [base]; decide)).set (idOf 246) (Val.of_bool false) (by simp [base]; decide)).set (idOf 248) (Val.of_bool false) (by simp [base]; decide)
  apply wp_seq; apply wp_skip
  refine wp_if (b := false) (eval_tmp h1.bk.t144) (Exec.bool_of_bool _ _ _) ?_
  exact wp_skip (wp_after (wp_tail C h1.at_ h1.t146 h1.t88 h.bf.lo h.bf.hi (fun _ => by omega) (p := .torn i) (.inr (.inl ⟨_, rfl⟩))) fun t v m' r => r)

/-- After a write, a cut or a sync that failed. -/
theorem wp_undo (hcf : ∀ fa i oa fb j o, Calls xi ge (idOf 146) [tint, tint] tint (copySpec' O fa i oa fb j o)) (h : At O a m₀ m₁ V fd i le m) (hB : Bk V k y le m)
    (hk : k = none → ∃ w : Int, w < 0 ∧ -2 ^ 31 ≤ w ∧ PTree.get (idOf 95) le = some (.Vint (ir w))) :
    Wp xi ge fl.fn.save_in_place undoS { normal := fun _ _ _ _ => False, ret := Res O a m₀ (Disk.Place.fell i y k) } e le m := by
  apply wp_seq
  refine wp_errG (C.no (by decide)) h.I.er fun z => ?_
  have h1 := (h.set (idOf 240) (.Vptr O.err (ofs 0)) (by simp [base]; decide)).set (idOf 156) (.Vint z) (by simp [base]; decide)
  have hB1 := (hB.set (idOf 240) (.Vptr O.err (ofs 0)) (by decide)).set (idOf 156) (.Vint z) (by decide)
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_if (b := k.isSome) (eval_tmp hB1.t144) (Exec.bool_of_bool _ _ _) ?_
  cases k with
  | none =>
    obtain ⟨w, w0, w1, hw⟩ := hk rfl
    refine wp_skip (wp_after (wp_chain0 C (j := 0) (w := w) ⟨h1, hB1, temps_gss _ _ _, ?_, w1, by omega, fun _ => by omega⟩ w0) fun t v m' r => r)
    exact ((temps_gso _ _ (by decide)).trans (temps_gso _ _ (by decide))).trans hw
  | some b =>
    apply wp_seq
    refine wp_callsV (C.A.open_ (V (idOf 151)) b.b 524288 (.inl rfl)) (C.no (by decide)) (argsC (eval_array (C.F.lcl.get _ vb)) rfl (args1 (v := .Vint (ir 524288)) (by simp only [Exec.evalExpr]; rfl) rfl)) ⟨rfl, hB1.str _ rfl⟩ ?_
    rintro t v m1 ⟨s, hv⟩
    -- both ways
    have go : ∀ (j : Nat) (w : Int), v = .Vint (ir w) → Bf O m₀ fd j w m1 → (∀ g, O.open_ m₀ g ≠ none ∨ g = fd → O.open_ m1 g = O.open_ m g) →
        Path a.Go (.undo i y b) (O.acts t) (orStuck i y { b with j := j } (.back i y { b with j := j } 0 []) (decide (0 ≤ w))) →
        ∀ le', le' = PTree.set (idOf 95) v (PTree.set (idOf 241) v (PTree.set (idOf 156) (.Vint z) (PTree.set (idOf 240) (.Vptr O.err (ofs 0)) le))) →
        Wp xi ge fl.fn.save_in_place (.Ssequence chainU tailS) { normal := fun _ _ _ _ => False, ret := fun t' => Res O a m₀ (.undo i y b) (t ++ t') } e le' m1 := by
      rintro j w rfl hb hf P le' rfl
      refine wp_after (wp_chainU C (b := { b with j := j }) (z := z) (y := y) (j := j) (w := w) rfl hcf hB.ok.size ⟨?_, ?_, ?_, temps_gss _ _ _, hb⟩) fun t v m' r => .pre P r
      · exact ((h1.set _ _ (by simp [base]; decide)).set _ _ (by simp [base]; decide)).keep C s.qt s.er (fun g hg => hf g (.inl hg)) (by rw [hf fd (.inr rfl)]; exact h1.fd_)
      · have q := ((hB1.set (idOf 241) (.Vint (ir w)) (by decide)).set (idOf 95) (.Vint (ir w)) (by decide)).keep C s.qt
        exact ⟨q.t144, fun c hc => by cases hc; exact q.str b rfl, q.bef, q.ok⟩
      · exact ((temps_gso _ _ (by decide)).trans (temps_gso _ _ (by decide))).trans (temps_gss _ _ _)
    refine wp_set (v := v) (eval_tmp (temps_gss _ _ _)) ?_
    show Wp xi ge _ _ (Post.after (t ++ E0) _) _ _ _
    rw [append_E0]
    rcases hv with ⟨hv, a1, o1⟩ | ⟨fb, j, hv, n, a1⟩
    · exact go b.j (-1) hv ⟨by decide, by decide, fun h => absurd h (by decide)⟩ (fun g _ => by rw [o1]) (by rw [a1]; exact .one .noundo) _ rfl
    · have hne : fb ≠ fd := fun q => by obtain ⟨o, ho⟩ := h1.fd_; rw [← q, n.free] at ho; cases ho
      have h0 : O.open_ m₀ fb = none := by
        cases q : O.open_ m₀ fb with
        | none => rfl
        | some x => exact absurd ((h1.I.fds fb (by rw [q]; simp)).symm.trans n.free) (by rw [q]; simp)
      refine go j fb hv ⟨by omega, by have := n.lt; omega, fun _ => ⟨fb, rfl, ⟨0, n.is_⟩, h0, hne⟩⟩ (fun g hg => n.rest g ?_) ?_ _ rfl
      · rintro rfl; exact hg.elim (fun q => q h0) hne
      · rw [a1, decide_eq_true (by omega)]; exact .one .undo
end

end Homeros.Reader.Sv
