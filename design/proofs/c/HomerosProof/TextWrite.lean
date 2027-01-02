import HomerosProof.TextRead
import HomerosProof.JBase

/-! # `write_text` and `copy_fd` of src/file/file.c -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv} {f : function} {Q : Post} {e : env} {le : temp_env} {m m' : mem}

abbrev tBuf : type := .Tarray tschar (zOfInt 65536) at0
abbrev bufE : expr := .Evar (idOf 95) tBuf
abbrev posE : expr := .Evar (idOf 93) tulong
abbrev wOut : expr := .Ederef (tmp 141 (tptr tlong)) tlong
abbrev w0S : statement := skip1 (.Sassign wOut (ci 0 tint))
abbrev p0S : statement := skip1 (.Sassign posE (ci 0 tint))
abbrev whileS : statement := skip1 (.Sifthenelse (.Ebinop .Olt posE (tmp 85 tulong) tint) .Sskip .Sbreak)
abbrev rdS : statement := .Ssequence (skip1 (.Scall (some (idOf 215)) (.Evar (idOf 102) (tfun [tptr tTx, tptr tulong, tulong, tint, tptr tschar, tulong] tulong))
  [tmp 92 (tptr tTx), .Eaddrof posE (tptr tulong), tmp 85 tulong, tmp 94 tint, bufE, .Esizeof tBuf tulong])) (.Sset (idOf 99) (tmp 215 tulong))
abbrev wrS : statement := .Ssequence (skip1 (.Scall (some (idOf 216)) (.Evar (idOf 142) (tfun [tint, tptr tschar, tulong] tint)) [tmp 136 tint, bufE, tmp 99 tulong]))
  (.Sifthenelse (tmp 216 tint) (skip1 (.Sreturn (some neg1))) .Sskip)
abbrev addS : statement := skip1 (.Sassign wOut (.Ebinop .Oadd wOut (.Ecast (tmp 99 tulong) tlong) tlong))
kernel_rfl wtext_body : fl.body.write_text = .Ssequence w0S (.Ssequence (.Ssequence p0S (.Sloop (.Ssequence whileS (.Ssequence rdS (.Ssequence wrS addS))) .Sskip)) (skip1 (.Sreturn (some (ci 0 tint)))))

/-- What the calls of file.c write: the system's, and the number at `wb`. -/
abbrev WrW (O : Fs xi ge) (wb b : block) (i : Z) : Prop := SysW O.sig O.err b i ∨ Span wb 0 8 b i

/-- The first `n` bytes of the text, as the file has them, and 0 and how many; or a front of them, and -1. -/
def wtextSpec (O : Fs xi ge) (T : FText xi ge) (fd i o : Nat) (xb : block) (tx : List UInt8) (n : Nat) (dos : Bool) (wb : block) : FunSpec where
  pre args m := args = [.Vint (ir fd), .Vptr xb (ofs 0), .Vlong (lr n), Val.of_bool dos, .Vptr wb (ofs 0)] ∧ T.Is m xb tx ∧ n ≤ tx.length ∧ tx.length < 2 ^ 61 ∧ Room m wb 0 8 ∧
    O.open_ m fd = some (i, o) ∧ Mem.valid_block m O.sig ∧ Mem.valid_block m O.err ∧ ¬ T.foot m xb O.sig ∧ ¬ T.foot m xb O.err ∧ ¬ T.foot m xb wb ∧ wb ≠ O.sig ∧ wb ≠ O.err
  post _ m t v m' := let s := crlf dos (tx.take n)
    Thru (fun _ => False) (WrW O wb) m m' ∧ (Er O.err m → Er O.err m') ∧ (∀ g, g ≠ fd → O.open_ m' g = O.open_ m g) ∧
    ((v = .Vint (ir 0) ∧ Wrs i o s (O.acts t) ∧ O.open_ m' fd = some (i, o + s.length) ∧ Mem.load .Mint64 m' wb (zOfInt (0 : Nat)) = some (.Vlong (lr s.length))) ∨
     (v = .Vint (ir (-1)) ∧ ∃ q l o', q <+: s ∧ Wrs i o q l ∧ O.acts t = l ++ [.fail] ∧ O.open_ m' fd = some (i, o')))

def treadFn (T : FText xi ge) : Prop := ∀ xb tx pb n p dos b cap, Calls xi ge (idOf 102) [tptr tTx, tptr tulong, tulong, tint, tptr tschar, tulong] tulong (treadSpec T xb tx pb n p dos b cap)
def writeFn (O : Fs xi ge) : Prop := ∀ fd i o b p s, Calls xi ge (idOf 142) [tint, tptr tschar, tulong] tint (writeSpec O fd i o b p s)

theorem crlf_le (d : Bool) (s : List UInt8) : s.length ≤ (crlf d s).length ∧ (crlf d s).length ≤ 2 * s.length := by
  cases d
  · exact ⟨Nat.le_refl _, by show s.length ≤ _; omega⟩
  · have := crlf_length s; have : s.count 10 ≤ s.length := List.count_le_length; omega

/-- `*w = a;` -/
theorem wp_w {a : expr} {v w : val} {wb : block} (g : PTree.get (idOf 141) le = some (.Vptr wb (ofs 0))) (hr : Room m wb 0 8) (ha : Exec.evalExpr ge e le m a = some w) {x : Lib.Integers.int64} (hv : v = .Vlong x)
    (hw : sem_cast w (typeof a) tlong m = some v) (hq : ∀ m', Wrote wb 0 8 m m' → Mem.load .Mint64 m' wb (zOfInt (0 : Nat)) = some v → Q.normal E0 e le m') : Wp xi ge f (.Sassign wOut a) Q e le m := by
  subst hv
  obtain ⟨m', hs, hW, hl, -⟩ := store_ok (o := 0) .Mint64 (.Vlong x) (n := 8) rfl hr rfl
  refine wp_assign (loc := wb) (ofs := ofs 0) (bf := .Full) ?_ ha hw ?_ (hq m' hW hl)
  · simp only [Exec.evalLvalue, Exec.evalExpr, g]
  · simp only [Exec.assignLoc, typeof, show access_mode tlong = .By_value .Mint64 from rfl]; exact hs

theorem eval_wOut {wb : block} {v : val} (g : PTree.get (idOf 141) le = some (.Vptr wb (ofs 0))) (hl : Mem.load .Mint64 m wb (zOfInt (0 : Nat)) = some v) : Exec.evalExpr ge e le m wOut = some v := by
  simp only [Exec.evalExpr, g]; exact hl

theorem eval_posE {pb : block} {x : Nat} (h : PTree.get (idOf 93) e = some (pb, tulong)) (hl : Mem.load .Mint64 m pb (zOfInt (0 : Nat)) = some (.Vlong (lr x))) : Exec.evalExpr ge e le m posE = some (.Vlong (lr x)) := by
  simp only [Exec.evalExpr, lval_var h]; exact hl

theorem Fs.keep' (O : Fs xi ge) {W} (w : Only W m m') (h : ∀ i, ¬ W O.sig i) : O.open_ m' = O.open_ m := (O.keep (Mem.unchanged_on_implies _ _ _ _ w.rest fun b i hb _ => by rw [hb]; exact h i)).2

theorem wtext_ok (O : Fs xi ge) (T : FText xi ge) (hr : treadFn T) (hw : writeFn O) (fd i o : Nat) (xb : block) (tx : List UInt8) (n : Nat) (dos : Bool) (wb : block) :
    Satisfies xi ge (.Internal fl.fn.write_text) (wtextSpec O T fd i o xb tx n dos wb) := by
  let le0 := PTree.set (idOf 141) (.Vptr wb (ofs 0)) (PTree.set (idOf 94) (Val.of_bool dos) (PTree.set (idOf 85) (.Vlong (lr n)) (PTree.set (idOf 92) (.Vptr xb (ofs 0)) (PTree.set FD (.Vint (ir fd)) (create_undef_temps fl.fn.write_text.fn_temps)))))
  let vars := fl.fn.write_text.fn_vars
  have hnd : (vars.map Prod.fst).Nodup := by decide
  refine satisfies_internal (Entry := fun _ m₀ e le m => Entered ge m₀ vars empty_env e m ∧ le = le0) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    obtain ⟨e, m1, ha, h⟩ := enter ge vars m empty_env hnd
    exact ⟨e, le0, m1, ⟨norepet_of_nodup hnd, norepet_of_nodup (by decide), fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, ha, rfl⟩, h, rfl⟩
  rintro args m₀ ⟨rfl, hT, hn, h61, hwr, hop, hvs, hve, hfs, hfe, hfw, hws, hwe⟩
  rw [triple_iff_wp]
  rintro e le m₁ ⟨hE, rfl⟩
  obtain ⟨V, C⟩ := lcl hE hnd
  have hvb : ((idOf 95, tBuf) : ident × type) ∈ vars := .head _
  have hvp : ((idOf 93, tulong) : ident × type) ∈ vars := .tail _ (.head _)
  have eb := C.get _ hvb; have ep := C.get _ hvp
  have hbp : V (idOf 95) ≠ V (idOf 93) := fun h => absurd (C.inj _ hvb _ hvp h) (by decide)
  have vw : Mem.valid_block m₀ wb := valid_room hwr (by omega)
  have old : ∀ {b}, Mem.valid_block m₀ b → V (idOf 95) ≠ b ∧ V (idOf 93) ≠ b := fun h => ⟨C.old h hvb, C.old h hvp⟩
  have none : ∀ k, k ∉ vars.map Prod.fst → PTree.get k e = none := C.none
  let B : List (ident × val) := [(FD, .Vint (ir fd)), (idOf 92, .Vptr xb (ofs 0)), (idOf 85, .Vlong (lr n)), (idOf 94, Val.of_bool dos), (idOf 141, .Vptr wb (ofs 0))]
  have g0 : Tmp le0 B := by
    intro x hx; simp only [B, List.mem_cons, List.not_mem_nil, or_false] at hx
    rcases hx with rfl | rfl | rfl | rfl | rfl <;> simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
  -- the text is where it was
  have text : ∀ {m'}, Only (Loc vars V (WrW O wb)) m₁ m' → T.Is m' xb tx ∧ ∀ b, T.foot m' xb b ↔ T.foot m₀ xb b := fun {m'} w => by
    refine T.keep hT (Mem.unchanged_on_trans _ _ _ _ (Mem.unchanged_on_implies _ _ _ _ hE.only.rest fun _ _ _ _ h => h) (Mem.unchanged_on_implies _ _ _ _ w.rest fun b i hb _ h => ?_))
    rcases h with ⟨x, hx, h⟩ | (h | h) | h
    · exact C.old (T.old hT hb) hx h.symm
    · exact hfs (h ▸ hb)
    · exact hfe (h ▸ hb)
    · exact hfw (h.1 ▸ hb)
  rw [fl.fn.write_text.fn_body_eq, wtext_body]
  have c0 : ∀ {m : mem}, sem_cast (.Vint (ir 0)) tint tlong m = some (.Vlong (lr (0 : Nat))) := fun {m} => (rfl : _ = some (Common.Values.val.Vlong (cast_int_long .Signed (ir 0)))).trans (by rw [show cast_int_long .Signed (ir 0) = lr (0 : Nat) from by decide +kernel])
  have hwr1 : Room m₁ wb 0 8 := hwr.keep hE.only
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_w g0.tail.tail.tail.tail.head hwr1 (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) rfl c0 fun m2 w2 l2 => ?_
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_vset (c := .Mint64) (n := 8) ep rfl rfl ((C.room (Only.refl (fun _ _ => False) _) hvp rfl).keep w2) (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) (c0 (m := m2)) fun m3 w3 s3 => ?_
  have l3 : Mem.load .Mint64 m3 (V (idOf 93)) (zOfInt (0 : Nat)) = some (.Vlong (lr (0 : Nat))) := Mem.load_store_same _ _ _ _ _ _ s3
  have W3 : Only (Loc vars V (WrW O wb)) m₁ m3 := (w2.mono fun _ _ h => .inr (.inr h)).trans (w3.mono fun _ _ h => .inl ⟨_, hvp, h.1⟩)
  have o3 : O.open_ m3 = O.open_ m₀ := (O.keep' w3 fun _ h => (old hvs).2 h.1.symm).trans ((O.keep' w2 fun _ h => hws h.1.symm).trans (O.keep' hE.only fun _ h => h))
  have er3 : Er O.err m₀ → Er O.err m3 := fun h => ((h.keep hE.only fun _ h => h).keep w2 fun _ h => hwe h.1.symm).keep w3 fun _ h => (old hve).2 h.1.symm
  let S : Nat → List UInt8 := fun p => crlf dos (tx.take p)
  let I : Nat → trace → Assn := fun k t e' le' m' => e' = e ∧ ∃ p, p ≤ n ∧ k = n - p ∧ Tmp le' B ∧ Only (Loc vars V (WrW O wb)) m₁ m' ∧ (Er O.err m₀ → Er O.err m') ∧ (∀ g, g ≠ fd → O.open_ m' g = O.open_ m₀ g) ∧
    Wrs i o (S p) (O.acts t) ∧ O.open_ m' fd = some (i, o + (S p).length) ∧ Mem.load .Mint64 m' (V (idOf 93)) (zOfInt (0 : Nat)) = some (.Vlong (lr p)) ∧ Mem.load .Mint64 m' wb (zOfInt (0 : Nat)) = some (.Vlong (lr (S p).length))
  have S0 : S 0 = [] := by cases dos <;> rfl
  refine wp_loop (I := I) (J := fun n t e' le' m' => ∃ n' < n, I n' t e' le' m') ?_ ?_ (n := n - 0)
    ⟨rfl, 0, Nat.zero_le _, rfl, g0, W3, er3, fun _ _ => by rw [o3], by rw [S0]; show Wrs i o [] (O.acts E0); rw [O.nil]; exact .nil, by rw [S0, o3]; exact hop, l3, by
      rw [S0]; exact w3.load l2 (n := 8) rfl fun _ _ h => (old vw).2 h.1.symm⟩
  case refine_2 =>
    rintro k t e' le' m' ⟨n', hn, h⟩
    exact wp_skip ⟨n', hn, by rw [append_E0]; exact h⟩
  rintro k t e' le1 m4 ⟨rfl, p, hp, rfl, g1, W4, er4, oo4, a4, o4, lp4, lw4⟩
  have h61' : ∀ p, (S p).length < 2 ^ 62 := fun p => by have := (crlf_le dos (tx.take p)).2; have h : (tx.take p).length ≤ tx.length := List.length_take_le' _ _; show (crlf dos (tx.take p)).length < _; omega
  have leave : ∀ {m' : mem}, Only (Loc vars V (WrW O wb)) m₁ m' → ∃ m3, Mem.free_list m' (blocks_of_env ge e') = some m3 ∧ Thru (fun _ => False) (WrW O wb) m₀ m3 ∧ (Er O.err m' → Er O.err m3) ∧ O.open_ m3 = O.open_ m' ∧
      ∀ v, Mem.load .Mint64 m' wb (zOfInt (0 : Nat)) = some v → Mem.load .Mint64 m3 wb (zOfInt (0 : Nat)) = some v := fun w => by
    obtain ⟨m3, h1, h2, h3⟩ := C.leave w
    exact ⟨m3, h1, h3, fun ⟨x, h⟩ => ⟨x, Mem.load_unchanged_on _ _ _ _ _ _ _ h2 (fun _ _ => hve) h⟩, (O.keep (Mem.unchanged_on_implies _ _ _ _ h2 fun b _ hb _ => by rw [hb]; exact hvs)).2, fun v h => Mem.load_unchanged_on _ _ _ _ _ _ _ h2 (fun _ _ => vw) h⟩
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool (decide (p < n))) (b := decide (p < n)) (eval_bin (eval_posE ep lp4) (eval_tmp g1.tail.tail.head) ((Exec.lt_ll ..).trans (by rw [lr_ltu (by omega) (by omega)]))) (by simp [typeof]) ?_
  by_cases h : p < n
  case neg =>
    rw [decide_eq_false h]; apply wp_break
    obtain rfl : p = n := by omega
    obtain ⟨m5, f5, t5, e5, o5, k5⟩ := leave W4
    refine wp_ret rfl (by simp only [Exec.evalExpr]) rfl ⟨m5, f5, t5, e5 ∘ er4, fun g hg => by rw [o5]; exact oo4 g hg, .inl ⟨rfl, ?_, by rw [o5]; exact o4, k5 _ lw4⟩⟩
    simpa only [O.app, O.nil, List.append_nil, List.nil_append] using a4
  rw [decide_eq_true h]; apply wp_skip
  -- the next bytes
  obtain ⟨hT4, hf4⟩ := text W4
  apply wp_seq; apply wp_seq
  refine wp_calls (hr xb tx (V (idOf 93)) n p dos (V (idOf 95)) 65536) (none _ (by decide))
    (argsC (eval_tmp g1.tail.head) rfl (argsC (eval_addr ep) rfl (argsC (eval_tmp g1.tail.tail.head) rfl (argsC (eval_tmp g1.tail.tail.tail.head) (by cases dos <;> rfl) (argsC (eval_array eb) rfl (args1 (w := .Vlong (lr (65536 : Nat))) rfl rfl))))))
    ⟨rfl, hT4, hp, hn, by omega, by omega, lp4, C.room W4 hvp rfl, C.room W4 hvb rfl, fun h => (old (T.old hT ((hf4 _).1 h))).1 rfl, fun h => (old (T.old hT ((hf4 _).1 h))).2 rfl, hbp⟩ ?_
  rintro t5 v5 m5 ⟨rfl, w5, rfl, hc5, h5, lp5⟩
  obtain ⟨j, hj⟩ : ∃ j, j = step1 n p 65536 dos := ⟨_, rfl⟩
  have hj0 : 0 < j ∧ p + j ≤ n := by rw [hj]; unfold step1; cases dos <;> simp <;> omega
  rw [← hj] at hc5 h5 lp5
  have hS : S (p + j) = S p ++ crlf dos ((tx.drop p).take j) := by show crlf dos _ = crlf dos _ ++ _; rw [← crlf_append, List.take_add]
  have hsl : 0 < (crlf dos ((tx.drop p).take j)).length := by have := (crlf_le dos ((tx.drop p).take j)).1; rw [List.length_take, List.length_drop] at this; omega
  rw [← hj]
  generalize crlf dos ((tx.drop p).take j) = s at *
  have W5 : Only (Loc vars V (WrW O wb)) m₁ m5 := W4.trans (w5.mono fun _ _ h => .inl (h.elim (fun h => ⟨_, hvp, h.1⟩) fun h => ⟨_, hvb, h.1⟩))
  have o5 : O.open_ m5 = O.open_ m4 := O.keep' w5 fun _ h => h.elim (fun h => (old hvs).2 h.1.symm) fun h => (old hvs).1 h.1.symm
  refine wp_set (v := .Vlong (lr s.length)) (eval_tmp (temps_gss (idOf 215) _ _)) ?_
  have g2 := (g1.set (idOf 215) (.Vlong (lr s.length)) rfl).put (idOf 99) (.Vlong (lr s.length)) rfl
  -- go to the file
  apply wp_seq; apply wp_seq
  refine wp_calls (hw fd i (o + (S p).length) (V (idOf 95)) 0 s) (none _ (by decide)) (argsC (eval_tmp g2.tail.head) rfl (argsC (eval_array eb) rfl (args1 (eval_tmp g2.head) rfl)))
    ⟨rfl, h5, by omega, (old hvs).1, (old hve).1, by rw [o5]; exact o4⟩ ?_
  rintro t6 v6 m6 ⟨w6, e6, oo6, hcase⟩
  have er6 : Er O.err m₀ → Er O.err m6 := fun h => e6 ((er4 h).keep w5 fun _ h => h.elim (fun h => (old hve).2 h.1.symm) fun h => (old hve).1 h.1.symm)
  have W6 : Only (Loc vars V (WrW O wb)) m₁ m6 := W5.trans (w6.mono fun _ _ h => .inr (.inl h))
  have OO6 : ∀ g, g ≠ fd → O.open_ m6 g = O.open_ m₀ g := fun g hg => (oo6 g hg).trans (by rw [o5]; exact oo4 g hg)
  rcases hcase with ⟨rfl, a6, o6, -⟩ | ⟨rfl, q, l, o', hq, a6, ha6, o6⟩
  · have g3 := g2.put (idOf 216) (.Vint (ir 0)) rfl
    refine wp_if (v := Val.of_bool false) (b := false) (eval_tmp g3.head) (by simp [typeof]) ?_
    apply wp_skip
    apply wp_seq; apply wp_skip
    have lw6 := (w5.load lw4 (n := 8) rfl fun _ _ h => h.elim (fun h => (old vw).2 h.1.symm) fun h => (old vw).1 h.1.symm)
    have lw6 := w6.load lw6 (n := 8) rfl fun _ _ h => h.elim hws hwe
    have gW := g3.tail.tail.tail.tail.tail.tail.head
    refine wp_w gW ((hwr1.keep W6)) (w := .Vlong (lr ((S p).length + s.length : Nat))) (eval_bin (v := .Vlong (lr (S p).length)) ?_ (eval_cast (eval_tmp g3.tail.head) rfl) ?_) rfl rfl fun m7 w7 l7 => ?_
    · exact eval_wOut gW lw6
    · refine (rfl : _ = some (Common.Values.val.Vlong (Lib.Integers.Int64.add _ _))).trans ?_
      rw [lr_add]; rfl
    have o7 : O.open_ m7 = O.open_ m6 := O.keep' w7 fun _ h => hws h.1.symm
    refine ⟨n - (p + j), by omega, rfl, p + j, by omega, rfl, g3.tail.tail, W6.trans (w7.mono fun _ _ h => .inr (.inr h)), fun h => (er6 h).keep w7 fun _ h => hwe h.1.symm, fun g hg => by rw [o7]; exact OO6 g hg, ?_, ?_, ?_, ?_⟩
    · rw [hS]; simpa only [O.app, O.nil, List.append_nil, List.nil_append] using a4.append a6
    · rw [o7, o6, hS, List.length_append, Nat.add_assoc]
    · refine w7.load (w6.load lp5 (n := 8) rfl fun _ _ h => ?_) (n := 8) rfl fun _ _ h => (old vw).2 h.1
      exact h.elim (old hvs).2 (old hve).2
    · rw [hS, List.length_append]; exact l7
  · have g3 := g2.put (idOf 216) (.Vint (ir (-1))) rfl
    refine wp_if (v := .Vint (ir (-1))) (b := true) (eval_tmp g3.head) (by rfl) ?_
    obtain ⟨m7, f7, t7, e7, o7, -⟩ := leave W6
    refine wp_ret rfl (by simp only [Exec.evalExpr]; rfl) rfl ⟨m7, f7, t7, e7 ∘ er6, fun g hg => by rw [o7]; exact OO6 g hg, .inr ⟨rfl, S p ++ q, O.acts t ++ l, o', ?_, a4.append a6, ?_, by rw [o7]; exact o6⟩⟩
    · refine List.IsPrefix.trans ((List.prefix_append_right_inj _).2 hq) ?_
      rw [← hS]
      show crlf dos _ <+: crlf dos _
      rw [show tx.take n = tx.take (p + j) ++ (tx.drop (p + j)).take (n - (p + j)) from by rw [← List.take_add]; congr 1; omega, crlf_append]
      exact List.prefix_append _ _
    · simp only [O.app, O.nil, ha6, List.append_nil, List.nil_append, List.append_assoc]

#print axioms wtext_ok

/-! ## `copy_fd` -/

/-- pread: what is there from `o` on, not nothing if there is something before the end; EINTR does not go on for ever. -/
def preadFn (O : Fs xi ge) : Prop := ∀ (fd i o0 o : Nat) (b : block) (n : Nat), Calls xi ge (idOf 124) [tint, tptr .Tvoid, tulong, tlong] tlong
    { pre := fun args m => args = [.Vint (ir fd), .Vptr b (ofs 0), .Vlong (lr n), .Vlong (lr o)] ∧ Room m b 0 n ∧ 0 < n ∧ n < 2 ^ 63 ∧ o < 2 ^ 63 ∧ b ≠ O.sig ∧ b ≠ O.err ∧ O.open_ m fd = some (i, o0)
      post := fun _ m t v m' => Only (fun b' i => SysW O.sig O.err b' i ∨ Span b 0 n b' i) m m' ∧ (Er O.err m → Er O.err m') ∧ O.open_ m' = O.open_ m ∧
        ((∃ r : List UInt8, r.length ≤ n ∧ o + r.length < 2 ^ 63 ∧ v = .Vlong (lr r.length) ∧ O.acts t = [.rd i o r] ∧ Held m' b 0 r ∧ O.left m' ≤ O.left m) ∨
         (v = .Vlong (lr (-1)) ∧ Mem.load .Mint32 m' O.err (zOfInt (0 : Nat)) = some (.Vint (ir 4)) ∧ O.acts t = [] ∧ O.left m' < O.left m) ∨
         (v = .Vlong (lr (-1)) ∧ (∃ e, Mem.load .Mint32 m' O.err (zOfInt (0 : Nat)) = some (.Vint e) ∧ Lib.Integers.Int.eq e (ir 4) = false) ∧ O.acts t = [.fail])) }

/-- The bytes `s` of file `i` were copied to file `j`, from `o` on there. -/
inductive Cpy (i j o : Nat) : List UInt8 → List Act → Prop
  | nil : Cpy i j o [] []
  | snoc {s l r l'} : Cpy i j o s l → r ≠ [] → Wrs j (o + s.length) r l' → Cpy i j o (s ++ r) (l ++ .rd i s.length r :: l')

/-- All of `i` as it was read, and 0; or a part of it, and -1. -/
def copySpec' (O : Fs xi ge) (fa i oa fb j o : Nat) : FunSpec where
  pre args m := args = [.Vint (ir fa), .Vint (ir fb)] ∧ fa ≠ fb ∧ O.open_ m fa = some (i, oa) ∧ O.open_ m fb = some (j, o) ∧ Mem.valid_block m O.sig ∧ Mem.valid_block m O.err
  post _ m t v m' := Thru (fun _ => False) (SysW O.sig O.err) m m' ∧ (Er O.err m → Er O.err m') ∧ (∀ g, g ≠ fb → O.open_ m' g = O.open_ m g) ∧ (∃ o', O.open_ m' fb = some (j, o')) ∧ ∃ s l, Cpy i j o s l ∧
    ((v = .Vint (ir 0) ∧ O.acts t = l ++ [.rd i s.length []]) ∨
     (v = .Vint (ir (-1)) ∧ (O.acts t = l ++ [.fail] ∨ ∃ r q l', r ≠ [] ∧ q <+: r ∧ Wrs j (o + s.length) q l' ∧ O.acts t = l ++ .rd i s.length r :: l' ++ [.fail])))

abbrev offE : expr := tmp 144 tlong
abbrev rE : expr := tmp 145 tlong
abbrev prS : statement := .Ssequence (skip1 (.Scall (some (idOf 215)) (.Evar (idOf 124) (tfun [tint, tptr .Tvoid, tulong, tlong] tlong)) [tmp 138 tint, bufE, .Esizeof tBuf tulong, offE])) (.Sset (idOf 145) (tmp 215 tlong))
abbrev eintrS : statement := .Ssequence (skip1 (.Sifthenelse (.Ebinop .Olt rE (ci 0 tint) tint)
    (.Ssequence (skip1 (.Scall (some (idOf 217)) (.Evar (idOf 103) (tfun [] (tptr tint))) []))
      (.Sset (idOf 216) (.Ecast (.Ebinop .Oeq (.Ederef (tmp 217 (tptr tint)) tint) (ci 4 tint) tint) tbool)))
    (.Sset (idOf 216) (ci 0 tint)))) (.Sifthenelse (tmp 216 tint) .Scontinue .Sskip)
abbrev eofS : statement := skip1 (.Sifthenelse (.Ebinop .Ole rE (ci 0 tint) tint) (skip1 (.Sreturn (some (.Ecast rE tint)))) .Sskip)
abbrev outS : statement := .Ssequence (skip1 (.Scall (some (idOf 218)) (.Evar (idOf 142) (tfun [tint, tptr tschar, tulong] tint)) [tmp 139 tint, bufE, .Ecast rE tulong]))
  (.Sifthenelse (tmp 218 tint) (skip1 (.Sreturn (some neg1))) .Sskip)
abbrev offS : statement := skip1 (.Sset (idOf 144) (.Ebinop .Oadd offE rE tlong))
kernel_rfl copy_body' : fl.body.copy_fd = .Ssequence (skip1 (.Sset (idOf 144) (.Ecast (ci 0 tint) tlong))) (.Sloop (.Ssequence (skip1 .Sskip) (.Ssequence prS (.Ssequence eintrS (.Ssequence eofS (.Ssequence outS offS))))) .Sskip)

theorem le0 {a : Int} (h1 : -2 ^ 63 ≤ a) (h2 : a < 2 ^ 63) : sem_binary_operation ge.genv_cenv .Ole (.Vlong (lr a)) tlong (.Vint (ir 0)) tint m = some (Val.of_bool (decide (a ≤ 0))) := by
  have := gt0 (ge := ge) (m := m) h1 h2
  have h : sem_binary_operation ge.genv_cenv .Ogt (.Vlong (lr a)) tlong (.Vint (ir 0)) tint m = some (Val.of_bool (Lib.Integers.Int64.lt (cast_int_long .Signed (ir 0)) (lr a))) := rfl
  rw [h] at this
  have hb : Lib.Integers.Int64.lt (cast_int_long .Signed (ir 0)) (lr a) = decide (0 < a) := by
    revert this; cases Lib.Integers.Int64.lt (cast_int_long .Signed (ir 0)) (lr a) <;> cases decide (0 < a) <;> intro h <;> first | rfl | (exact absurd h (by decide))
  refine (rfl : _ = some (Val.of_bool (!Lib.Integers.Int64.lt (cast_int_long .Signed (ir 0)) (lr a)))).trans ?_
  rw [hb]; congr 2; by_cases h : 0 < a <;> simp [h] <;> omega

theorem copy_ok' (O : Fs xi ge) (hp : preadFn O) (hw : writeFn O) (fa i oa fb j o : Nat) : Satisfies xi ge (.Internal fl.fn.copy_fd) (copySpec' O fa i oa fb j o) := by
  let le0' := PTree.set (idOf 139) (.Vint (ir fb)) (PTree.set (idOf 138) (.Vint (ir fa)) (create_undef_temps fl.fn.copy_fd.fn_temps))
  let vars := fl.fn.copy_fd.fn_vars
  have hnd : (vars.map Prod.fst).Nodup := by decide
  refine satisfies_internal (Entry := fun _ m₀ e le m => Entered ge m₀ vars empty_env e m ∧ le = le0') ?_ ?_
  · rintro args m ⟨rfl, -⟩
    obtain ⟨e, m1, ha, h⟩ := enter ge vars m empty_env hnd
    exact ⟨e, le0', m1, ⟨norepet_of_nodup hnd, norepet_of_nodup (by decide), fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, ha, rfl⟩, h, rfl⟩
  rintro args m₀ ⟨rfl, hab, hoa, hob, hvs, hve⟩
  rw [triple_iff_wp]
  rintro e le m₁ ⟨hE, rfl⟩
  obtain ⟨V, C⟩ := lcl hE hnd
  have hvb : ((idOf 95, tBuf) : ident × type) ∈ vars := .head _
  have eb := C.get _ hvb
  have old : ∀ {b}, Mem.valid_block m₀ b → V (idOf 95) ≠ b := fun h => C.old h hvb
  have none : ∀ k, k ∉ vars.map Prod.fst → PTree.get k e = none := C.none
  let B : List (ident × val) := [(idOf 138, .Vint (ir fa)), (idOf 139, .Vint (ir fb))]
  have g0 : Tmp le0' B := by
    intro x hx; simp only [B, List.mem_cons, List.not_mem_nil, or_false] at hx
    rcases hx with rfl | rfl <;> simp (config := {decide := true}) only [le0', temps_gso, temps_gss]
  have o1 : O.open_ m₁ = O.open_ m₀ := O.keep' hE.only fun _ h => h
  let W := Loc vars V (SysW O.sig O.err)
  have leave : ∀ {m' : mem}, Only W m₁ m' → ∃ m3, Mem.free_list m' (blocks_of_env ge e) = some m3 ∧ Thru (fun _ => False) (SysW O.sig O.err) m₀ m3 ∧ (Er O.err m' → Er O.err m3) ∧ O.open_ m3 = O.open_ m' := fun w => by
    obtain ⟨m3, h1, h2, h3⟩ := C.leave w
    exact ⟨m3, h1, h3, fun ⟨x, h⟩ => ⟨x, Mem.load_unchanged_on _ _ _ _ _ _ _ h2 (fun _ _ => hve) h⟩, (O.keep (Mem.unchanged_on_implies _ _ _ _ h2 fun b _ hb _ => by rw [hb]; exact hvs)).2⟩
  rw [fl.fn.copy_fd.fn_body_eq, copy_body']
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (v := .Vlong (lr (0 : Nat))) rfl ?_
  let I : Nat → trace → Assn := fun k t e' le' m' => e' = e ∧ ∃ s l, Cpy i j o s l ∧ O.acts t = l ∧ s.length < 2 ^ 63 ∧ k = (2 ^ 63 - s.length) + O.left m' ∧ Tmp le' ((idOf 144, .Vlong (lr s.length)) :: B) ∧ Only W m₁ m' ∧ (Er O.err m₀ → Er O.err m') ∧
    (∀ g, g ≠ fb → O.open_ m' g = O.open_ m₀ g) ∧ O.open_ m' fb = some (j, o + s.length)
  refine wp_loop (I := I) (J := fun n t e' le' m' => ∃ n' < n, I n' t e' le' m') ?_ ?_ (n := (2 ^ 63 - 0) + O.left m₁)
    ⟨rfl, [], [], .nil, O.nil, by decide, rfl, g0.put _ _ rfl, Only.refl _ _, fun h => h.keep hE.only fun _ h => h, fun _ _ => by rw [o1], by rw [o1]; exact hob⟩
  case refine_2 =>
    rintro k t e' le' m' ⟨n', hn, h⟩
    exact wp_skip ⟨n', hn, by rw [append_E0]; exact h⟩
  rintro k t e' le1 m2 ⟨rfl, s, l, hs, ht, hs63, rfl, g1, W2, er2, oo2, o2⟩
  apply wp_seq; apply wp_seq; apply wp_skip; apply wp_skip
  apply wp_seq; apply wp_seq
  refine wp_calls (hp fa i oa s.length (V (idOf 95)) 65536) (none _ (by decide)) (argsC (eval_tmp g1.tail.head) rfl (argsC (eval_array eb) rfl (argsC (w := .Vlong (lr (65536 : Nat))) rfl rfl (args1 (eval_tmp g1.head) rfl))))
    ⟨rfl, C.room W2 hvb rfl, by omega, by omega, hs63, old hvs, old hve, (oo2 _ hab).trans hoa⟩ ?_
  rintro t3 v3 m3 ⟨w3, e3, o3, hcase⟩
  have er3 := e3 ∘ er2
  have W3 : Only W m₁ m3 := W2.trans (w3.mono fun _ _ h => h.elim (fun h => .inr h) fun h => .inl ⟨_, hvb, h.1⟩)
  have OO3 : ∀ g, g ≠ fb → O.open_ m3 g = O.open_ m₀ g := fun g hg => by rw [o3]; exact oo2 g hg
  have O3 : O.open_ m3 fb = some (j, o + s.length) := by rw [o3]; exact o2
  refine wp_set (v := v3) (eval_tmp (temps_gss (idOf 215) _ _)) ?_
  have g2 := (g1.set (idOf 215) v3 rfl).put (idOf 145) v3 rfl
  show Wp xi ge _ _ _ e' (PTree.set (idOf 145) v3 (PTree.set (idOf 215) v3 le1)) m3
  revert g2; generalize PTree.set (idOf 145) v3 (PTree.set (idOf 215) v3 le1) = le2; intro g2
  have ev0 : ∀ {le m}, Exec.evalExpr ge e' le m (ci 0 tint) = some (.Vint (ir 0)) := by intro le m; simp only [Exec.evalExpr]
  have neg : ∀ {a : Int}, v3 = .Vlong (lr a) → -2 ^ 63 ≤ a → a < 2 ^ 63 → Exec.evalExpr ge e' le2 m3 (.Ebinop .Olt rE (ci 0 tint) tint) = some (Val.of_bool (decide (a < 0))) := fun e h1 h2 =>
    eval_bin (eval_tmp (e ▸ g2.head)) ev0 (lt0 h1 h2)
  rcases hcase with ⟨r, hr, hr63, rfl, a3, h3, lf3⟩ | hbad
  · apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_if (v := Val.of_bool false) (b := false) ((neg rfl (by omega) (by omega)).trans (by rw [decide_eq_false (by omega)])) (by simp [typeof]) ?_
    refine wp_set (v := .Vint (ir 0)) ev0 ?_
    have g3 := g2.put (idOf 216) (.Vint (ir 0)) rfl
    refine wp_if (v := Val.of_bool false) (b := false) (eval_tmp g3.head) (by simp [typeof]) ?_
    apply wp_skip
    apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_if (v := Val.of_bool (decide ((r.length : Int) ≤ 0))) (b := decide ((r.length : Int) ≤ 0)) (eval_bin (eval_tmp g3.tail.head) ev0 (le0 (by omega) (by omega))) (by simp [typeof]) ?_
    by_cases h : r = []
    · subst h
      rw [decide_eq_true (by simp)]
      obtain ⟨m4, f4, t4, e4, o4⟩ := leave W3
      refine wp_ret rfl (i := ir 0) (eval_cast (eval_tmp g3.tail.head) (by rfl)) rfl ⟨m4, f4, t4, e4 ∘ er3, fun g hg => by rw [o4]; exact OO3 g hg, ⟨_, by rw [o4]; exact O3⟩, s, l, hs, .inl ⟨rfl, ?_⟩⟩
      simp only [O.app, O.nil, ht, a3, List.append_nil, List.nil_append]
    have hr0 : 0 < r.length := List.length_pos_iff.2 h
    rw [decide_eq_false (by omega)]
    apply wp_skip
    apply wp_seq; apply wp_seq
    refine wp_calls (hw fb j (o + s.length) (V (idOf 95)) 0 r) (none _ (by decide)) (argsC (eval_tmp g3.tail.tail.tail.tail.head) rfl (argsC (eval_array eb) rfl (args1 (eval_cast (eval_tmp g3.tail.head) rfl) rfl)))
      ⟨rfl, h3, by omega, old hvs, old hve, O3⟩ ?_
    rintro t6 v6 m6 ⟨w6, e6, oo6, hcase⟩
    have er6 := e6 ∘ er3
    have W6 : Only W m₁ m6 := W3.trans (w6.mono fun _ _ h => .inr h)
    have OO6 : ∀ g, g ≠ fb → O.open_ m6 g = O.open_ m₀ g := fun g hg => (oo6 g hg).trans (OO3 g hg)
    rcases hcase with ⟨rfl, a6, o6, lf6⟩ | ⟨rfl, q, l', o', hq, a6, ha6, o6⟩
    · have g4 := g3.put (idOf 218) (.Vint (ir 0)) rfl
      refine wp_if (v := Val.of_bool false) (b := false) (eval_tmp g4.head) (by simp [typeof]) ?_
      apply wp_skip
      apply wp_seq; apply wp_skip
      refine wp_set (v := .Vlong (lr (s ++ r).length)) (eval_bin (eval_tmp g4.tail.tail.tail.head) (eval_tmp g4.tail.tail.head) ?_) ?_
      · refine (rfl : _ = some (Common.Values.val.Vlong (Lib.Integers.Int64.add _ _))).trans ?_
        rw [lr_add, List.length_append]; rfl
      have hl : (s ++ r).length = s.length + r.length := List.length_append
      refine ⟨(2 ^ 63 - (s ++ r).length) + O.left m6, by omega, rfl, s ++ r, _, hs.snoc h a6, ?_, by omega, rfl, g4.tail.tail.tail.tail.put _ _ rfl, W6, er6, OO6, by rw [o6, hl, Nat.add_assoc]⟩
      simp only [O.app, O.nil, ht, a3, List.append_nil, List.nil_append]; rfl
    · refine wp_if (v := .Vint (ir (-1))) (b := true) (eval_tmp (temps_gss (idOf 218) _ _)) (by rfl) ?_
      obtain ⟨m4, f4, t4, e4, o4⟩ := leave W6
      refine wp_ret rfl (by simp only [Exec.evalExpr]; rfl) rfl ⟨m4, f4, t4, e4 ∘ er6, fun g hg => by rw [o4]; exact OO6 g hg, ⟨_, by rw [o4]; exact o6⟩, s, l, hs, .inr ⟨rfl, .inr ⟨r, q, l', h, hq, a6, ?_⟩⟩⟩
      simp only [O.app, O.nil, ht, a3, ha6, List.append_nil, List.nil_append, List.append_assoc, List.cons_append]
  · have hv : v3 = .Vlong (lr (-1)) := hbad.elim (·.1) (·.1)
    subst hv
    apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_if (v := Val.of_bool true) (b := true) ((neg rfl (by omega) (by omega)).trans (by rfl)) (by simp [typeof]) ?_
    apply wp_seq
    refine wp_calls O.errno (none _ (by decide)) (vargs := []) rfl rfl ?_
    rintro t4 v4 m4 ⟨rfl, rfl, rfl⟩
    have g3 := g2.put (idOf 217) (.Vptr O.err (ofs 0)) rfl
    have er : ∀ {x}, Mem.load .Mint32 m4 O.err (zOfInt (0 : Nat)) = some (.Vint x) →
        Exec.evalExpr ge e' (PTree.set (idOf 217) (.Vptr O.err (ofs 0)) le2) m4 (.Ecast (.Ebinop .Oeq (.Ederef (tmp 217 (tptr tint)) tint) (ci 4 tint) tint) tbool) = some (Val.of_bool (Lib.Integers.Int.eq x (ir 4))) := fun {x} hx => by
      refine eval_cast (v := Val.of_bool (Lib.Integers.Int.eq x (ir 4))) (eval_bin (v := .Vint x) ?_ (w := .Vint (ir 4)) (by simp only [Exec.evalExpr]) rfl) (of_boolT _)
      simp only [Exec.evalExpr, g3.head]; exact hx
    rcases hbad with ⟨-, he, a3, hleft⟩ | ⟨-, ⟨x, he, hx⟩, a3⟩
    · refine wp_set (v := .Vint (ir 1)) (er he) ?_
      have g4 := g3.put (idOf 216) (.Vint (ir 1)) rfl
      refine wp_if (v := Val.of_bool true) (b := true) (eval_tmp g4.head) (by simp [typeof]) ?_
      apply wp_continue
      refine ⟨(2 ^ 63 - s.length) + O.left m4, by omega, rfl, s, l, hs, ?_, hs63, rfl, g4.tail.tail.tail, W3, er3, OO3, O3⟩
      simp only [O.app, O.nil, ht, a3, List.append_nil, List.nil_append]
    · refine wp_set (v := .Vint (ir 0)) ((er he).trans (by rw [hx]; rfl)) ?_
      have g4 := g3.put (idOf 216) (.Vint (ir 0)) rfl
      refine wp_if (v := Val.of_bool false) (b := false) (eval_tmp g4.head) (by simp [typeof]) ?_
      apply wp_skip
      apply wp_seq; apply wp_seq; apply wp_skip
      refine wp_if (v := Val.of_bool true) (b := true) ((eval_bin (eval_tmp g4.tail.tail.head) ev0 (le0 (by omega) (by omega))).trans (by rfl)) (by simp [typeof]) ?_
      obtain ⟨m5, f5, t5, e5, o5⟩ := leave W3
      refine wp_ret rfl (i := ir (-1)) (eval_cast (eval_tmp g4.tail.tail.head) (by rfl)) rfl ⟨m5, f5, t5, e5 ∘ er3, fun g hg => by rw [o5]; exact OO3 g hg, ⟨_, by rw [o5]; exact O3⟩, s, l, hs, .inr ⟨rfl, .inl ?_⟩⟩
      simp only [O.app, O.nil, ht, a3, List.append_nil, List.nil_append]

#print axioms copy_ok'

end Homeros.Reader
