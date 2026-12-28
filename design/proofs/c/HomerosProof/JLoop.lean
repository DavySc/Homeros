import HomerosProof.JTail
import HomerosProof.BaseFn

/-! # `journal_base`: the text, a buffer at a time -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv} {f : function} {Q : Post} {e : env} {le : temp_env} {m m' : mem}

/-- The sum of a text is that of its parts in turn, when all but the last are whole blocks. -/
theorem sumText_append (H a b : List UInt8) (h : a.length % 32 = 0) : sumText H (a ++ b) = sumText (sumText H a) b := by
  by_cases ha : a = []
  · subst ha; rw [List.nil_append, show sumText H [] = H from by rw [sumText]; simp]
  · have hl : 0 < a.length := List.length_pos_iff.2 ha
    have h32 : 32 ≤ a.length := by omega
    have hb : blk (a ++ b) = blk a := by
      simp only [blk]
      rw [List.take_append_of_le_length h32, List.length_append, show 32 - (a.length + b.length) = 0 by omega, show 32 - a.length = 0 by omega]
    have h2 : sumText H a = sumText (lanes H (blk a) 4) (a.drop 32) := by rw [sumText, dite_eq_right ha]
    rw [h2, sumText, dite_eq_right (by simp [ha]), hb, List.drop_append_of_le_length h32, sumText_append _ _ b (by rw [List.length_drop]; omega)]
termination_by a.length
decreasing_by simp; omega

/-- `text_read` (stage 4): a part of the text goes to the buffer. -/
abbrev readFn (T : TextLib xi ge) : Prop := ∀ x t (p n : Nat) b (o : Nat), Calls xi ge (idOf 127) [tptr tT, tulong, tptr tschar, tulong] tulong
  { pre := fun args m => args = [.Vptr x (ofs 0), .Vlong (lr p), .Vptr b (ofs o), .Vlong (lr n)] ∧ T.Is m x t ∧ p + n ≤ t.length ∧ Room m b o n ∧ ¬ T.foot m x b ∧ o + n < 2 ^ 64
    post := fun _ m tr v m' => tr = E0 ∧ v = .Vlong (lr n) ∧ Wrote b o n m m' ∧ Held m' b o ((t.drop p).take n) }

theorem BE.text {O : Sys xi ge} {T : TextLib xi ge} {jb xb tx m₀ m₁ V} (B : BE O T f jb xb tx m₀ e m₁ V) (w : Only (BW O.toOs jb V) m₁ m) : T.Is m xb tx ∧ ∀ b, T.foot m xb b ↔ T.foot m₀ xb b := by
  refine T.keep B.is_ (Mem.unchanged_on_trans _ _ _ _ (Mem.unchanged_on_implies _ _ _ _ B.L.ent.only.rest fun _ _ _ _ h => h) (Mem.unchanged_on_implies _ _ _ _ w.rest fun b i h _ h' => ?_))
  obtain ⟨h1, h2, h3, h4⟩ := B.foot b h
  exact h'.elim (fun ⟨_, hx, h'⟩ => B.L.old h1 hx h'.symm) fun h' => h'.elim h2 fun h' => h'.elim h3 fun h' => h4 h'.1

abbrev POS := idOf 36
abbrev TX := idOf 33
abbrev KV := idOf 112
abbrev NV : ident := idOf 3
abbrev BV : ident := idOf 109
abbrev V1 : ident := idOf 148
abbrev bvE : expr := .Evar BV (tarray tschar 65536)
abbrev szB : expr := .Esizeof (tarray tschar 65536) tulong
abbrev leftE : expr := .Ebinop .Osub (.Evar NV tulong) (tmp 36 tulong) tulong
abbrev readS : statement := .Ssequence (.Ssequence (skip1 (.Sifthenelse (.Ebinop .Olt leftE szB tint) (skip1 (.Sset (idOf 226) (.Ecast leftE tulong))) (skip1 (.Sset (idOf 226) (.Ecast szB tulong)))))
  (.Scall (some (idOf 227)) (.Evar (idOf 127) (tfun [tptr tT, tulong, tptr tschar, tulong] tulong)) [tmp 33 (tptr tT), tmp 36 tulong, bvE, tmp 226 tulong])) (.Sset KV (tmp 227 tulong))
abbrev sumTS : statement := skip1 (.Scall none (.Evar (idOf 153) (tfun [tptr tulong, tptr tschar, tulong] .Tvoid)) [hvE, bvE, tmp 112 tulong])
abbrev loopS : statement := .Sloop (.Ssequence (skip1 (.Sifthenelse (.Ebinop .Olt (tmp 36 tulong) (.Evar NV tulong) tint) .Sskip .Sbreak))
  (.Ssequence readS (slot1 V1 (.Ecast bvE (tptr .Tvoid)) (tmp 112 tulong) (.Ssequence sumTS (appS 228 (addr V1 tV) 1 (skip1 (.Sset POS (.Ebinop .Oadd (tmp 36 tulong) (tmp 112 tulong) tulong)))))))) .Sskip

theorem iNV : (NV, tulong) ∈ bvs := by decide
theorem iBV : (BV, tarray tschar 65536) ∈ bvs := by decide
theorem iV1 : (V1, tV) ∈ bvs := by decide

theorem eval_vl {i : ident} {b : block} (h : PTree.get i e = some (b, tulong)) : Exec.evalExpr ge e le m (.Evar i tulong) = Mem.load .Mint64 m b (zOfInt (0 : Nat)) := by
  simp only [Exec.evalExpr, lval_var h]; rfl

/-- What a turn of the loop starts with: `k` bytes of the text are written, and summed in `h`. -/
structure BTurn {O : Sys xi ge} (T : TextLib xi ge) (jb xb : block) (tx : List UInt8) (m₁ : mem) (V : ident → block) (x : Jr) (l N : Nat) (s : BitVec 32) (q : List UInt8) (e : env)
    (R : trace → val → mem → Prop) (k : Nat) (t : trace) (le : temp_env) (m : mem) : Prop where
  le_ : k ≤ tx.length
  whole : k % 32 = 0 ∨ k = tx.length
  pos : PTree.get POS le = some (.Vlong (lr k))
  gx : PTree.get TX le = some (.Vptr xb (ofs 0))
  j : PTree.get JJ le = some (.Vptr jb (ofs 0))
  len : PTree.get LEN le = some (.Vlong (lr x.len))
  only : Only (BW O.toOs jb V) m₁ m
  own : ∃ d ms, Jown O.toOs m jb { x with len := l + k, dirty := d, ms := ms } ∧ (x.dirty = true → d = true)
  n : Held m (V NV) 0 (Homeros.le 8 tx.length)
  s : Held m (V S2) 0 (Homeros.le 4 s.toNat)
  h : Held m (V HV) 0 (sumText (List.replicate 32 0) (tx.take k))
  owe : Owe O.toOs jb x N m₁ V e (tx.drop k ++ q) fun t' => R (t ++ t')

theorem Only.of_unchanged {W : block → Z → Prop} (h : Mem.unchanged_on (fun b i => ¬ W b i ∧ Mem.valid_block m b) m m') (hp : ∀ b i k p, Mem.valid_block m b → Mem.perm m b i k p → Mem.perm m' b i k p) : Only W m m' :=
  ⟨Mem.unchanged_on_implies _ _ _ _ h fun _ _ h hv => ⟨h, hv⟩, fun b i k p h => hp b i k p (Mem.perm_valid_block _ _ _ _ _ h) h⟩

theorem wp_calls' {optid : Option ident} {id : ident} {S : FunSpec} {targs : List type} {tres : type} {al : List expr} {vargs : List val} (hn : Calls xi ge id targs tres S)
    (he : PTree.get id e = none) (hargs : Exec.evalExprlist ge e le m al targs = some vargs) (hpre : S.pre vargs m)
    (h : ∀ t v m', S.post vargs m t v m' → Q.normal t e (set_opttemp optid v le) m') : Wp xi ge f (.Scall optid (.Evar id (tfun targs tres)) al) Q e le m := by
  obtain ⟨b, fd, hsym, hfun, hty, hS⟩ := hn.ex
  refine wp_call (vf := .Vptr b Ptrofs.zero) (vargs := vargs) fd S hS rfl ?_ hargs hfun hty hpre h
  simp only [Exec.evalExpr, Exec.lvalOfVar, he, hsym]; rfl

theorem wp_loopS {O : Sys xi ge} {T : TextLib xi ge} {jb xb tx m₀ m₁ V} (B : BE O T f jb xb tx m₀ e m₁ V) (hr : readFn T) (hs : sumFn xi ge) {x : Jr} {N l : Nat} {s : BitVec 32} {q : List UInt8}
    (hsh : tx.length < 2 ^ 63) (I : BTurn (O := O) T jb xb tx m₁ V x l N s q e Q.ret 0 E0 le m)
    (hq : ∀ t le' m', BTurn (O := O) T jb xb tx m₁ V x l N s q e Q.ret tx.length t le' m' → Q.normal t e le' m') : Wp xi ge f loopS Q e le m := by
  have toW : ∀ {x o n b i}, x ∈ bvs → Span (V x.1) o n b i → BW O.toOs jb V b i := fun hx h => .inl ⟨_, hx, h.1⟩
  have ne : ∀ {x y}, x ∈ bvs → y ∈ bvs → x.1 ≠ y.1 → V x.1 ≠ V y.1 := fun hx hy h h' => h (B.L.inj _ hx _ hy h')
  have Gv : ∀ {m m' y o n} {z : Jr}, y ∈ bvs → Jown O.toOs m jb z → Wrote (V y.1) o n m m' → Jown O.toOs m' jb z := fun hy h w =>
    ⟨h.j.keep w fun _ _ hs => B.L.old B.vj hy hs.1.symm, h.room.keep w, h.js, h.je⟩
  have hsz : intOfZ (sizeof ge.genv_cenv tV) = 16 := by rw [B.hl.size]; rfl
  refine wp_loop (I := fun n t e' le' m' => e' = e ∧ ∃ k, n = tx.length - k ∧ BTurn (O := O) T jb xb tx m₁ V x l N s q e Q.ret k t le' m')
    (J := fun n t e' le' m' => e' = e ∧ ∃ k, tx.length - k < n ∧ BTurn (O := O) T jb xb tx m₁ V x l N s q e Q.ret k t le' m') ?_ ?_ (n := tx.length - 0) ⟨rfl, 0, rfl, I⟩
  case refine_2 =>
    rintro n t e' le' m' ⟨rfl, k, hk, I⟩
    apply wp_skip
    exact ⟨_, hk, rfl, k, rfl, by rw [append_E0]; exact I⟩
  rintro n t e' le1 m1 ⟨rfl, k, rfl, I⟩
  have ln : ∀ {m}, Held m (V NV) 0 (Homeros.le 8 tx.length) → Exec.evalExpr ge e' le1 m (.Evar NV tulong) = some (.Vlong (lr tx.length)) := fun h => by
    rw [eval_vl (B.L.get _ iNV), h.load64 (le_length _ _) rfl, num_le _ _ (by omega)]
  have hle := I.le_
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool (decide (k < tx.length))) (b := decide (k < tx.length)) (eval_bin (eval_tmp I.pos) (ln I.n) (by
      simp only [typeof, Exec.lt_ll]; rw [lr_ltu (by omega) (by omega)])) (by simp [typeof]) ?_
  by_cases hlt : k < tx.length
  case neg =>
    rw [decide_eq_false hlt]; apply wp_break
    obtain rfl : k = tx.length := by omega
    show Q.normal (t ++ E0) e' le1 m1
    rw [append_E0]; exact hq _ _ _ I
  rw [decide_eq_true hlt]; apply wp_skip
  have h32 : k % 32 = 0 := I.whole.resolve_right (by omega)
  -- how much
  let c := min (tx.length - k) 65536
  have el : Exec.evalExpr ge e' le1 m1 leftE = some (.Vlong (lr (tx.length - k : Nat))) := by
    refine eval_bin (ln I.n) (eval_tmp I.pos) ?_
    simp only [typeof, sub_ll, lr_sub]; rw [Int.ofNat_sub hle]
  apply wp_seq; apply wp_seq; apply wp_seq
  have count : Wp xi ge f (skip1 (.Sifthenelse (.Ebinop .Olt leftE szB tint) (skip1 (.Sset (idOf 226) (.Ecast leftE tulong))) (skip1 (.Sset (idOf 226) (.Ecast szB tulong)))))
      { normal := fun t e2 le2 m2 => t = E0 ∧ e2 = e' ∧ m2 = m1 ∧ le2 = PTree.set (idOf 226) (.Vlong (lr c)) le1 } e' le1 m1 := by
    apply wp_seq; apply wp_skip
    refine wp_if (v := Val.of_bool (decide (tx.length - k < 65536))) (b := decide (tx.length - k < 65536)) (eval_bin el (w := .Vlong (lr (65536 : Nat))) (by simp only [Exec.evalExpr]; rfl) (by
      simp only [typeof, Exec.lt_ll]; rw [lr_ltu (by omega) (by omega)])) (by simp [typeof]) ?_
    by_cases hc : tx.length - k < 65536
    · rw [decide_eq_true hc]
      apply wp_seq; apply wp_skip
      exact wp_set (eval_cast el rfl) ⟨rfl, rfl, rfl, by rw [show c = tx.length - k from Nat.min_eq_left (by omega)]⟩
    · rw [decide_eq_false hc]
      apply wp_seq; apply wp_skip
      exact wp_set (v := .Vlong (lr (65536 : Nat))) (eval_cast (v := .Vlong (lr (65536 : Nat))) (by simp only [Exec.evalExpr]; rfl) rfl) ⟨rfl, rfl, rfl, by rw [show c = 65536 from Nat.min_eq_right (by omega)]⟩
  refine wp_conseq ?_ (fun _ _ _ _ h => False.elim h) (fun _ _ _ _ h => False.elim h) (fun _ _ _ h => False.elim h) count
  rintro _ e2 _ m2 ⟨rfl, h1, h2, rfl⟩
  obtain rfl : e' = e2 := h1.symm
  obtain rfl : m1 = m2 := h2.symm
  have hc1 : 0 < c := Nat.lt_min.2 ⟨by omega, by decide⟩
  have hc2 : c ≤ tx.length - k := Nat.min_le_left _ _
  have hc3 : c ≤ 65536 := Nat.min_le_right _ _
  let p := (tx.drop k).take c
  have hp : p.length = c := by rw [List.length_take, List.length_drop]; omega
  have g2 : ∀ {i v}, PTree.get i le1 = some v → i ≠ idOf 226 → PTree.get i (PTree.set (idOf 226) (.Vlong (lr c)) le1) = some v := fun h hn => (temps_gso _ _ hn).trans h
  have g3 : PTree.get (idOf 226) (PTree.set (idOf 226) (.Vlong (lr c)) le1) = some (.Vlong (lr c)) := temps_gss _ _ _
  obtain ⟨hT, hF⟩ := B.text I.only
  have rB : ∀ {m}, Only (BW O.toOs jb V) m₁ m → Room m (V BV) 0 65536 := fun w => B.L.room w iBV rfl
  show Wp xi ge f _ _ e' (PTree.set (idOf 226) (Common.Values.val.Vlong (lr c)) le1) m1
  have gT := g2 I.gx (by decide); have gP := g2 I.pos (by decide); have gJ := g2 I.j (by decide); have gL := g2 I.len (by decide)
  revert g3 gT gP gJ gL
  generalize PTree.set (idOf 226) (Common.Values.val.Vlong (lr c)) le1 = le2
  intro g3 gT gP gJ gL
  -- the bytes
  refine wp_calls' (hr xb tx k c (V BV) 0) (B.L.none _ (by decide)) (argsC (eval_tmp gT) rfl (argsC (eval_tmp gP) rfl (argsC (eval_array (B.L.get _ iBV)) rfl (args1 (eval_tmp g3) rfl))))
    ⟨rfl, hT, by omega, fun i hi => rB I.only i ⟨hi.1, by have := hi.2; omega⟩, fun h => B.L.new _ iBV (B.foot _ ((hF _).1 h)).1, by omega⟩ ?_
  rintro _ _ m2 ⟨rfl, rfl, w2, hB2⟩
  refine wp_set (v := .Vlong (lr c)) (eval_tmp (temps_gss _ _ _)) ?_
  show Wp xi ge f _ _ e' (PTree.set KV (Common.Values.val.Vlong (lr c)) (PTree.set (idOf 227) (Common.Values.val.Vlong (lr c)) le2)) m2
  have g4 : ∀ {i v}, PTree.get i le2 = some v → i ≠ idOf 227 → i ≠ KV → PTree.get i (PTree.set KV (Common.Values.val.Vlong (lr c)) (PTree.set (idOf 227) (Common.Values.val.Vlong (lr c)) le2)) = some v := fun h h1 h2 =>
    (temps_gso _ _ h2).trans ((temps_gso _ _ h1).trans h)
  replace gT := g4 gT (by decide) (by decide); replace gP := g4 gP (by decide) (by decide); replace gJ := g4 gJ (by decide) (by decide); replace gL := g4 gL (by decide) (by decide)
  have gK : PTree.get KV (PTree.set KV (Common.Values.val.Vlong (lr c)) (PTree.set (idOf 227) (Common.Values.val.Vlong (lr c)) le2)) = some (.Vlong (lr c)) := temps_gss _ _ _
  clear g4 g3
  revert gK gT gP gJ gL
  generalize PTree.set KV (Common.Values.val.Vlong (lr c)) (PTree.set (idOf 227) (Common.Values.val.Vlong (lr c)) le2) = le3
  intro gT gP gJ gL gK
  obtain ⟨d, ms, G1, hdy⟩ := I.own
  have G2 := Gv iBV G1 w2
  have W2 : Only (BW O.toOs jb V) m₁ m2 := I.only.trans (w2.mono fun _ _ => toW iBV)
  have n2 := I.n.only w2 fun _ _ hs => ne iNV iBV (by decide) hs.1
  have s2 := I.s.only w2 fun _ _ hs => ne iS2 iBV (by decide) hs.1
  have h2 := I.h.only w2 fun _ _ hs => ne iHV iBV (by decide) hs.1
  -- the piece
  refine wp_slot1 B.hl (p := ⟨.Vptr (V BV) (ofs 0), p⟩) (B.L.get _ iV1) (B.L.room W2 iV1 hsz) (.inl ⟨_, _, rfl⟩) (eval_cast (eval_array (B.L.get _ iBV)) rfl) rfl
    (fun _ _ => ⟨eval_tmp gK, by rw [hp]; rfl⟩) fun m3 w3 sl3 => ?_
  have G3 := Gv iV1 G2 w3
  have W3 : Only (BW O.toOs jb V) m₁ m3 := W2.trans (w3.mono fun _ _ => toW iV1)
  have n3 := n2.only w3 fun _ _ hs => ne iNV iV1 (by decide) hs.1
  have s3 := s2.only w3 fun _ _ hs => ne iS2 iV1 (by decide) hs.1
  have h3 := h2.only w3 fun _ _ hs => ne iHV iV1 (by decide) hs.1
  have hB3 := hB2.only w3 fun _ _ hs => ne iBV iV1 (by decide) hs.1
  -- its sum
  have hHl : (sumText (List.replicate 32 0) (tx.take k)).length = 32 := sumText_length _ _ List.length_replicate
  apply wp_seq
  refine wp_calls (hs (V HV) 0 (V BV) 0 _ p) (B.L.none _ (by decide)) (argsC (eval_array (B.L.get _ iHV)) rfl (argsC (eval_array (B.L.get _ iBV)) rfl (args1 (eval_tmp gK) rfl)))
    ⟨by rw [hp], h3, hHl, hB3, B.L.room W3 iHV rfl, ne iHV iBV (by decide), valid_room (rB W3) (by omega), rfl, by omega, by omega⟩ ?_
  rintro _ v m4 ⟨rfl, h4, u4, p4⟩
  have w4 : Wrote (V HV) 0 32 m3 m4 := Only.of_unchanged u4 p4
  have hk' : (tx.take k).length = k := by rw [List.length_take]; omega
  rw [← sumText_append _ _ _ (by rw [hk']; exact h32), show tx.take k ++ p = tx.take (k + c) from (List.take_add ..).symm] at h4
  have G4 := Gv iHV G3 w4
  have W4 : Only (BW O.toOs jb V) m₁ m4 := W3.trans (w4.mono fun _ _ => toW iHV)
  have n4 := n3.only w4 fun _ _ hs => ne iNV iHV (by decide) hs.1
  have s4 := s3.only w4 fun _ _ hs => ne iS2 iHV (by decide) hs.1
  have hB4 := hB3.only w4 fun _ _ hs => ne iBV iHV (by decide) hs.1
  have sl4 := sl3.keep w4 fun _ _ hs => ne iV1 iHV (by decide) hs.1
  have c1 : cat [⟨.Vptr (V BV) (ofs 0), p⟩] = p := by simp [cat]
  have hd : tx.drop k = p ++ tx.drop (k + c) := by rw [← List.drop_drop]; exact (List.take_append_drop c _).symm
  -- it is written
  show Wp xi ge f _ _ e' le3 m4
  refine wp_part B (v := (V1, tV)) (q := tx.drop (k + c) ++ q) (r := 228) iV1 (by decide) gJ gL (by rfl) (eval_addr' (B.L.get _ iV1)) rfl W4 G4 hdy sl4
    (fun p' hp' => by rw [List.mem_singleton.1 hp']; exact ok_var hB4 (by omega)) (fun p' hp' => by rw [List.mem_singleton.1 hp']; exact B.loose iV1 iBV (by decide)) (B.L.room W4 iV1 hsz) (by dsimp only [List.length]; decide)
    (by rw [c1]; omega) (by rw [c1]; omega) (by rw [c1, ← List.append_assoc, ← hd]; exact I.owe) fun t2 m5 ms' v' w5 W5 J H' P => ?_
  rw [c1, hp, Nat.add_assoc] at J
  have aw : ∀ {y : ident × type} {o n}, y ∈ bvs → y.1 ≠ V1 → ∀ i, Within o n i → ¬ AW O.toOs jb (V V1) 0 1 (V y.1) i := fun hy hn i _ hh =>
    hh.elim (B.L.old B.vs hy) fun hh => hh.elim (B.L.old B.ve hy) fun hh => hh.elim (fun hh => ne hy iV1 hn hh.1) fun hh => B.L.old B.vj hy hh.1
  have g5 : ∀ {i v}, PTree.get i le3 = some v → i ≠ idOf 228 → PTree.get i (PTree.set (idOf 228) v' le3) = some v := fun h h1 => (temps_gso _ _ h1).trans h
  apply wp_seq; apply wp_skip
  refine wp_set (v := .Vlong (lr (k + c : Nat))) (eval_bin (eval_tmp (g5 gP (by decide))) (eval_tmp (g5 gK (by decide))) (by
    refine (rfl : _ = some (Common.Values.val.Vlong (Lib.Integers.Int64.add (lr k) (lr c)))).trans ?_; rw [lr_add]; rfl)) ?_
  have g6 : ∀ {i v}, PTree.get i le3 = some v → i ≠ idOf 228 → i ≠ POS → PTree.get i (PTree.set POS (.Vlong (lr (k + c : Nat))) (PTree.set (idOf 228) v' le3)) = some v := fun h h1 h2 => (temps_gso _ _ h2).trans (g5 h h1)
  refine ⟨rfl, k + c, by omega, ⟨by omega, ?_, temps_gss _ _ _, g6 gT (by decide) (by decide), g6 gJ (by decide) (by decide), g6 gL (by decide) (by decide), W5, ⟨_, _, J, fun _ => rfl⟩, n4.only w5 (aw iNV (by decide)), s4.only w5 (aw iS2 (by decide)),
    h4.only w5 (aw iHV (by decide)), ?_⟩⟩
  · by_cases hc : tx.length - k < 65536
    · exact .inr (by have : c = tx.length - k := Nat.min_eq_left (by omega); omega)
    · exact .inl (by have : c = 65536 := Nat.min_eq_right (by omega); omega)
  · have e : ∀ t' : trace, (t ++ (E0 ++ E0 ++ (E0 ++ E0 ++ E0 ++ (E0 ++ (t2 ++ (E0 ++ E0))))) ++ t' : trace) = t ++ (t2 ++ t') := fun t' => by simp only [append_E0, E0_append]; exact List.append_assoc t t2 t'
    show Owe _ _ _ _ _ _ _ _ fun t' => Q.ret (t ++ (E0 ++ E0 ++ (E0 ++ E0 ++ E0 ++ (E0 ++ (t2 ++ (E0 ++ E0))))) ++ t')
    simp only [e]
    simpa only [append_E0, E0_append, Post.after, seqPost] using H'

#print axioms wp_loopS

end Homeros.Reader
