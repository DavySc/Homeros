import HomerosProof.JWrite

/-! # `journal_base`: the head -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv} {f : function} {Q : Post} {e : env} {le : temp_env} {m m' : mem}

abbrev PL : ident := idOf 160
abbrev FV : ident := idOf 161
abbrev MT : ident := idOf 162
abbrev ST : ident := idOf 163
theorem iPL : (PL, tulong) ∈ bvs := by decide
theorem iFV : (FV, tarray tulong 4) ∈ bvs := by decide
theorem iMT : (MT, tlong) ∈ bvs := by decide
theorem iST : (ST, tuint) ∈ bvs := by decide
abbrev MAG : List UInt8 := NAME ++ [2]
abbrev fvE : expr := .Evar FV (tarray tulong 4)
abbrev vd (a : expr) : expr := .Ecast a (tptr .Tvoid)
abbrev nameE : expr := jf 23 (tarray tschar 4096)
abbrev zeroJ (k : Int) : statement := skip1 (.Sassign (at_ hvE (ci k tint)) (ci 0 tint))
abbrev headS (rest : statement) : statement :=
  slotS HD (zOfInt 7) 0 (vd magicA) (ci 8 tint) (slotS HD (zOfInt 7) 1 (vd (addr PL tulong)) (ci 8 tint) (slotS HD (zOfInt 7) 2 (vd nameE) (.Evar PL tulong)
    (slotS HD (zOfInt 7) 3 (vd fvE) (.Esizeof (tarray tulong 4) tulong) (slotS HD (zOfInt 7) 4 (vd (addr MT tlong)) (ci 8 tint) (slotS HD (zOfInt 7) 5 (vd (addr ST tuint)) (ci 4 tint)
      (slotS HD (zOfInt 7) 6 (vd (addr NV tulong)) (ci 8 tint)
        (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 226)) (.Evar (idOf 152) (tfun [tuint, tptr tV, tint] tuint)) [ci (-2128831035) tuint, .Evar HD (tarray tV 7), ci 7 tint])) (.Sassign (.Evar S2 tuint) (tmp 226 tuint)))
          (.Ssequence (zeroJ 0) (.Ssequence (zeroJ 1) (.Ssequence (zeroJ 2) (.Ssequence (zeroJ 3) rest)))))))))))

/-- The head's pieces. -/
abbrev hps (V : ident → block) (g jb : block) (p F : List UInt8) (mt st n : Nat) : List Pc :=
  [⟨.Vptr g (ofs 0), MAG⟩, ⟨.Vptr (V PL) (ofs 0), Homeros.le 8 p.length⟩, ⟨.Vptr jb (ofs 4136), p⟩, ⟨.Vptr (V FV) (ofs 0), F⟩, ⟨.Vptr (V MT) (ofs 0), Homeros.le 8 mt⟩,
    ⟨.Vptr (V ST) (ofs 0), Homeros.le 4 st⟩, ⟨.Vptr (V NV) (ofs 0), Homeros.le 8 n⟩]

/-- The magic number and the file's name, before the function starts. -/
structure Names (O : Os xi ge) (ge : genv) (m₀ : mem) (g jb : block) (p y : List UInt8) : Prop where
  sym : Genv.find_symbol ge.genv_genv jr.id.MAGIC = some g
  mag : Held m₀ g 0 MAG
  gs : g ≠ O.sig
  ge_ : g ≠ O.err
  gj : g ≠ jb
  name : Held m₀ jb 4136 (p ++ 0 :: y)
  str : 0 ∉ p
  short : p.length < 4096
  fld : Fld ge tJ (idOf 23) 4136

theorem wp_jhead {O : Sys xi ge} {T : TextLib xi ge} {jb xb tx m₀ m₁ V} (B : BE O T f jb xb tx m₀ e m₁ V) (hs : sumsFn xi ge) {x : Jr} {g : block} {p y F : List UInt8} {mt st : Nat} {rest : statement}
    (M : Names O.toOs ge m₀ g jb p y) (hF : F.length = 32) (gx : PTree.get TX le = some (.Vptr xb (ofs 0))) (gJ : PTree.get JJ le = some (.Vptr jb (ofs 0))) (W0 : Only (BW O.toOs jb V) m₁ m) (G : Jown O.toOs m jb x)
    (hPL : Held m (V PL) 0 (Homeros.le 8 p.length)) (hFV : Held m (V FV) 0 F) (hMT : Held m (V MT) 0 (Homeros.le 8 mt)) (hST : Held m (V ST) 0 (Homeros.le 4 st)) (hNV : Held m (V NV) 0 (Homeros.le 8 tx.length))
    (hq : ∀ le' m', Ready O jb xb tx m₁ V x (hps V g jb p F mt st tx.length) le' m' → Wp xi ge f rest Q e le' m') : Wp xi ge f (headS rest) Q e le m := by
  have toW : ∀ {x o n b i}, x ∈ bvs → Span (V x.1) o n b i → BW O.toOs jb V b i := fun hx h => .inl ⟨_, hx, h.1⟩
  have ne : ∀ {x y}, x ∈ bvs → y ∈ bvs → x.1 ≠ y.1 → V x.1 ≠ V y.1 := fun hx hy h h' => h (B.L.inj _ hx _ hy h')
  have Gv : ∀ {m m' y o n} {z : Jr}, y ∈ bvs → Jown O.toOs m jb z → Wrote (V y.1) o n m m' → Jown O.toOs m' jb z := fun hy h w =>
    ⟨h.j.keep w fun _ _ hs => B.L.old B.vj hy hs.1.symm, h.room.keep w, h.js, h.je⟩
  have ej : ∀ {m1}, Exec.evalExpr ge e le m1 jE = some (.Vptr jb (ofs 0)) := by intro m1; simp only [Exec.evalExpr, gJ]; rfl
  have hsz : intOfZ (sizeof ge.genv_cenv (tarray tV 7)) = 112 := by
    show intOfZ (ZArith.BinInt.Z.mul (sizeof ge.genv_cenv tV) _) = 112
    rw [B.hl.size]; rfl
  have vg : Mem.valid_block m₀ g := M.mag.valid (by decide)
  have hv := B.L.get _ iHD
  have rv : ∀ {m}, Only (BW O.toOs jb V) m₁ m → Room m (V HD) 0 (16 * 7) := fun w => B.L.room w iHD hsz
  have wv : ∀ {m m'}, Only (BW O.toOs jb V) m₁ m → Wrote (V HD) 0 (16 * 7) m m' → Only (BW O.toOs jb V) m₁ m' := fun w w' => w.trans (w'.mono fun _ _ => toW iHD)
  have hshort := M.short
  have c8 : ∀ {m}, Exec.evalExpr ge e le m (ci 8 tint) = some (.Vint (ir 8)) := fun {m} => by simp only [Exec.evalExpr]
  have c4 : ∀ {m}, Exec.evalExpr ge e le m (ci 4 tint) = some (.Vint (ir 4)) := fun {m} => by simp only [Exec.evalExpr]
  refine wp_slot B.hl (K := 7) (p := ⟨.Vptr g (ofs 0), MAG⟩) hv (Slots.nil _ _) rfl (by omega) (by omega) (rv W0) (.inl ⟨_, _, rfl⟩)
    (eval_cast (v := .Vptr g (ofs 0)) (by simp only [Exec.evalExpr, Exec.lvalOfVar, B.L.none jr.id.MAGIC (by decide), M.sym]; rfl) rfl) rfl (fun _ _ => ⟨c8, rfl⟩) fun m1 w1 s1 => ?_
  have W1 := wv W0 w1
  refine wp_slot B.hl (K := 7) (p := ⟨.Vptr (V PL) (ofs 0), Homeros.le 8 p.length⟩) hv s1 rfl (by omega) (by omega) (rv W1) (.inl ⟨_, _, rfl⟩) (eval_cast (eval_addr' (B.L.get _ iPL)) rfl) rfl (fun _ _ => ⟨c8, rfl⟩) fun m2 w2 s2 => ?_
  have W2 := wv W1 w2
  refine wp_slot B.hl (K := 7) (p := ⟨.Vptr jb (ofs 4136), p⟩) (w2 := .Vlong (lr p.length)) hv s2 rfl (by omega) (by omega) (rv W2) (.inl ⟨_, _, rfl⟩) (eval_cast (eval_fldA M.fld rfl ej) rfl) rfl (fun m' w' => ⟨?_, rfl⟩) fun m3 w3 s3 => ?_
  · have h := ((hPL.only w1 fun _ _ hs => ne iPL iHD (by decide) hs.1).only w2 fun _ _ hs => ne iPL iHD (by decide) hs.1).only w' fun _ _ hs => ne iPL iHD (by decide) hs.1
    rw [eval_vl (B.L.get _ iPL), h.load64 (le_length _ _) rfl, num_le _ _ (by omega)]
  have W3 := wv W2 w3
  refine wp_slot B.hl (K := 7) (p := ⟨.Vptr (V FV) (ofs 0), F⟩) hv s3 rfl (by omega) (by omega) (rv W3) (.inl ⟨_, _, rfl⟩) (eval_cast (eval_array (B.L.get _ iFV)) rfl) rfl
    (fun _ _ => ⟨by simp only [Exec.evalExpr]; rfl, by show _ = some (Common.Values.val.Vlong (lr F.length)); rw [hF]; rfl⟩) fun m4 w4 s4 => ?_
  have W4 := wv W3 w4
  refine wp_slot B.hl (K := 7) (p := ⟨.Vptr (V MT) (ofs 0), Homeros.le 8 mt⟩) hv s4 rfl (by omega) (by omega) (rv W4) (.inl ⟨_, _, rfl⟩) (eval_cast (eval_addr' (B.L.get _ iMT)) rfl) rfl (fun _ _ => ⟨c8, rfl⟩) fun m5 w5 s5 => ?_
  have W5 := wv W4 w5
  refine wp_slot B.hl (K := 7) (p := ⟨.Vptr (V ST) (ofs 0), Homeros.le 4 st⟩) hv s5 rfl (by omega) (by omega) (rv W5) (.inl ⟨_, _, rfl⟩) (eval_cast (eval_addr' (B.L.get _ iST)) rfl) rfl (fun _ _ => ⟨c4, rfl⟩) fun m6 w6 s6 => ?_
  have W6 := wv W5 w6
  refine wp_slot B.hl (K := 7) (p := ⟨.Vptr (V NV) (ofs 0), Homeros.le 8 tx.length⟩) hv s6 rfl (by omega) (by omega) (rv W6) (.inl ⟨_, _, rfl⟩) (eval_cast (eval_addr' (B.L.get _ iNV)) rfl) rfl (fun _ _ => ⟨c8, rfl⟩) fun m7 w7 s7 => ?_
  have W7 := wv W6 w7
  have w07 : Only (Span (V HD) 0 (16 * 7)) m m7 := w1.trans (w2.trans (w3.trans (w4.trans (w5.trans (w6.trans w7)))))
  have s7 : Slots m7 (V HD) (hps V g jb p F mt st tx.length) := s7
  have keep : ∀ {z : ident × type} {s}, z ∈ bvs → z.1 ≠ HD → Held m (V z.1) 0 s → Held m7 (V z.1) 0 s := fun hz hn h => h.only w07 fun _ _ hs => ne hz iHD hn hs.1
  have k1 := keep iPL (by decide) hPL; have k3 := keep iFV (by decide) hFV; have k4 := keep iMT (by decide) hMT; have k5 := keep iST (by decide) hST; have k6 := keep iNV (by decide) hNV
  -- the pieces are good wherever only the system, the sum and the text's sum were written
  have good : ∀ m', Only (BW O.toOs jb V) m₁ m' → Only (fun b _ => b = O.sig ∨ b = O.err ∨ b = V S2 ∨ b = V HV) m7 m' → ∀ q ∈ hps V g jb p F mt st tx.length, PcOk m' q := fun m' w wl => by
    have kp : ∀ {z : ident × type} {s}, z ∈ bvs → z.1 ≠ S2 → z.1 ≠ HV → Held m7 (V z.1) 0 s → Held m' (V z.1) 0 s := fun hz h1 h2 h => h.only wl fun _ _ hs =>
      hs.elim (B.L.old B.vs hz) fun hs => hs.elim (B.L.old B.ve hz) fun hs => hs.elim (ne hz iS2 h1) (ne hz iHV h2)
    intro q hq
    simp only [List.mem_cons, List.not_mem_nil, or_false] at hq
    rcases hq with rfl | rfl | rfl | rfl | rfl | rfl | rfl
    · exact ok_var (B.L.held w M.mag vg fun _ _ h => h.elim M.gs fun h => h.elim M.ge_ fun h => M.gj h.1) (by decide)
    · exact ok_var (kp iPL (by decide) (by decide) k1) (by rw [le_length]; decide)
    · refine ⟨.inl ⟨_, _, rfl⟩, by dsimp only; omega, .inr ⟨_, _, rfl, B.L.held w M.name.split.1 B.vj fun i hi h => ?_, by dsimp only; omega⟩⟩
      exact h.elim G.js fun h => h.elim G.je fun h => by have := h.2.2; have := hi.1; omega
    · exact ok_var (kp iFV (by decide) (by decide) k3) (by rw [hF]; decide)
    · exact ok_var (kp iMT (by decide) (by decide) k4) (by rw [le_length]; decide)
    · exact ok_var (kp iST (by decide) (by decide) k5) (by rw [le_length]; decide)
    · exact ok_var (kp iNV (by decide) (by decide) k6) (by rw [le_length]; decide)
  generalize hps_eq : hps V g jb p F mt st tx.length = ps at *
  have h7 : ps.length = 7 := by rw [← hps_eq]; rfl
  -- the sum
  apply wp_seq; apply wp_seq
  refine wp_calls (hs (V HD) 0 ps [] 2166136261#32) (B.L.none _ (by decide)) (vargs := [.Vint (Hash.ofBV 2166136261#32), .Vptr (V HD) (ofs 0), .Vint (ir ps.length)])
    (argsC (v := .Vint (ir (-2128831035))) (by simp only [Exec.evalExpr]) ((rfl : _ = some (Common.Values.val.Vint (ir (-2128831035)))).trans (by rw [show ir (-2128831035) = Hash.ofBV 2166136261#32 from by decide +kernel])) (argsC (eval_array hv) rfl (args1 (v := .Vint (ir 7)) (by simp only [Exec.evalExpr]) (by rw [h7]; rfl))))
    ⟨rfl, by rw [List.append_nil]; exact s7.vec (good _ W7 (Only.refl _ _)) (by omega)⟩ ?_
  rintro _ _ m7' ⟨rfl, hm, rfl⟩
  obtain rfl : m7 = m7' := hm.symm
  refine wp_vset (n := 4) (v := .Vint (Hash.ofBV (sum0 (cat ps)))) (B.L.get _ iS2) rfl rfl (B.L.room W7 iS2 rfl) (eval_tmp (got_call _ _ _)) rfl fun m8 w8 h8 => ?_
  have W8 := W7.trans (w8.mono fun _ _ => toW iS2)
  have hS := Held.of_store32 (sum0 (cat ps)).isLt h8
  have g1 : ∀ {i v}, PTree.get i le = some v → i ≠ idOf 226 → PTree.get i (set_opttemp (some (idOf 226)) (.Vint (Hash.ofBV (sum0 (cat ps)))) le) = some v := fun h h1 => (temps_gso _ _ h1).trans h
  have rH : ∀ {m}, Only (BW O.toOs jb V) m₁ m → Room m (V HV) 0 (8 * 4) := fun w => B.L.room w iHV rfl
  apply wp_seq
  refine wp_put64 (k := 0) (K := 4) (n := 0) (w := .Vint (ir 0)) (B.L.get _ iHV) (by omega) (by omega) (rH W8) (by simp only [Exec.evalExpr]) cast0 (by omega) fun m9 w9 h9 => ?_
  have W9 := W8.trans (w9.mono fun _ _ => toW iHV)
  apply wp_seq
  refine wp_put64 (k := 1) (K := 4) (n := 0) (w := .Vint (ir 0)) (B.L.get _ iHV) (by omega) (by omega) (rH W9) (by simp only [Exec.evalExpr]) cast0 (by omega) fun m10 w10 h10 => ?_
  have W10 := W9.trans (w10.mono fun _ _ => toW iHV)
  apply wp_seq
  refine wp_put64 (k := 2) (K := 4) (n := 0) (w := .Vint (ir 0)) (B.L.get _ iHV) (by omega) (by omega) (rH W10) (by simp only [Exec.evalExpr]) cast0 (by omega) fun m11 w11 h11 => ?_
  have W11 := W10.trans (w11.mono fun _ _ => toW iHV)
  apply wp_seq
  refine wp_put64 (k := 3) (K := 4) (n := 0) (w := .Vint (ir 0)) (B.L.get _ iHV) (by omega) (by omega) (rH W11) (by simp only [Exec.evalExpr]) cast0 (by omega) fun m12 w12 h12 => ?_
  have W12 := W11.trans (w12.mono fun _ _ => toW iHV)
  have wz : Only (fun b _ => b = V HV) m8 m12 := (w9.mono fun _ _ h => h.1).trans ((w10.mono fun _ _ h => h.1).trans ((w11.mono fun _ _ h => h.1).trans (w12.mono fun _ _ h => h.1)))
  have hz : Held m12 (V HV) 0 (List.replicate 32 0) := by
    have h : Held m12 (V HV) 0 (Homeros.le 8 0 ++ (Homeros.le 8 0 ++ (Homeros.le 8 0 ++ Homeros.le 8 0))) := by
      refine Held.append (((h9.only w10 fun i hi hs => ?_).only w11 fun i hi hs => ?_).only w12 fun i hi hs => ?_) (Held.append ((h10.only w11 fun i hi hs => ?_).only w12 fun i hi hs => ?_) (Held.append (h11.only w12 fun i hi hs => ?_) h12))
      all_goals (have := hi.1; have := hi.2; have := hs.2.1; have := hs.2.2; simp only [le_length] at *; omega)
    exact h
  refine hq _ m12 ⟨g1 gx (by decide), g1 gJ (by decide), W12, Gv iHV (Gv iHV (Gv iHV (Gv iHV (Gv iS2 (Gv iHD G w07) w8) w9) w10) w11) w12, (s7.keep w8 fun _ _ hs => ne iHD iS2 (by decide) hs.1).keep wz fun _ _ hs => ne iHD iHV (by decide) hs, h7, ?_, fun m' w => ?_, ?_,
    (k6.only w8 fun _ _ hs => ne iNV iS2 (by decide) hs.1).only wz fun _ _ hs => ne iNV iHV (by decide) hs, hS.only wz fun _ _ hs => ne iS2 iHV (by decide) hs, hz⟩
  · rw [← hps_eq]
    simp only [cat, List.map_cons, List.map_nil, List.flatten_cons, List.flatten_nil, List.length_append, le_length, hF, List.length_nil]
    rw [show NAME.length + [(2 : UInt8)].length = 8 from rfl]; omega
  · refine good m' (W12.trans (w.mono fun _ _ h => .inr (h.elim .inl fun h => .inr (.inl h)))) ((w8.mono fun _ _ h => .inr (.inr (.inl h.1))).trans ((wz.mono fun _ _ h => .inr (.inr (.inr h))).trans (w.mono fun _ _ h => h.elim .inl fun h => .inr (.inl h))))
  · intro q hq
    rw [← hps_eq] at hq
    simp only [List.mem_cons, List.not_mem_nil, or_false] at hq
    rcases hq with rfl | rfl | rfl | rfl | rfl | rfl | rfl
    · intro b o h _ i _ hh
      simp only [Common.Values.val.Vptr.injEq] at h
      obtain ⟨rfl, -⟩ := h
      exact hh.elim M.gs fun hh => hh.elim M.ge_ fun hh => hh.elim (fun hh => B.L.old vg iHD hh.1.symm) fun hh => M.gj hh.1
    · exact B.loose iHD iPL (by decide)
    · intro b o h h2 i hi hh
      simp only [Common.Values.val.Vptr.injEq] at h
      obtain ⟨rfl, h⟩ := h
      have hi1 := hi.1; have hi2 := hi.2
      dsimp only at h2 hi2
      have he := congrArg (fun z => intOfZ (Ptrofs.unsigned z)) h
      simp only [unsigned_ofs (show 4136 < 2 ^ 64 by decide), unsigned_ofs (show o < 2 ^ 64 by omega), intOfZ_zOfInt] at he
      exact hh.elim G.js fun hh => hh.elim G.je fun hh => hh.elim (fun hh => B.L.old B.vj iHD hh.1.symm) fun hh => by have := hh.2.2; omega
    · exact B.loose iHD iFV (by decide)
    · exact B.loose iHD iMT (by decide)
    · exact B.loose iHD iST (by decide)
    · exact B.loose iHD iNV (by decide)

#print axioms wp_jhead

end Homeros.Reader
