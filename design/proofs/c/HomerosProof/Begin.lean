import HomerosProof.Fill

/-! # `save_in_place`: up to the first byte written -/

namespace Homeros.Reader.Sv

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv} {Q : Post} {e : env} {le : temp_env} {m m' m₀ m₁ : mem}

/-! ## Leaving early -/

abbrev errJ : statement := .Ssequence (errG 147 225) (.Ssequence (closeS 126) (errP 147 226))
abbrev shut1 : statement := .Ssequence (closeS 126) (retI 1)
abbrev shut3 (x t : Nat) : statement := .Ssequence (closeS 126) (.Ssequence (errP x t) (retI 3))

section
variable {O : Fs xi ge} {T : FText xi ge} {a : Arg} {V : ident → block} {fd i : Nat} (C : Cx O T a e m₀ m₁ V fd)
include C

/-- `close(fd);` on the way out. -/
theorem wp_cl (h : At O a m₀ m₁ V fd i le m) (hq : ∀ t m', O.acts t = [] → In O vars m₀ m₁ V (a.W O) m' → IdAt m' a.ib a.seen → Q.normal t e le m') : Wp xi ge fl.fn.save_in_place (closeS 126) Q e le m := by
  obtain ⟨o, ho⟩ := h.fd_
  refine wp_close C.A (C.no (by decide)) (h.tmp (idOf 126, .Vint (ir fd)) (by simp [base])) ho fun t m2 a2 s2 o2 => ?_
  exact hq t m2 a2 (h.I.sy C.F s2 fun g hg => o2 g fun e => hg (e ▸ C.fresh)) (h.seen.keep s2.only fun _ _ q => q.elim C.P.is_.1 C.P.is_.2)

theorem wp_ep {x t : Nat} {z : Lib.Integers.int} (I : In O vars m₀ m₁ V (a.W O) m) (hS : IdAt m a.ib a.seen) (hz : PTree.get (idOf x) le = some (.Vint z)) (hxt : idOf x ≠ idOf t)
    (hq : ∀ le' m', In O vars m₀ m₁ V (a.W O) m' → IdAt m' a.ib a.seen → Q.normal E0 e le' m') : Wp xi ge fl.fn.save_in_place (errP x t) Q e le m :=
  wp_errP (C.no (by decide)) C.F.ne (I.rerr C.F) hz hxt fun m' s o => hq _ m' (I.sy C.F s fun g _ => by rw [o]) (hS.keep s.only fun _ _ q => q.elim C.P.is_.1 C.P.is_.2)

theorem wp_r3 (I : In O vars m₀ m₁ V (a.W O) m) (hS : IdAt m a.ib a.seen) : Wp xi ge fl.fn.save_in_place (retI 3) { normal := fun _ _ _ _ => False, ret := Res O a m₀ (.stop .err) } e le m :=
  wp_retI rfl (C.fin I fun m' k _ => .inr ⟨k _ _ hS C.vid, .inr ⟨rfl, .inl rfl⟩⟩)

theorem wp_shut1 (h : At O a m₀ m₁ V fd i le m) : Wp xi ge fl.fn.save_in_place shut1 { normal := fun _ _ _ _ => False, ret := Res O a m₀ (.stop .changed) } e le m := by
  apply wp_seq
  refine wp_cl C h fun t m' ha I hS => ?_
  exact wp_after (wp_retI rfl (C.fin I (p := .stop .changed) fun _ k _ => .inr ⟨k _ _ hS C.vid, .inl ⟨rfl, rfl⟩⟩)) fun t' v m' r => .pre (by rw [ha]; exact .nil) r

theorem wp_shut3 {x t : Nat} {z : Lib.Integers.int} (h : At O a m₀ m₁ V fd i le m) (hz : PTree.get (idOf x) le = some (.Vint z)) (hxt : idOf x ≠ idOf t) :
    Wp xi ge fl.fn.save_in_place (shut3 x t) { normal := fun _ _ _ _ => False, ret := Res O a m₀ (.stop .err) } e le m := by
  apply wp_seq
  refine wp_cl C h fun t m' ha I hS => ?_
  apply wp_seq
  refine wp_ep C I hS hz hxt fun le' m' I hS => ?_
  exact wp_after (wp_r3 C I hS) fun t' v m' r => .pre (by rw [ha]; exact .nil) (.pre (t := E0) (by rw [O.nil]; exact .nil) r)

theorem wp_err (hl : ∀ k, find_label (idOf 148) fl.fn.save_in_place.fn_body k = some (errJ, .Kseq (retI 3) k)) (h : At O a m₀ m₁ V fd i le m) :
    Wp xi ge fl.fn.save_in_place (.Sgoto (idOf 148)) { normal := fun _ _ _ _ => False, ret := Res O a m₀ (.stop .err) } e le m := by
  refine wp_goto hl ?_
  apply wp_seq
  refine wp_errG (C.no (by decide)) h.I.er fun z => ?_
  have h1 := (h.set (idOf 225) (.Vptr O.err (ofs 0)) (by simp [base]; decide)).set (idOf 147) (.Vint z) (by simp [base]; decide)
  apply wp_seq
  refine wp_cl C h1 fun t m' ha I hS => ?_
  refine wp_ep C I hS (temps_gss _ _ _) (by decide) fun le' m' I hS => ?_
  exact wp_after (wp_r3 C I hS) fun t' v m' r => .pre (by simp only [O.app, O.nil, ha]; exact .nil) r

/-- The copy is thrown away. -/
theorem wp_scrap {s : statement} {r : Disk.Res} {b : FPath} (h : At O a m₀ m₁ V fd i le m) (hb : Str m (V (idOf 141)) b)
    (hs : ∀ m, At O a m₀ m₁ V fd i le m → Wp xi ge fl.fn.save_in_place s { normal := fun _ _ _ _ => False, ret := Res O a m₀ (.stop r) } e le m) :
    Wp xi ge fl.fn.save_in_place (.Ssequence rmBak s) { normal := fun _ _ _ _ => False, ret := Res O a m₀ (.scrap r b) } e le m := by
  apply wp_seq
  refine wp_rmBak C hb fun t v m1 s1 hf hv => ?_
  refine wp_after (hs m1 (h.keep C s1.qt s1.er (fun g _ => by rw [hf]) (by rw [hf]; exact h.fd_))) fun t v m' r => .pre ?_ r
  rcases hv with ⟨-, a1⟩ | ⟨-, a1⟩ <;> rw [a1]
  · exact .one .scrap
  · exact .one .noscrap
end

/-! ## The copy -/

abbrev sameE (b1 b2 : expr) (r : Nat) : statement := skip1 (.Scall (some (idOf r)) (.Evar (idOf 76) (tfun [tptr tFid, tptr tFid] tint)) [b1, b2])
abbrev notC (x : Nat) : expr := .Ecast (.Eunop .Onotbool (tmp x tint) tint) tbool
/-- `!force && !file_same(b1, b2)` -/
abbrev diffS (b1 b2 : expr) (r Y : Nat) : statement := skip1 (.Sifthenelse (.Eunop .Onotbool (tmp 138 tint) tint) (.Ssequence (sameE b1 b2 r) (.Sset (idOf Y) (notC r))) (.Sset (idOf Y) (ci 0 tint)))
abbrev fidE (x : Nat) : expr := .Eaddrof (.Evar (idOf x) tFid) (tptr tFid)
abbrev statS (r : Nat) : statement := skip1 (.Scall (some (idOf r)) (.Evar (idOf 105) (tfun [tint, tptr tSt] tint)) [tmp 126 tint, stE])
abbrev copyS : statement := .Ssequence (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 197)) (.Evar (idOf 136) (tfun [tint, tint] tint)) [tmp 126 tint, tmp 88 tint]))
  (.Sifthenelse (tmp 197 tint) (.Sset (idOf 198) (ci 1 tint)) (.Ssequence (skip1 (.Scall (some (idOf 199)) (.Evar (idOf 119) (tfun [tint] tint)) [tmp 88 tint])) (.Sset (idOf 198) (.Ecast (tmp 199 tint) tbool)))))
  (.Sifthenelse (tmp 198 tint) (.Sset (idOf 200) (ci 1 tint)) (.Ssequence (skip1 (.Scall (some (idOf 201)) (.Evar (idOf 75) (tfun [tptr tschar] tint)) [bakE])) (.Sset (idOf 200) (.Ecast (tmp 201 tint) tbool)))))
  (.Sifthenelse (tmp 200 tint) (.Ssequence (errG 79 195) (.Ssequence (closeS 88) (.Ssequence rmBak (shut3 79 196)))) .Sskip)
abbrev lookS : statement := .Ssequence (statS 204) (.Sifthenelse (tmp 204 tint) (.Ssequence (errG 145 202) (.Ssequence rmBak (shut3 145 203))) .Sskip)
abbrev againS : statement := .Ssequence (diffS (fidE 143) (fidE 142) 206 205) (.Sifthenelse (tmp 205 tint) (.Ssequence rmBak shut1) .Sskip)
abbrev backS : statement := skip1 (.Sifthenelse (tmp 144 tint) (.Ssequence copyS (.Ssequence (closeS 88) (.Ssequence lookS (.Ssequence (identS (fidE 143)) againS)))) .Sskip)

theorem not_b (b : Bool) : sem_unary_operation .Onotbool (Val.of_bool b) tint m = some (Val.of_bool (!b)) := by cases b <;> rfl
theorem eval_not {x : Nat} {b : Bool} (h : PTree.get (idOf x) le = some (Val.of_bool b)) : Exec.evalExpr ge e le m (.Eunop .Onotbool (tmp x tint) tint) = some (Val.of_bool (!b)) := by
  simp only [Exec.evalExpr, h]; exact not_b b
theorem eval_notC {x : Nat} {b : Bool} (h : PTree.get (idOf x) le = some (Val.of_bool b)) : Exec.evalExpr ge e le m (notC x) = some (Val.of_bool (!b)) := eval_cast (eval_not h) (cast_b _)

section
variable {O : Fs xi ge} {T : FText xi ge} {a : Arg} {V : ident → block} {fd i : Nat} (C : Cx O T a e m₀ m₁ V fd)

theorem id_lit {x y : Fid} (h : some x = some y) : x = y := Option.some.inj h

include C
/-- The question both checks ask. -/
theorem wp_diff {b1 b2 : expr} {r Y : Nat} {p1 p2 : block} {x1 x2 : Option Fid} (h : At O a m₀ m₁ V fd i le m) (h1 : Exec.evalExpr ge e le m b1 = some (.Vptr p1 (ofs 0))) (h2 : Exec.evalExpr ge e le m b2 = some (.Vptr p2 (ofs 0)))
    (t1 : typeof b1 = tptr tFid) (t2 : typeof b2 = tptr tFid) (I1 : IdAt m p1 x1) (I2 : IdAt m p2 x2) (o1 : ∀ z, x1 = some z → FidOk z) (o2 : ∀ z, x2 = some z → FidOk z)
    (hq : ∀ v, Q.normal E0 e (PTree.set (idOf Y) (Val.of_bool (!a.force && !decide (x1 = x2))) (if a.force then le else PTree.set (idOf r) v le)) m) :
    Wp xi ge fl.fn.save_in_place (diffS b1 b2 r Y) Q e le m := by
  apply wp_seq; apply wp_skip
  refine wp_if (b := !a.force) (eval_not (h.tmp (idOf 138, Val.of_bool a.force) (by simp [base]))) (Exec.bool_of_bool _ _ _) ?_
  cases hf : a.force with
  | true =>
    have q := hq .Vundef; rw [hf] at q
    exact wp_set (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]) q
  | false =>
    apply wp_seq
    refine wp_calls (C.A.same p1 p2 x1 x2) (C.no (by decide)) (argsC h1 (by rw [t1]; rfl) (args1 h2 (by rw [t2]; rfl))) ⟨rfl, I1, I2, o1, o2⟩ ?_
    rintro t v m' ⟨rfl, rfl, rfl⟩
    have q := hq (Val.of_bool (decide (x1 = x2))); rw [hf] at q
    exact wp_set (eval_notC (temps_gss _ _ _)) q
end

theorem tr_assoc (a b c : trace) : a ++ b ++ c = a ++ (b ++ c) := List.append_assoc a b c
theorem tr_l (a : trace) : E0 ++ a = a := rfl
/-- Equal but for brackets and `E0`. -/
macro "flat" : tactic => `(tactic| simp only [tr_assoc, tr_l, append_E0])

theorem Res.at {O : Fs xi ge} {a : Arg} {p q T t' v} (r : Res O a m₀ q t' v m') (tt : trace) (hT : T = tt ++ t') (P : Path a.Go p (O.acts tt) q) : Res O a m₀ p T v m' := hT ▸ .pre P r

/-- The state while the copy is made. -/
structure Cp (O : Fs xi ge) (a : Arg) (m₀ m₁ : mem) (V : ident → block) (fd i : Nat) (k : Disk.Place.Bak FPath) (y : Fid) (fb : Nat) (le : temp_env) (m : mem) : Prop where
  rd : Rd O a m₀ m₁ V fd i (some k) y le m
  t88 : PTree.get (idOf 88) le = some (.Vint (ir fb))
  ob : ∃ o, O.open_ m fb = some (k.j, o)
  od : O.open_ m fd = some (i, 0)

section
variable {O : Fs xi ge} {T : FText xi ge} {a : Arg} {V : ident → block} {fd i : Nat} (C : Cx O T a e m₀ m₁ V fd) {k : Disk.Place.Bak FPath} {y : Fid} {fb : Nat}

theorem Rd.re {k' : Disk.Place.Bak FPath} (h : Rd O a m₀ m₁ V fd i (some k) y le m) (e : k'.b = k.b) : Rd O a m₀ m₁ V fd i (some k') y le m :=
  ⟨h.at_, ⟨h.bk.t144, fun c hc => by cases hc; rw [e]; exact h.bk.str k rfl, h.bk.bef, h.bk.ok⟩, by rintro ⟨⟩⟩

theorem Cp.set (h : Cp O a m₀ m₁ V fd i k y fb le m) (x : ident) (v : val) (hx : (idOf 144 :: idOf 88 :: (base a fd).map Prod.fst).contains x = false) : Cp O a m₀ m₁ V fd i k y fb (PTree.set x v le) m := by
  refine ⟨h.rd.set x v hx, (temps_gso _ _ ?_).trans h.t88, h.ob, h.od⟩
  simp only [List.contains_cons, Bool.or_eq_false_iff, beq_eq_false_iff_ne] at hx; exact hx.2.1.symm

include C
theorem Cp.keep (h : Cp O a m₀ m₁ V fd i k y fb le m) (s : Only (Qt O V) m m') (er : Er O.err m → Er O.err m') (hf : O.open_ m' = O.open_ m) : Cp O a m₀ m₁ V fd i k y fb le m' :=
  ⟨h.rd.keep C s er (fun g _ => by rw [hf]) (by rw [hf]; exact ⟨_, h.od⟩), h.t88, by rw [hf]; exact h.ob, by rw [hf]; exact h.od⟩

/-- The file is copied, the copy and its name synced, and the file looked at again. -/
theorem wp_back (N : Fns O T) (h : Cp O a m₀ m₁ V fd i k y fb le m) (hob : O.open_ m fb = some (k.j, 0)) (hne : fb ≠ fd) (hb0 : O.open_ m₀ fb = none) :
    Wp xi ge fl.fn.save_in_place (.Ssequence backS (.Ssequence chainF undoS)) { normal := fun _ _ _ _ => False, ret := Res O a m₀ (.copy i y k.b k.j 0 []) } e le m := by
  have hst : ((idOf 121, tSt) : ident × type) ∈ vars := by decide
  have h142 : ((idOf 142, tFid) : ident × type) ∈ vars := by decide
  have h143 : ((idOf 143, tFid) : ident × type) ∈ vars := by decide
  have eF : ∀ {m le}, At O a m₀ m₁ V fd i le m → Exec.evalExpr ge e le m (tmp 126 tint) = some (.Vint (ir fd)) := fun h => eval_tmp (h.tmp (idOf 126, .Vint (ir fd)) (by simp [base]))
  have Pn : ∀ p, Path a.Go p (O.acts E0) p := fun p => by rw [O.nil]; exact .nil
  have hf0 : ∀ g, O.open_ m₀ g ≠ none → g ≠ fb := fun g hg q => hg (q ▸ hb0)
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_if (b := true) (eval_tmp h.rd.bk.t144) (Exec.bool_of_bool _ _ _) ?_
  apply wp_seq; apply wp_seq
  -- copy_fd, fsync, the directory
  refine wp_run (P := fun t le m => ∃ g, PTree.get (idOf 200) le = some (Val.of_bool g) ∧ Cp O a m₀ m₁ V fd i k y fb le m ∧
    Path a.Go (.copy i y k.b k.j 0 []) (O.acts t) (if g then .scrap .err k.b else .named i y k.b k.j)) ?_ ?_
  · apply wp_seq
    refine wp_run (P := fun t le m => ∃ g, PTree.get (idOf 198) le = some (Val.of_bool g) ∧ Cp O a m₀ m₁ V fd i k y fb le m ∧
      Path a.Go (.copy i y k.b k.j 0 []) (O.acts t) (if g then .scrap .err k.b else .copied i y k.b k.j)) ?_ ?_
    · apply wp_seq
      refine wp_calls (N.copy fd i 0 fb k.j 0) (C.no (by decide)) (argsC (eF h.rd.at_) rfl (args1 (eval_tmp h.t88) rfl)) ⟨rfl, hne.symm, h.od, hob, h.rd.at_.I.valid C.F C.F.sig, h.rd.at_.I.valid C.F C.F.verr⟩ ?_
      rintro t v m1 ⟨s, er, hf, ho, q, l, hc, hv⟩
      have sq : Only (Qt O V) m m1 := (Thru.only' s).mono fun _ _ h => h.elim .inl fun h => .inr (.inl h)
      have od : O.open_ m1 fd = some (i, 0) := (hf fd hne.symm).trans h.od
      have h1 : Cp O a m₀ m₁ V fd i k y fb le m1 := ⟨⟨h.rd.at_.keep C sq er (fun g hg => hf g (hf0 g hg)) ⟨_, od⟩, h.rd.bk.keep C sq, by rintro ⟨⟩⟩, h.t88, ho, od⟩
      have P1 := Cpy.copy (path := a.path) (new := a.new) (seen := a.seen) (force := a.force = true) (y := y) (b := k.b) hc
      have h2 := h1.set (idOf 197) v (by simp [base]; decide)
      rcases hv with ⟨rfl, a1⟩ | ⟨rfl, a1⟩
      · refine wp_if (b := false) (eval_tmp (temps_gss _ _ _)) rfl ?_
        apply wp_seq
        obtain ⟨o, ho⟩ := ho
        refine wp_calls (C.A.fsync fb k.j o) (C.no (by decide)) (args1 (eval_tmp h2.t88) rfl) ⟨rfl, ho⟩ ?_
        rintro t2 v m2 ⟨s2, hf2, hv2⟩
        have h3 := h2.keep C s2.qt s2.er hf2
        rcases hv2 with ⟨rfl, a2⟩ | ⟨rfl, a2⟩
        · refine wp_set (v := Val.of_bool false) (eval_cast (eval_tmp (temps_gss _ _ _)) rfl) ⟨rfl, false, temps_gss _ _ _, (h3.set _ _ (by simp [base]; decide)).set _ _ (by simp [base]; decide), ?_⟩
          simp only [O.app, O.nil, List.append_nil, a1, a2]; exact (P1.append (.one .ended)).append (.one .copied)
        · refine wp_set (v := Val.of_bool true) (eval_cast (eval_tmp (temps_gss _ _ _)) rfl) ⟨rfl, true, temps_gss _ _ _, (h3.set _ _ (by simp [base]; decide)).set _ _ (by simp [base]; decide), ?_⟩
          simp only [O.app, O.nil, List.append_nil, a1, a2]; exact (P1.append (.one .ended)).append (.one .nosync)
      · refine wp_if (b := true) (eval_tmp (temps_gss _ _ _)) rfl ?_
        refine wp_set (v := .Vint (ir 1)) (by simp only [Exec.evalExpr]) ⟨rfl, true, temps_gss _ _ _, h2.set _ _ (by simp [base]; decide), ?_⟩
        rw [append_E0]
        rcases a1 with a1 | ⟨r, p, l', hr, hp, hw, a1⟩
        · rw [a1]; exact P1.append (.one .nocopy)
        · rw [a1, List.append_assoc]; exact P1.append (.step (.read hr) ((Wrs.copy hw (Nat.zero_add _) hp).append (.one .nocopy)))
    rintro t1 le m ⟨g, hg, h, P1⟩
    refine wp_if (eval_tmp hg) (Exec.bool_of_bool _ _ _) ?_
    cases g with
    | true =>
      refine wp_set (v := .Vint (ir 1)) (by simp only [Exec.evalExpr]) ⟨rfl, true, temps_gss _ _ _, h.set _ _ (by simp [base]; decide), ?_⟩
      rw [append_E0]; exact P1
    | false =>
      apply wp_seq
      refine wp_calls (C.A.syncdir (V (idOf 141)) k.b) (C.no (by decide)) (args1 (eval_array (C.F.lcl.get _ vb)) rfl) ⟨rfl, h.rd.bk.str _ rfl⟩ ?_
      rintro t2 v m2 ⟨s2, hf2, hv2⟩
      have h3 := h.keep C s2.qt s2.er hf2
      rcases hv2 with ⟨rfl, a2⟩ | ⟨rfl, a2⟩
      · refine wp_set (v := Val.of_bool false) (eval_cast (eval_tmp (temps_gss _ _ _)) rfl) ⟨rfl, false, temps_gss _ _ _, (h3.set _ _ (by simp [base]; decide)).set _ _ (by simp [base]; decide), ?_⟩
        simp only [O.app, O.nil, List.append_nil, a2]; exact P1.append (.one .named)
      · refine wp_set (v := Val.of_bool true) (eval_cast (eval_tmp (temps_gss _ _ _)) rfl) ⟨rfl, true, temps_gss _ _ _, (h3.set _ _ (by simp [base]; decide)).set _ _ (by simp [base]; decide), ?_⟩
        simp only [O.app, O.nil, List.append_nil, a2]; exact P1.append (.one .noname)
  rintro t1 le m ⟨g, hg, h, P1⟩
  -- the copy is closed
  have cl : ∀ {Q : Post} {le m}, Cp O a m₀ m₁ V fd i k y fb le m → (∀ t m', O.acts t = [] → Rd O a m₀ m₁ V fd i (some k) y le m' → O.open_ m' fd = some (i, 0) → Q.normal t e le m') → Wp xi ge fl.fn.save_in_place (closeS 88) Q e le m := by
    intro Q le m h hq
    obtain ⟨o, ho⟩ := h.ob
    refine wp_close C.A (C.no (by decide)) h.t88 ho fun t2 m2 a2 s2 o2 => hq t2 m2 a2 ⟨h.rd.at_.keep C s2.qt s2.er (fun g hg => o2 g (hf0 g hg)) ?_, h.rd.bk.keep C s2.qt, by rintro ⟨⟩⟩ ((o2 fd hne.symm).trans h.od)
    rw [o2 fd hne.symm]; exact ⟨_, h.od⟩
  refine wp_if (eval_tmp hg) (Exec.bool_of_bool _ _ _) ?_
  cases g with
  | true =>
    apply wp_seq
    refine wp_errG (C.no (by decide)) h.rd.at_.I.er fun z => ?_
    have h1 := (h.set (idOf 195) (.Vptr O.err (ofs 0)) (by simp [base]; decide)).set (idOf 79) (.Vint z) (by simp [base]; decide)
    apply wp_seq
    refine cl h1 fun t2 m2 a2 r2 _ => ?_
    refine wp_after (wp_scrap C (b := k.b) (r := .err) r2.at_ (r2.bk.str _ rfl) fun m r => wp_shut3 C r (temps_gss _ _ _) (by decide)) fun t v m' r => ?_
    exact .pre (Pn _) (.pre P1 (.pre (Pn _) (.pre (by rw [a2]; exact .nil) r)))
  | false =>
  apply wp_skip
  apply wp_seq
  refine cl h fun t2 m a2 r2 od => ?_
  have P2 : ∀ p, Path a.Go p (O.acts t2) p := fun p => by rw [a2]; exact .nil
  -- the second look
  apply wp_seq; apply wp_seq
  refine wp_calls (C.A.fstat fd i 0 (V (idOf 121))) (C.no (by decide)) (argsC (eF r2.at_) rfl (args1 (eval_addr' (C.F.lcl.get _ hst)) rfl))
    ⟨rfl, od, r2.at_.I.room C.F hst (congrArg intOfZ C.L.stsize), (C.F.var hst).1, (C.F.var hst).2⟩ ?_
  rintro t4 v m4 ⟨s4, hf4, hv4⟩
  have r4 := (r2.keep C (s4.qt (.inl rfl)) s4.er (fun g _ => by rw [hf4]) (by rw [hf4]; exact ⟨_, od⟩)).set (idOf 204) v (by simp [base]; decide)
  have od4 : O.open_ m4 fd = some (i, 0) := by rw [hf4]; exact od
  rcases hv4 with ⟨rfl, a4⟩ | ⟨x, rfl, a4, hS⟩
  · refine wp_if (b := true) (eval_tmp (temps_gss _ _ _)) rfl ?_
    apply wp_seq
    refine wp_errG (C.no (by decide)) r4.at_.I.er fun z => ?_
    have r5 := (r4.set (idOf 202) (.Vptr O.err (ofs 0)) (by simp [base]; decide)).set (idOf 145) (.Vint z) (by simp [base]; decide)
    refine wp_after (wp_scrap C (b := k.b) (r := .err) r5.at_ (r5.bk.str _ rfl) fun m r => wp_shut3 C r (temps_gss _ _ _) (by decide)) fun t v m' r => ?_
    have P4 : Path a.Go (.named i y k.b k.j) (O.acts t4) (.scrap .err k.b) := by rw [a4]; exact .check .nocheck .nil
    exact r.at (t1 ++ (t2 ++ t4)) (by flat) (P1.and ((P2 _).and P4))
  refine wp_if (b := false) (eval_tmp (temps_gss _ _ _)) rfl (wp_skip ?_)
  -- its identity
  apply wp_seq
  refine wp_calls (N.ident (V (idOf 121)) (V (idOf 143)) x) (C.no (by decide)) (argsC (eval_addr' (C.F.lcl.get _ hst)) rfl (args1 (eval_addr' (C.F.lcl.get _ h143)) rfl))
    ⟨rfl, hS, r4.at_.I.room C.F h143 (congrArg intOfZ C.L.fsize), fun q => absurd (C.F.lcl.inj _ hst _ h143 q) (by decide)⟩ ?_
  rintro t5 v m5 ⟨rfl, w5, hI5⟩
  have hf5 : O.open_ m5 = O.open_ m4 := O.keep' w5 fun _ q => (C.F.var h143).1 q.1.symm
  have od5 : O.open_ m5 fd = some (i, 0) := by rw [hf5]; exact od4
  have r5 := r4.keep C (w5.mono fun _ _ q => .inr (.inr (.inr (.inr q.1)))) (fun h => h.keep w5 fun _ q => (C.F.var h143).2 q.1.symm) (fun g _ => by rw [hf5]) ⟨_, od5⟩
  apply wp_seq
  refine wp_diff C r5.at_ (eval_addr' (C.F.lcl.get _ h143)) (eval_addr' (C.F.lcl.get _ h142)) rfl rfl hI5 r5.bk.bef (fun z q => id_lit q ▸ hS.ok) (fun z q => id_lit q ▸ r5.bk.ok) fun v => ?_
  have r6 : Rd O a m₀ m₁ V fd i (some k) y (PTree.set (idOf 205) (Val.of_bool (!a.force && !decide (some x = some y))) (if a.force then PTree.set (idOf 204) (.Vint (ir 0)) le else PTree.set (idOf 206) v (PTree.set (idOf 204) (.Vint (ir 0)) le))) m5 := by
    cases a.force
    · exact (r5.set _ _ (by simp [base]; decide)).set _ _ (by simp [base]; decide)
    · exact r5.set _ _ (by simp [base]; decide)
  refine wp_if (eval_tmp (temps_gss _ _ _)) (Exec.bool_of_bool _ _ _) ?_
  have go : ∀ g, Path a.Go (.named i y k.b k.j) (O.acts t4) (.fill i y (some ⟨k.b, k.j, g⟩) 0) → Path a.Go (.copy i y k.b k.j 0 []) (O.acts (t1 ++ (t2 ++ t4))) (.fill i y (some ⟨k.b, k.j, g⟩) 0) := fun g P4 => P1.and ((P2 _).and P4)
  by_cases hxy : x = y
  · subst hxy
    rw [show (!a.force && !decide (some x = some x)) = false by simp] at r6 ⊢
    exact wp_skip (wp_after (wp_fill C N (r6.re (k' := ⟨k.b, k.j, true⟩) rfl) od5) fun t v m' r => r.at (t1 ++ (t2 ++ t4)) (by flat)
      (go true (by rw [a4]; exact .check .check .nil)))
  · cases hfo : a.force with
    | true =>
      rw [hfo] at r6
      exact wp_skip (wp_after (wp_fill C N (r6.re (k' := ⟨k.b, k.j, false⟩) rfl) od5) fun t v m' r => r.at (t1 ++ (t2 ++ t4)) (by flat)
        (go false (by rw [a4]; exact .check (.mixed hxy hfo) .nil)))
    | false =>
      rw [hfo] at r6
      rw [show (!false && !decide (some x = some y)) = true by simp [hxy]] at r6 ⊢
      refine wp_after (wp_scrap C (b := k.b) (r := .changed) r6.at_ (r6.bk.str _ rfl) fun m r => wp_shut1 C r) fun t v m' r => r.at (t1 ++ (t2 ++ t4)) (by flat)
        (P1.and ((P2 _).and ?_))
      rw [a4]; exact .check (.changed hxy (by rw [hfo]; decide)) .nil
end

end Homeros.Reader.Sv
