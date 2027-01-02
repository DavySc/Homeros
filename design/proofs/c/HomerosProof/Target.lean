import HomerosProof.SaveS
import HomerosProof.EditOk

/-! # `target`: the name of the file that a path leads to, links followed -/

namespace Homeros.Reader.Sv

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv} {f : function} {Q : Post} {e : env} {le : temp_env} {m m' m₀ m₁ : mem}

/-- What it asks of the C library and of the system. -/
structure AskT (O : Fs xi ge) : Prop where
  /-- The whole name, or nothing said of what is at `rb`. -/
  realpath : ∀ (pb rb : block) (p : FPath), Calls xi ge (idOf 111) [tptr tschar, tptr tschar] (tptr tschar)
    { pre := fun args m => args = [.Vptr pb (ofs 0), .Vptr rb (ofs 0)] ∧ Str m pb p ∧ Room m rb 0 4096 ∧ rb ≠ pb ∧ rb ≠ O.sig ∧ rb ≠ O.err
      post := fun _ m t v m' => Sy' O rb 4096 m m' ∧ O.open_ m' = O.open_ m ∧ O.acts t = [] ∧ ((v = .Vptr rb (ofs 0) ∧ ∃ r, Str m' rb r) ∨ v = .Vlong (lr (0 : Nat))) }
  strlen : ∀ (pb : block) (p : FPath), Calls xi ge (idOf 68) [tptr tschar] tulong
    { pre := fun args m => args = [.Vptr pb (ofs 0)] ∧ Str m pb p
      post := fun _ m t v m' => t = E0 ∧ m' = m ∧ v = .Vlong (lr p.length) ∧ p.length < 2 ^ 63 }
  strcpy : ∀ (rb pb : block) (p : FPath), Calls xi ge (idOf 66) [tptr tschar, tptr tschar] (tptr tschar)
    { pre := fun args m => args = [.Vptr rb (ofs 0), .Vptr pb (ofs 0)] ∧ Str m pb p ∧ Room m rb 0 (p.length + 1) ∧ rb ≠ pb
      post := fun _ m t _ m' => t = E0 ∧ Wrote rb 0 (p.length + 1) m m' ∧ Str m' rb p }
  /-- What the link says, without a 0: a link is not empty. -/
  readlink : ∀ (rb lb : block) (p : FPath), Calls xi ge (idOf 128) [tptr tschar, tptr tschar, tulong] tlong
    { pre := fun args m => args = [.Vptr rb (ofs 0), .Vptr lb (ofs 0), .Vlong (lr (4096 : Nat))] ∧ Str m rb p ∧ Room m lb 0 4096 ∧ lb ≠ rb ∧ lb ≠ O.sig ∧ lb ≠ O.err
      post := fun _ m t v m' => Sy' O lb 4096 m m' ∧ O.open_ m' = O.open_ m ∧ O.acts t = [] ∧
        (v = .Vlong (lr (-1)) ∨ ∃ s : FPath, v = .Vlong (lr (s.length : Nat)) ∧ 0 < s.length ∧ s.length ≤ 4096 ∧ Held m' lb 0 s ∧ 0 ∉ s) }
  strrchr : ∀ (rb : block) (p : FPath), Calls xi ge (idOf 67) [tptr tschar, tint] (tptr tschar)
    { pre := fun args m => args = [.Vptr rb (ofs 0), .Vint (ir 47)] ∧ Str m rb p
      post := fun _ m t v m' => t = E0 ∧ m' = m ∧ (v = .Vlong (lr (0 : Nat)) ∨ ∃ k, k < p.length ∧ v = .Vptr rb (ofs k)) }
  memcpy : ∀ (db : block) (d : Nat) (sb : block) (s : FPath), Calls xi ge (idOf 63) [tptr .Tvoid, tptr .Tvoid, tulong] (tptr .Tvoid) (copySpec db d sb 0 s)

/-! ## The body -/

abbrev realT : expr := tmp 147 (tptr tschar)
abbrev linkA : expr := .Evar (idOf 160) (.Tarray tschar (zOfInt 4096) at0)
abbrev kU : expr := .Ecast (tmp 99 tlong) tulong
abbrev dkE : expr := .Ebinop .Oadd (tmp 163 tulong) kU tulong
/-- `k < 0`: no link (any more), or no name to follow. -/
abbrev noLink : statement := skip1 (.Sifthenelse (.Ebinop .Olt (tmp 99 tlong) (ci 0 tint) tint)
  (.Ssequence (.Ssequence (.Ssequence (eno 220) (.Sifthenelse (.Ebinop .Oeq (enoE 220) (ci 22 tint) tint) (.Sset (idOf 221) (ci 1 tint))
      (.Ssequence (eno 222) (.Sset (idOf 221) (.Ecast (.Ebinop .Oeq (enoE 222) (ci 2 tint) tint) tbool)))))
    (.Sifthenelse (tmp 221 tint) (skip1 (.Sset (idOf 223) (.Ecast (ci 0 tint) tint))) (skip1 (.Sset (idOf 223) (.Ecast neg1 tint)))))
    (.Sreturn (some (tmp 223 tint)))) .Sskip)
/-- `d`: how much of the old name the new one keeps. -/
abbrev keepD : statement := .Ssequence (.Ssequence (skip1 (.Sifthenelse (.Ebinop .Oeq (atc linkA (ci 0 tint)) (ci 47 tint) tint) (.Sset (idOf 225) (ci 1 tint))
      (skip1 (.Sset (idOf 225) (.Ecast (.Eunop .Onotbool (tmp 162 (tptr tschar)) tint) tbool)))))
    (.Sifthenelse (tmp 225 tint) (skip1 (.Sset (idOf 226) (.Ecast (ci 0 tint) tulong)))
      (skip1 (.Sset (idOf 226) (.Ecast (.Ecast (.Ebinop .Osub (.Ebinop .Oadd (tmp 162 (tptr tschar)) (ci 1 tint) (tptr tschar)) realT tlong) tulong) tulong)))))
  (.Sset (idOf 163) (tmp 226 tulong))
abbrev fits : statement := skip1 (.Sifthenelse (.Ebinop .Oge dkE (ci 4096 tint) tint)
  (.Ssequence (.Ssequence (eno 227) (.Sassign (enoE 227) (ci 36 tint))) (skip1 (.Sreturn (some neg1)))) .Sskip)
abbrev hopS : statement := .Ssequence (skip1 (.Sifthenelse (.Ebinop .Olt (tmp 161 tint) (ci 40 tint) tint) .Sskip .Sbreak))
  (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 219)) (.Evar (idOf 128) (tfun [tptr tschar, tptr tschar, tulong] tlong)) [realT, linkA, .Esizeof (.Tarray tschar (zOfInt 4096) at0) tulong]))
      (.Sset (idOf 99) (tmp 219 tlong)))
  (.Ssequence noLink
  (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 224)) (.Evar (idOf 67) (tfun [tptr tschar, tint] (tptr tschar))) [realT, ci 47 tint])) (.Sset (idOf 162) (tmp 224 (tptr tschar))))
  (.Ssequence keepD
  (.Ssequence fits
  (.Ssequence (skip1 (.Scall none (.Evar (idOf 63) (tfun [tptr .Tvoid, tptr .Tvoid, tulong] (tptr .Tvoid))) [.Ebinop .Oadd realT (tmp 163 tulong) (tptr tschar), linkA, kU]))
    (skip1 (.Sassign (atc realT dkE) (ci 0 tint)))))))))
kernel_rfl target_body : fl.body.target = .Ssequence
  (.Ssequence (skip1 (.Scall (some (idOf 215)) (.Evar (idOf 111) (tfun [tptr tschar, tptr tschar] (tptr tschar))) [tmp 134 (tptr tschar), realT]))
    (.Sifthenelse (tmp 215 (tptr tschar)) (retI 0) .Sskip))
  (.Ssequence (.Ssequence (.Ssequence (eno 216) (.Sifthenelse (.Ebinop .One (enoE 216) (ci 2 tint) tint) (.Sset (idOf 217) (ci 1 tint))
      (.Ssequence (skip1 (.Scall (some (idOf 218)) (.Evar (idOf 68) (tfun [tptr tschar] tulong)) [tmp 134 (tptr tschar)]))
        (.Sset (idOf 217) (.Ecast (.Ebinop .Oge (tmp 218 tulong) (ci 4096 tint) tint) tbool)))))
    (.Sifthenelse (tmp 217 tint) (skip1 (.Sreturn (some neg1))) .Sskip))
  (.Ssequence (skip1 (.Scall none (.Evar (idOf 66) (tfun [tptr tschar, tptr tschar] (tptr tschar))) [realT, tmp 134 (tptr tschar)]))
  (.Ssequence (.Ssequence (skip1 (.Sset (idOf 161) (ci 0 tint))) (.Sloop hopS (skip1 (.Sset (idOf 161) (.Ebinop .Oadd (tmp 161 tint) (ci 1 tint) tint)))))
  (.Ssequence (.Ssequence (eno 228) (.Sassign (enoE 228) (ci 40 tint))) (skip1 (.Sreturn (some neg1)))))))

/-! ## Its small steps -/

theorem ge4096 {a : Nat} (ha : a < 2 ^ 64) : sem_binary_operation ge.genv_cenv .Oge (.Vlong (lr a)) tulong (.Vint (ir 4096)) tint m = some (Val.of_bool (decide (4096 ≤ a))) := by
  refine (rfl : _ = some (Val.of_bool (!Lib.Integers.Int64.ltu (lr a) (lr (4096 : Nat))))).trans ?_
  rw [lr_ltu ha (by decide)]; congr 2
  by_cases h : a < 4096 <;> simp [h] <;> omega

theorem Str.weak {b : block} {s : FPath} (h : Str m b s) {k : Nat} (hk : k ≤ s.length) (hs : k < 2 ^ 64) : Mem.weak_valid_pointer m b (Ptrofs.unsigned (ofs k)) = true := by
  rw [unsigned_ofs hs]
  have := (Mem.loadbytes_range_perm _ _ _ _ _ h.1) (zOfInt k) ⟨by show intOfZ _ ≤ intOfZ _; simp only [intOfZ_zOfInt]; omega, by show intOfZ _ < intOfZ (ZArith.BinInt.Z.add _ _); simp only [intOfZ_add, intOfZ_zOfInt, List.length_append, List.length_singleton]; omega⟩
  exact Mem.valid_pointer_implies _ _ _ ((Mem.valid_pointer_nonempty_perm _ _ _).2 (Mem.perm_implies _ _ _ _ _ _ this (by constructor)))

theorem In.syw {O : Fs xi ge} {vars V W} (F : Fr O vars e m₀ m₁ V W) (h : In O vars m₀ m₁ V W m) {b n} (s : Sy' O b n m m') (hb : ∀ i, Within 0 n i → W b i) (o : O.open_ m' = O.open_ m) : In O vars m₀ m₁ V W m' :=
  ⟨h.only.trans (s.only.mono fun _ _ h => .inr (h.elim (F.sys _ _) fun h => by rw [h.1]; exact hb _ h.2)), s.er h.er, fun g hg => by rw [o]; exact h.fds g hg⟩

/-- `errno = z;` -/
theorem wp_setErr {O : Fs xi ge} {k : Nat} {z : Int} (hn : PTree.get (idOf 103) e = none) (hne : O.err ≠ O.sig) (hr : Room m O.err 0 4)
    (hq : ∀ m', Sy O m m' → O.open_ m' = O.open_ m → Q.normal E0 e (PTree.set (idOf k) (.Vptr O.err (ofs 0)) le) m') : Wp xi ge f (.Ssequence (eno k) (.Sassign (enoE k) (ci z tint))) Q e le m := by
  apply wp_seq
  refine wp_calls O.errno hn (vargs := []) rfl rfl ?_
  rintro t1 v1 m1 ⟨rfl, rfl, rfl⟩
  have g : PTree.get (idOf k) (PTree.set (idOf k) (.Vptr O.err (ofs 0)) le) = some (.Vptr O.err (ofs 0)) := temps_gss _ _ _
  obtain ⟨m', hs, hW, hl, -⟩ := store_ok (o := 0) .Mint32 (.Vint (ir z)) (n := 4) rfl hr rfl
  refine wp_assign (loc := O.err) (ofs := ofs 0) (bf := .Full) (v := .Vint (ir z)) (v2 := .Vint (ir z)) (m' := m') ?_ (by simp only [Exec.evalExpr]) rfl ?_
    (hq m' ⟨hW.mono fun _ _ h => .inr h.1, fun _ => ⟨_, hl⟩⟩ (O.keep' hW fun _ h => hne h.1.symm))
  · show Exec.evalLvalue ge e (PTree.set (idOf k) (.Vptr O.err (ofs 0)) le) _ _ = _
    simp only [Exec.evalLvalue, Exec.evalExpr, g]
  · simp only [Exec.assignLoc, typeof, show access_mode tint = .By_value .Mint32 from rfl]; exact hs

theorem ltw {a b : Nat} (ha : a < 2 ^ 31) (hb : b < 2 ^ 31) : sem_binary_operation ge.genv_cenv .Olt (.Vint (ir a)) tint (.Vint (ir b)) tint m = some (Val.of_bool (decide (a < b))) := by
  refine (rfl : _ = some (Val.of_bool (Lib.Integers.Int.lt (ir a) (ir b)))).trans ?_
  rw [ir_lt ⟨by omega, by omega⟩ ⟨by omega, by omega⟩]; congr 2; simp

/-- No link: 0 if `errno` says that there is none, or no name; otherwise -1. -/
theorem wp_noLink {O : Fs xi ge} (hf : f.fn_return = tint) (hn : PTree.get (idOf 103) e = none) (g : PTree.get (idOf 99) le = some (.Vlong (lr (-1)))) (h : Er O.err m)
    (hq : ∀ v, good v ∨ bad v → ∃ m', Mem.free_list m (blocks_of_env ge e) = some m' ∧ Q.ret E0 v m') : Wp xi ge f noLink Q e le m := by
  obtain ⟨z, hz⟩ := h
  have hq : ∀ v t, t = E0 → good v ∨ bad v → ∃ m', Mem.free_list m (blocks_of_env ge e) = some m' ∧ Q.ret t v m' := fun v t h => h ▸ hq v
  apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool (decide ((-1 : Int) < 0))) (eval_bin (eval_tmp g) (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) (lt0 (by omega) (by omega))) (Exec.bool_of_bool _ _ _) ?_
  rw [decide_eq_true (by omega)]
  apply wp_seq; apply wp_seq; apply wp_seq
  refine wp_calls O.errno hn (vargs := []) rfl rfl ?_
  rintro t5 v1 m6 ⟨rfl, rfl, rfl⟩
  refine wp_if (eval_enoIs 22 (temps_gss _ _ _) hz) (Exec.bool_of_bool _ _ _) ?_
  cases Lib.Integers.Int.eq z (ir 22) with
  | true =>
    refine wp_set (v := Val.of_bool true) (by simp only [Exec.evalExpr]; rfl) ?_
    refine wp_if (eval_tmp (temps_gss _ _ _)) (Exec.bool_of_bool _ _ _) ?_
    apply wp_seq; apply wp_skip
    refine wp_set (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]; rfl) ?_
    obtain ⟨m', f', r⟩ := hq (.Vint (ir 0)) E0 rfl (.inl rfl)
    exact wp_return_some (eval_tmp (temps_gss _ _ _)) (by rw [hf]; rfl) f' r
  | false =>
    apply wp_seq
    refine wp_calls O.errno hn (vargs := []) rfl rfl ?_
    rintro t5 v1 m6 ⟨rfl, rfl, rfl⟩
    refine wp_set (eval_cast (eval_enoIs 2 (temps_gss _ _ _) hz) (cast_b _)) ?_
    refine wp_if (eval_tmp (temps_gss _ _ _)) (Exec.bool_of_bool _ _ _) ?_
    cases Lib.Integers.Int.eq z (ir 2) with
    | true =>
      apply wp_seq; apply wp_skip
      refine wp_set (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]; rfl) ?_
      obtain ⟨m', f', r⟩ := hq (.Vint (ir 0)) E0 rfl (.inl rfl)
      exact wp_return_some (eval_tmp (temps_gss _ _ _)) (by rw [hf]; rfl) f' r
    | false =>
      apply wp_seq; apply wp_skip
      refine wp_set (v := .Vint (ir (-1))) (by simp only [Exec.evalExpr]; rfl) ?_
      obtain ⟨m', f', r⟩ := hq (.Vint (ir (-1))) E0 rfl (.inr rfl)
      exact wp_return_some (eval_tmp (temps_gss _ _ _)) (by rw [hf]; rfl) f' r

/-- `d` is no more than the old name's length. -/
theorem wp_keepD {lb rb : block} {v : val} {x : Lib.Integers.int} {n : Nat} (gl : PTree.get (idOf 160) e = some (lb, .Tarray tschar (zOfInt 4096) at0)) (gv : PTree.get (idOf 162) le = some v)
    (gr : PTree.get (idOf 147) le = some (.Vptr rb (ofs 0))) (hx : Mem.load .Mint8signed m lb (zOfInt (0 + 0 : Nat)) = some (.Vint x))
    (hv : v = .Vlong (lr (0 : Nat)) ∨ ∃ k, k < n ∧ v = .Vptr rb (ofs k) ∧ Mem.weak_valid_pointer m rb (Ptrofs.unsigned (ofs k)) = true)
    (hq : ∀ (d : Nat) le', d ≤ n → (∀ k, k ≠ idOf 225 → k ≠ idOf 226 → PTree.get k le' = PTree.get k le) → Q.normal E0 e (PTree.set (idOf 163) (.Vlong (lr d)) le') m) : Wp xi ge f keepD Q e le m := by
  have zero : ∀ {le1 : temp_env} {R : Post}, R.normal E0 e (PTree.set (idOf 226) (.Vlong (lr (0 : Nat))) le1) m → Wp xi ge f (skip1 (.Sset (idOf 226) (.Ecast (ci 0 tint) tulong))) R e le1 m := fun h => by
    apply wp_seq; apply wp_skip
    exact wp_set (v := .Vlong (lr (0 : Nat))) (by simp only [Exec.evalExpr]; rfl) h
  have end0 := hq 0 (PTree.set (idOf 226) (.Vlong (lr (0 : Nat))) (PTree.set (idOf 225) (Val.of_bool true) le)) (Nat.zero_le _) fun k h1 h2 => (temps_gso _ _ h2).trans (temps_gso _ _ h1)
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool (Lib.Integers.Int.eq x (ir 47))) (eval_bin (v := .Vint x) (w := .Vint (ir 47)) ((eval_atc (eval_ixc (eval_array gl) (.inr rfl) 0 (by omega)) (by omega)).trans hx) (by simp only [Exec.evalExpr]) rfl) (Exec.bool_of_bool _ _ _) ?_
  cases Lib.Integers.Int.eq x (ir 47) with
  | true =>
    refine wp_set (v := Val.of_bool true) (by simp only [Exec.evalExpr]; rfl) ?_
    refine wp_if (eval_tmp (temps_gss _ _ _)) (Exec.bool_of_bool _ _ _) (zero ?_)
    exact wp_set (eval_tmp (temps_gss _ _ _)) end0
  | false =>
    apply wp_seq; apply wp_skip
    rcases hv with rfl | ⟨k, hk, rfl, hw⟩
    · refine wp_set (v := Val.of_bool true) (eval_cast (eval_un (eval_tmp gv) rfl) (cast_b true)) ?_
      refine wp_if (eval_tmp (temps_gss _ _ _)) (Exec.bool_of_bool _ _ _) (zero ?_)
      exact wp_set (eval_tmp (temps_gss _ _ _)) end0
    · refine wp_set (v := Val.of_bool false) (eval_cast (eval_un (v := .Vptr rb (ofs k)) (w := Val.of_bool false) (eval_tmp gv) ?_) (cast_b false)) ?_
      · show (Option.map _ (if Mem.weak_valid_pointer m rb (Ptrofs.unsigned (ofs k)) = true then _ else _)) = _
        rw [ite_eq_left hw]; rfl
      refine wp_if (eval_tmp (temps_gss _ _ _)) (Exec.bool_of_bool _ _ _) ?_
      apply wp_seq; apply wp_skip
      refine wp_set (v := .Vlong (lr (k + 1 : Nat))) (eval_cast (v := .Vlong (lr (k + 1 : Nat))) (eval_cast (v := .Vlong (lr (k + 1 : Nat))) (eval_bin (eval_ixc (n := .Z0) (eval_tmp ((temps_gso _ _ (by decide)).trans gv)) (.inl rfl) 1 (by omega)) (eval_tmp ((temps_gso _ _ (by decide)).trans gr)) (ptr_diff rb (k + 1) 0 (Nat.zero_le _))) rfl) rfl) ?_
      exact wp_set (eval_tmp (temps_gss _ _ _)) (hq (k + 1) _ hk fun j h1 h2 => (temps_gso _ _ h2).trans (temps_gso _ _ h1))

theorem target_ok (O : Fs xi ge) (A : AskT O) (pb rb : block) (p : FPath) : Satisfies xi ge (.Internal fl.fn.target) (targetSpec O pb rb p) := by
  let le0 := PTree.set (idOf 147) (.Vptr rb (ofs 0)) (PTree.set (idOf 134) (.Vptr pb (ofs 0)) (create_undef_temps fl.fn.target.fn_temps))
  let vs := fl.fn.target.fn_vars
  let W : block → Z → Prop := fun b i => SysW O.sig O.err b i ∨ Span rb 0 4096 b i
  have hnd : (vs.map Prod.fst).Nodup := by decide
  refine satisfies_internal (Entry := fun _ m₀ e le m => Entered ge m₀ vs empty_env e m ∧ le = le0) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    obtain ⟨e, m1, ha, h⟩ := enter ge vs m empty_env hnd
    exact ⟨e, le0, m1, ⟨norepet_of_nodup hnd, norepet_of_nodup (by decide), fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, ha, rfl⟩, h, rfl⟩
  rintro args m₀ ⟨rfl, hP, hR, hrp, hr2, hp2, hs, hr, hE, hne⟩
  rw [triple_iff_wp]
  rintro e le m₁ ⟨hE1, rfl⟩
  obtain ⟨V, L0⟩ := lcl hE1 hnd
  have F : Fr O vs e m₀ m₁ V W := ⟨L0, hs, hr, hne, fun _ _ h => .inl h⟩
  have I0 : In O vs m₀ m₁ V W m₁ := In.first F hE
  have hv : ((idOf 160, .Tarray tschar (zOfInt 4096) at0) : ident × type) ∈ vs := .head _
  let lb := V (idOf 160)
  have gl : PTree.get (idOf 160) e = some (lb, .Tarray tschar (zOfInt 4096) at0) := L0.get _ hv
  have vP : Mem.valid_block m₀ pb := hP.1.valid (by simp)
  have vR : Mem.valid_block m₀ rb := valid_room hR (by omega)
  have lr' : lb ≠ rb := L0.old vR hv
  have hl2 := F.var hv
  have sP : ∀ {m}, In O vs m₀ m₁ V W m → Str m pb p := fun h => h.str F hP vP fun _ q => q.elim (fun q => q.elim hp2.1 hp2.2) fun q => hrp q.1.symm
  have rR : ∀ {m}, In O vs m₀ m₁ V W m → Room m rb 0 4096 := fun h => (hR.keep L0.ent.only).keep h.only
  have hW : ∀ i, Within 0 4096 i → W rb i := fun i h => .inr ⟨rfl, h⟩
  have hn := fun k h => L0.none k h
  let L : List (ident × val) := [(idOf 147, .Vptr rb (ofs 0))]
  have g7 : Tmp le0 L := by intro x hx; simp only [L, List.mem_cons, List.not_mem_nil, or_false] at hx; subst hx; exact temps_gss _ _ _
  have g4 : PTree.get (idOf 134) le0 = some (.Vptr pb (ofs 0)) := by simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
  -- the end
  have out : ∀ {m tr v}, In O vs m₀ m₁ V W m → O.acts tr = [] → ((good v ∧ ∃ r, Str m rb r) ∨ bad v) →
      ∃ m', Mem.free_list m (blocks_of_env ge e) = some m' ∧ (targetSpec O pb rb p).post [.Vptr pb (ofs 0), .Vptr rb (ofs 0)] m₀ tr v m' := by
    intro m tr v I ha h
    obtain ⟨m3, f, t, er, o, u⟩ := I.leave F
    exact ⟨m3, f, t, er, o, ha, h.imp (fun ⟨g, r, s⟩ => ⟨g, r, s.1.keep u fun _ _ => vR, s.2⟩) id⟩
  rw [fl.fn.target.fn_body_eq, target_body]
  apply wp_seq; apply wp_seq
  refine wp_calls (A.realpath pb rb p) (hn _ (by decide)) (argsC (eval_tmp g4) rfl (args1 (eval_tmp g7.head) rfl)) ⟨rfl, sP I0, rR I0, hrp, hr2.1, hr2.2⟩ ?_
  rintro t1 v m2 ⟨s1, o1, a1, h1⟩
  have I1 := I0.syw F s1 hW o1
  have g7' := g7.set (idOf 215) v rfl
  have g4' : PTree.get (idOf 134) (PTree.set (idOf 215) v le0) = some (.Vptr pb (ofs 0)) := (temps_gso _ _ (by decide)).trans g4
  rcases h1 with ⟨rfl, r, hs1⟩ | rfl
  · refine wp_if (v := .Vptr rb (ofs 0)) (b := true) (eval_tmp (opt_gss' _ _ _)) ?_ ?_
    · show (if Mem.weak_valid_pointer m2 rb (Ptrofs.unsigned (ofs 0)) = true then _ else _) = _
      rw [ite_eq_left (hs1.weak (Nat.zero_le _) (by omega))]
    refine wp_retI rfl ?_
    exact out I1 (by simp only [O.app, O.nil, a1, List.append_nil]) (.inl ⟨rfl, r, hs1⟩)
  refine wp_if (v := .Vlong (lr (0 : Nat))) (b := false) (eval_tmp (opt_gss' _ _ _)) rfl (wp_skip ?_)
  -- a name that nothing has, and that fits
  apply wp_seq; apply wp_seq
  have mid : ∀ (R : Post) , (∀ (b : Bool) le', (b = false → p.length < 4096) → Tmp le' L → PTree.get (idOf 134) le' = some (.Vptr pb (ofs 0)) → PTree.get (idOf 217) le' = some (Val.of_bool b) → R.normal E0 e le' m2) →
      Wp xi ge fl.fn.target (.Ssequence (eno 216) (.Sifthenelse (.Ebinop .One (enoE 216) (ci 2 tint) tint) (.Sset (idOf 217) (ci 1 tint))
      (.Ssequence (skip1 (.Scall (some (idOf 218)) (.Evar (idOf 68) (tfun [tptr tschar] tulong)) [tmp 134 (tptr tschar)]))
        (.Sset (idOf 217) (.Ecast (.Ebinop .Oge (tmp 218 tulong) (ci 4096 tint) tint) tbool))))) R e (PTree.set (idOf 215) (.Vlong (lr (0 : Nat))) le0) m2 := by
    intro R hq
    obtain ⟨z, hz⟩ := I1.er
    apply wp_seq
    refine wp_calls O.errno (hn _ (by decide)) (vargs := []) rfl rfl ?_
    rintro t1 v1 m1 ⟨rfl, rfl, rfl⟩
    refine wp_if (v := Val.of_bool (!Lib.Integers.Int.eq z (ir 2))) (eval_bin (eval_enoE (opt_gss' _ _ _) hz) (w := .Vint (ir 2)) (by simp only [Exec.evalExpr]) rfl) (Exec.bool_of_bool _ _ _) ?_
    cases Lib.Integers.Int.eq z (ir 2) with
    | false => exact wp_set (v := Val.of_bool true) (by simp only [Exec.evalExpr]; rfl) (hq true _ (fun h => by cases h) ((g7'.set _ _ rfl).set _ _ rfl) ((temps_gso _ _ (by decide)).trans ((temps_gso _ _ (by decide)).trans g4')) (temps_gss _ _ _))
    | true =>
      apply wp_seq
      refine wp_calls (A.strlen pb p) (hn _ (by decide)) (args1 (eval_tmp ((temps_gso _ _ (by decide)).trans g4')) rfl) ⟨rfl, sP I1⟩ ?_
      rintro t1 v1 m1 ⟨rfl, rfl, rfl, hl⟩
      exact wp_set (v := Val.of_bool (decide (4096 ≤ p.length))) (eval_cast (eval_bin (eval_tmp (opt_gss' _ _ _)) (w := .Vint (ir 4096)) (by simp only [Exec.evalExpr]) (ge4096 (by omega))) (cast_b _))
        (hq _ _ (fun h => by have := of_decide_eq_false h; omega) (((g7'.set _ _ rfl).set _ _ rfl).set _ _ rfl) ((temps_gso _ _ (by decide)).trans ((temps_gso _ _ (by decide)).trans ((temps_gso _ _ (by decide)).trans g4'))) (temps_gss _ _ _))
  refine mid _ fun b le1 hb g1 g41 gb => ?_
  refine wp_if (eval_tmp gb) (Exec.bool_of_bool _ _ _) ?_
  cases b with
  | true =>
    refine wp_ret (i := ir (-1)) rfl (by simp only [Exec.evalExpr]; rfl) rfl ?_
    exact out I1 (by simp only [O.app, O.nil, a1, List.append_nil]) (.inr rfl)
  | false =>
  have hpl := hb rfl
  apply wp_skip
  apply wp_seq
  refine wp_calls (A.strcpy rb pb p) (hn _ (by decide)) (argsC (eval_tmp g1.head) rfl (args1 (eval_tmp g41) rfl)) ⟨rfl, sP I1, fun i hi => rR I1 i ⟨hi.1, by have := hi.2; omega⟩, hrp⟩ ?_
  rintro t2 v m3 ⟨rfl, w2, s2⟩
  have I2 : In O vs m₀ m₁ V W m3 := I1.wr F w2 (.inr fun i hi => hW i ⟨hi.1, by have := hi.2; omega⟩) hr2.1 hr2.2
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (v := .Vint (ir (0 : Nat))) rfl ?_
  let I : Nat → trace → Assn := fun n t e' le' m' => e' = e ∧ ∃ h, h ≤ 40 ∧ n = 40 - h ∧ Tmp le' ((idOf 161, .Vint (ir (h : Nat))) :: L) ∧ In O vs m₀ m₁ V W m' ∧ O.acts t = [] ∧ ∃ s : FPath, s.length < 4096 ∧ Str m' rb s
  let J : Nat → trace → Assn := fun n t e' le' m' => e' = e ∧ ∃ h, h < 40 ∧ n = 40 - h ∧ Tmp le' ((idOf 161, .Vint (ir (h : Nat))) :: L) ∧ In O vs m₀ m₁ V W m' ∧ O.acts t = [] ∧ ∃ s : FPath, s.length < 4096 ∧ Str m' rb s
  refine wp_loop (I := I) (J := J) ?_ ?_ (n := 40) ⟨rfl, 0, by omega, rfl, g1.put _ _ rfl, I2, O.nil, p, hpl, s2⟩
  case refine_2 =>
    rintro n t e' le' m' ⟨rfl, h, hh, rfl, g, hI, ha, hs⟩
    apply wp_seq; apply wp_skip
    refine wp_set (v := .Vint (ir (h + 1 : Nat))) (eval_bin (eval_tmp g.head) (w := .Vint (ir 1)) (by simp only [Exec.evalExpr]) ?_) ⟨40 - (h + 1), by omega, rfl, h + 1, by omega, rfl, g.tail.put _ _ rfl, hI, by simp only [O.app, O.nil, ha, List.append_nil], hs⟩
    refine (rfl : _ = some (Common.Values.val.Vint (Lib.Integers.Int.add _ _))).trans ?_
    show some (Common.Values.val.Vint (Lib.Integers.Int.add (ir h) (ir 1))) = _
    rw [ir_add]; rfl
  rintro n t e le2 m4 ⟨rfl, h, hh, rfl, g2, I3, a3, s, hsl, hs⟩
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool (decide (h < 40))) (eval_bin (eval_tmp g2.head) (w := .Vint (ir (40 : Nat))) (by simp only [Exec.evalExpr]; rfl) (ltw (by omega) (by omega))) (Exec.bool_of_bool _ _ _) ?_
  by_cases hh' : h < 40
  case neg =>
    -- round and round
    rw [decide_eq_false hh']; apply wp_break
    apply wp_seq
    refine wp_setErr (hn _ (by decide)) hne (I3.rerr F) fun m5 s5 o5 => ?_
    have I4 := I3.sy F s5 fun g _ => by rw [o5]
    refine wp_ret (i := ir (-1)) rfl (by simp only [Exec.evalExpr]; rfl) rfl ?_
    exact out I4 (by simp only [O.app, O.nil, a1, a3, List.append_nil]) (.inr rfl)
  rw [decide_eq_true hh']; apply wp_skip
  apply wp_seq; apply wp_seq
  refine wp_calls (A.readlink rb lb s) (hn _ (by decide)) (argsC (eval_tmp g2.tail.head) rfl (argsC (eval_array gl) rfl (args1 (v := .Vlong (lr (4096 : Nat))) (by simp only [Exec.evalExpr]; rfl) rfl)))
    ⟨rfl, hs, I3.room F hv rfl, lr', hl2.1, hl2.2⟩ ?_
  rintro t4 v m5 ⟨s4, o4, a4, h4⟩
  have I4 := I3.sy' F s4 ⟨_, hv, rfl⟩ fun g _ => by rw [o4]
  have hs5 : Str m5 rb s := ⟨hs.1.only s4.only fun i _ q => q.elim (fun q => q.elim hr2.1 hr2.2) fun q => lr' q.1.symm, hs.2⟩
  refine wp_set (v := v) (eval_tmp (temps_gss _ _ _)) ?_
  have g3 := (g2.set (idOf 219) v rfl).put (idOf 99) v rfl
  show Wp xi ge _ _ _ e (PTree.set (idOf 99) v (PTree.set (idOf 219) v le2)) m5
  revert g3; generalize PTree.set (idOf 99) v (PTree.set (idOf 219) v le2) = le3; intro g3
  apply wp_seq
  rcases h4 with rfl | ⟨l, rfl, hl0, hl4, hlk, hlz⟩
  · -- no link
    refine wp_noLink (O := O) rfl (hn _ (by decide)) g3.head I4.er fun v hv => ?_
    exact out I4 (by simp only [O.app, O.nil, a1, a3, a4, List.append_nil]) (hv.imp (fun h => ⟨h, s, hs5⟩) id)
  apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool (decide ((l.length : Int) < 0))) (eval_bin (eval_tmp g3.head) (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) (lt0 (by omega) (by omega))) (Exec.bool_of_bool _ _ _) ?_
  rw [decide_eq_false (by omega)]; apply wp_skip
  apply wp_seq; apply wp_seq
  refine wp_calls (A.strrchr rb s) (hn _ (by decide)) (argsC (eval_tmp g3.tail.tail.head) rfl (args1 (v := .Vint (ir 47)) (by simp only [Exec.evalExpr]) rfl)) ⟨rfl, hs5⟩ ?_
  rintro t5 v m6 ⟨rfl, rfl, h5⟩
  refine wp_set (v := v) (eval_tmp (temps_gss _ _ _)) ?_
  have g4 := (g3.set (idOf 224) v rfl).put (idOf 162) v rfl
  show Wp xi ge _ _ _ e (PTree.set (idOf 162) v (PTree.set (idOf 224) v le3)) m6
  revert g4; generalize PTree.set (idOf 162) v (PTree.set (idOf 224) v le3) = le4; intro g4
  apply wp_seq
  obtain ⟨x, hx⟩ : ∃ x, Mem.load .Mint8signed m6 lb (zOfInt (0 + 0 : Nat)) = some (.Vint x) := ⟨_, hlk.char_at hl0⟩
  refine wp_keepD (rb := rb) (n := s.length) gl g4.head g4.tail.tail.tail.head hx (h5.imp id fun ⟨k, hk, hv⟩ => ⟨k, hk, hv, hs5.weak (by omega) (by omega)⟩) fun d le5 hd hle => ?_
  have g5 : Tmp (PTree.set (idOf 163) (.Vlong (lr (d : Nat))) le5) ((idOf 163, .Vlong (lr (d : Nat))) :: (idOf 99, .Vlong (lr (l.length : Nat))) :: (idOf 161, .Vint (ir (h : Nat))) :: L) := by
    refine Tmp.put (fun y hy => (hle _ ?_ ?_).trans (g4 y (.tail _ hy))) _ _ rfl <;>
    · simp only [L, List.mem_cons, List.not_mem_nil, or_false] at hy
      rcases hy with rfl | rfl | rfl <;> (show idOf _ ≠ idOf _; decide)
  show Wp xi ge _ _ _ e (PTree.set (idOf 163) (.Vlong (lr (d : Nat))) le5) m6
  revert g5; generalize PTree.set (idOf 163) (.Vlong (lr (d : Nat))) le5 = le6; intro g5
  have ek : ∀ {le m}, PTree.get (idOf 99) le = some (.Vlong (lr (l.length : Nat))) → Exec.evalExpr ge e le m kU = some (.Vlong (lr (l.length : Nat))) := fun h => eval_cast (eval_tmp h) rfl
  have edk : ∀ {m}, Exec.evalExpr ge e le6 m dkE = some (.Vlong (lr (d + l.length : Nat))) := by
    intro m
    refine eval_bin (eval_tmp g5.head) (ek g5.tail.head) ?_
    refine (rfl : _ = some (Common.Values.val.Vlong (Lib.Integers.Int64.add _ _))).trans ?_
    rw [lr_add]; rfl
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool (decide (4096 ≤ d + l.length))) (eval_bin edk (w := .Vint (ir 4096)) (by simp only [Exec.evalExpr]) (ge4096 (by omega))) (Exec.bool_of_bool _ _ _) ?_
  by_cases hfit : 4096 ≤ d + l.length
  · -- too long
    rw [decide_eq_true hfit]
    apply wp_seq
    refine wp_setErr (hn _ (by decide)) hne (I4.rerr F) fun m7 s7 o7 => ?_
    have I5 := I4.sy F s7 fun g _ => by rw [o7]
    refine wp_ret (i := ir (-1)) rfl (by simp only [Exec.evalExpr]; rfl) rfl ?_
    exact out I5 (by simp only [O.app, O.nil, a1, a3, a4, List.append_nil]) (.inr rfl)
  rw [decide_eq_false hfit]; apply wp_skip
  apply wp_seq
  refine wp_calls (A.memcpy rb d lb l) (hn _ (by decide)) (argsC (w := .Vptr rb (ofs (0 + d))) (eval_bin (eval_tmp g5.tail.tail.tail.head) (eval_tmp g5.head) addc) rfl (argsC (eval_array gl) rfl (args1 (ek g5.tail.head) rfl)))
    ⟨by rw [Nat.zero_add], hlk, fun i hi => rR I4 i ⟨by have := hi.1; omega, by have := hi.2; omega⟩, lr'.symm, by omega, by omega⟩ ?_
  rintro t6 v6 m7 ⟨rfl, -, h7, w7⟩
  have wide : ∀ {o n : Nat} {a b : mem}, o + n ≤ 4096 → Wrote rb o n a b → Wrote rb 0 4096 a b := fun h w => w.mono fun _ i q => ⟨q.1, by have := q.2.1; omega, by have := q.2.2; omega⟩
  have I5 := I4.wr F (wide (by omega) w7) (.inr hW) hr2.1 hr2.2
  obtain ⟨m8, hs8, w8, hz8⟩ := store_zero (m := m7) (b := rb) (o := d + l.length) fun i hi => rR I5 i ⟨by have := hi.1; omega, by have := hi.2; omega⟩
  have I6 := I5.wr F (wide (by omega) w8) (.inr hW) hr2.1 hr2.2
  apply wp_seq; apply wp_skip
  show Wp xi ge _ _ _ e le6 m7
  refine wp_assign (loc := rb) (ofs := ofs (0 + (d + l.length))) (bf := .Full) (v := .Vint (ir 0)) (v2 := .Vint (ir 0)) (m' := m8) ?_ (by simp only [Exec.evalExpr]) rfl ?_ ?_
  · have : Exec.evalExpr ge e le6 m7 (.Ebinop .Oadd realT dkE (tptr tschar)) = some (.Vptr rb (ofs (0 + (d + l.length)))) := eval_bin (eval_tmp g5.tail.tail.tail.head) edk addc
    simp only [Exec.evalLvalue, this]
  · show Mem.store _ _ _ (Ptrofs.unsigned _) _ = _
    rw [unsigned_ofs (by omega), Nat.zero_add]; exact hs8
  refine ⟨rfl, h, hh', rfl, g5.tail.tail, I6, by simp only [O.app, O.nil, a3, a4, List.append_nil], s.take d ++ l, by rw [List.length_append, List.length_take]; omega, ?_, fun q => ?_⟩
  · have hd' : (s.take d).length = d := by rw [List.length_take]; omega
    have k0 : Held m6 rb 0 (s.take d) := by
      have := hs5.1; rw [← List.take_append_drop d s, List.append_assoc] at this; exact this.split.1
    have k1 : Held m8 rb 0 (s.take d) := (k0.only w7 fun i hi q => by have := hi.2; have := q.2.1; omega).only w8 fun i hi q => by have := hi.2; have := q.2.1; omega
    have k2 : Held m8 rb d l := h7.only w8 fun i hi q => by have := hi.2; have := q.2.1; omega
    exact (k1.append (by rw [Nat.zero_add, hd']; exact k2)).append (by rw [Nat.zero_add, List.length_append, hd']; exact hz8)
  · exact (List.mem_append.1 q).elim (fun q => hs5.2 (List.mem_of_mem_take q)) hlz

#print axioms target_ok

end Homeros.Reader.Sv
