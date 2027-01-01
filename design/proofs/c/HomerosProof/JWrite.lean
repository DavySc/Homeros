import HomerosProof.JLoop

/-! # `journal_base`: from the cut to the end -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv} {f : function} {Q : Post} {e : env} {le : temp_env} {m m' : mem}

abbrev HD : ident := idOf 191
theorem iHD : (HD, tarray tV 7) ∈ bvs := by decide
abbrev writeJ : statement := .Ssequence (skip1 (.Sset LEN (jf 17 tulong)))
  (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 227)) (.Evar (idOf 124) (tfun [tint, tlong] tint)) [jf 15 tint, .Ecast (tmp 17 tulong) tlong])) (.Sifthenelse (tmp 227 tint) (retS neg1) .Sskip))
    (appS 228 (.Evar HD (tarray tV 7)) 7 (.Ssequence (.Ssequence (skip1 (.Sset POS (.Ecast (ci 0 tint) tulong))) loopS) tailS)))

/-- All is ready to be written: `ps` the head's seven pieces. -/
structure Ready (O : Sys xi ge) (jb xb : block) (tx : List UInt8) (m₁ : mem) (V : ident → block) (x : Jr) (ps : List Pc) (le : temp_env) (m : mem) : Prop where
  gx : PTree.get TX le = some (.Vptr xb (ofs 0))
  gj : PTree.get JJ le = some (.Vptr jb (ofs 0))
  only : Only (BW O.toOs jb V) m₁ m
  own : Jown O.toOs m jb x
  slots : Slots m (V HD) ps
  seven : ps.length = 7
  size : 0 < (cat ps).length ∧ (cat ps).length < 2 ^ 63
  ok : ∀ m', Only (fun b _ => b = O.sig ∨ b = O.err) m m' → ∀ p ∈ ps, PcOk m' p
  loose : ∀ p ∈ ps, Loose (AW O.toOs jb (V HD) 0 ps.length) p
  n : Held m (V NV) 0 (Homeros.le 8 tx.length)
  s : Held m (V S2) 0 (Homeros.le 4 (sum0 (cat ps)).toNat)
  h : Held m (V HV) 0 (List.replicate 32 0)

/-- What comes after the head: the text, and the sum over the head and the text's own sum. -/
def restB (hd tx : List UInt8) : List UInt8 := tx ++ Homeros.le 4 (Hash.hash (sum0 hd) (sumText (List.replicate 32 0) tx)).toNat

theorem Owe.cast {O : Os xi ge} {jb x N m₁ V} {r r' : List UInt8} {R R' : trace → val → mem → Prop} (h : Owe O jb x N m₁ V e r R) (hr : r = r') (hR : ∀ t, R t = R' t) : Owe O jb x N m₁ V e r' R' := by
  obtain rfl : R = R' := funext hR
  exact hr ▸ h

theorem wp_write {O : Sys xi ge} {T : TextLib xi ge} {jb xb tx m₀ m₁ V} (B : BE O T f jb xb tx m₀ e m₁ V) (hr : readFn T) (hs : sumFn xi ge) (hh : hashFn xi ge) {x : Jr} {ps : List Pc}
    (hsh : tx.length < 2 ^ 63) (I : Ready O jb xb tx m₁ V x ps le m)
    (h0 : ∀ t m', Only (BW O.toOs jb V) m₁ m' → O.ops x.fd t = [] → Jown O.toOs m' jb x → ∃ m3, Mem.free_list m' (blocks_of_env ge e) = some m3 ∧ Q.ret t (.Vint (ir (-1))) m3)
    (h1 : ∀ t, O.ops x.fd t = [.cut x.len] → Owe O.toOs jb x (x.len + (cat ps ++ restB (cat ps) tx).length) m₁ V e (cat ps ++ restB (cat ps) tx) fun t' => Q.ret (t ++ t')) : Wp xi ge f writeJ Q e le m := by
  have ne : ∀ {x y}, x ∈ bvs → y ∈ bvs → x.1 ≠ y.1 → V x.1 ≠ V y.1 := fun hx hy h h' => h (B.L.inj _ hx _ hy h')
  have ej : ∀ {le1 m1}, PTree.get JJ le1 = some (.Vptr jb (ofs 0)) → Exec.evalExpr ge e le1 m1 jE = some (.Vptr jb (ofs 0)) := fun h => by simp only [Exec.evalExpr, h]; rfl
  have G := I.own
  apply wp_seq; apply wp_seq; apply wp_skip
  have hlen : Exec.evalExpr ge e le m (jf 17 tulong) = some (.Vlong (lr x.len)) := (eval_fld B.hj.len rfl (ej I.gj) rfl (by omega)).trans G.j.len
  refine wp_set hlen ?_
  have g1 : ∀ {i v}, PTree.get i le = some v → i ≠ LEN → PTree.get i (PTree.set LEN (.Vlong (lr x.len)) le) = some v := fun h h1 => (temps_gso _ _ h1).trans h
  have gJ := g1 I.gj (by decide); have gX := g1 I.gx (by decide)
  have gL : PTree.get LEN (PTree.set LEN (.Vlong (lr x.len)) le) = some (.Vlong (lr x.len)) := temps_gss _ _ _
  show Wp xi ge f _ _ e (PTree.set LEN (Common.Values.val.Vlong (lr x.len)) le) m
  clear g1
  revert gJ gX gL
  generalize PTree.set LEN (Common.Values.val.Vlong (lr x.len)) le = le1
  intro gJ gX gL
  apply wp_seq; apply wp_seq
  refine wp_calls (O.trunc x.fd x.len) (B.L.none _ (by decide)) (argsC ((eval_fld B.hj.fd rfl (ej gJ) rfl (by omega)).trans G.j.fd) rfl (args1 (v := .Vlong (lr x.len)) (eval_cast (eval_tmp gL) rfl) rfl)) rfl ?_
  rintro t v m1 ⟨w1, hops⟩
  have wsys : ∀ {m m'}, Only (fun b _ => b = O.sig ∨ b = O.err) m m' → Only (BW O.toOs jb V) m m' := fun h => h.mono fun _ _ h => h.elim (fun h => .inr (.inl h)) fun h => .inr (.inr (.inl h))
  have W1 := I.only.trans (wsys w1)
  have G1 := G.sys w1
  have sv : ∀ {y : ident × type} {o n}, y ∈ bvs → ∀ i, Within o n i → ¬ (V y.1 = O.sig ∨ V y.1 = O.err) := fun hy _ _ h => h.elim (B.L.old B.vs hy) (B.L.old B.ve hy)
  rcases hops with ⟨rfl, ho⟩ | ⟨rfl, ho⟩
  case inr =>
    refine wp_if (v := .Vint (ir (-1))) (b := true) (eval_tmp (got_call _ _ _)) ((rfl : _ = some (!Lib.Integers.Int.eq (ir (-1)) Lib.Integers.Int.zero)).trans (by decide +kernel)) ?_
    obtain ⟨m3, h3, h4⟩ := h0 t m1 W1 ho G1
    refine wp_ret (i := ir (-1)) B.ret (by simp only [Exec.evalExpr]; rfl) rfl ⟨m3, h3, ?_⟩
    simpa only [append_E0, E0_append, Post.after, seqPost] using h4
  refine wp_if (v := .Vint (ir 0)) (b := false) (eval_tmp (got_call _ _ _)) ((rfl : _ = some (!Lib.Integers.Int.eq (ir 0) Lib.Integers.Int.zero)).trans (by decide +kernel)) ?_
  apply wp_skip
  have g2 : ∀ {i v}, PTree.get i le1 = some v → i ≠ idOf 227 → PTree.get i (set_opttemp (some (idOf 227)) (.Vint (ir 0)) le1) = some v := fun h h1 => (temps_gso _ _ h1).trans h
  replace gJ := g2 gJ (by decide); replace gX := g2 gX (by decide); replace gL := g2 gL (by decide)
  show Wp xi ge f _ _ e (set_opttemp (some (idOf 227)) (Common.Values.val.Vint (ir 0)) le1) m1
  clear g2
  revert gJ gX gL
  generalize set_opttemp (some (idOf 227)) (Common.Values.val.Vint (ir 0)) le1 = le2
  intro gJ gX gL
  have hsz : intOfZ (sizeof ge.genv_cenv (tarray tV 7)) = 112 := by
    show intOfZ (ZArith.BinInt.Z.mul (sizeof ge.genv_cenv tV) _) = 112
    rw [B.hl.size]; rfl
  have h7 := I.seven
  have n1 := I.n.only w1 (sv iNV)
  have s1 := I.s.only w1 (sv iS2)
  have z1 := I.h.only w1 (sv iHV)
  have sl1 := I.slots.keep w1 (sv iHD)
  have H1 := h1 t ho
  refine wp_part B (v := (HD, tarray tV 7)) (l := x.len) (d := x.dirty) (ms := x.ms) (q := restB (cat ps) tx) (r := 228) (N := x.len + (cat ps ++ restB (cat ps) tx).length) iHD (by decide) gJ gL (by rw [h7]; rfl) (eval_array (B.L.get _ iHD)) rfl W1 G1 id sl1
    (I.ok m1 w1) I.loose (by rw [h7]; exact B.L.room W1 iHD hsz) (by omega) I.size.1 I.size.2 (by simpa only [append_E0, E0_append, Post.after, seqPost] using H1) fun t2 m2 ms v' w2 W2 J H2 P => ?_
  have aw : ∀ {y : ident × type} {o n}, y ∈ bvs → y.1 ≠ HD → ∀ i, Within o n i → ¬ AW O.toOs jb (V HD) 0 ps.length (V y.1) i := fun hy hn i _ hh =>
    hh.elim (B.L.old B.vs hy) fun hh => hh.elim (B.L.old B.ve hy) fun hh => hh.elim (fun hh => ne hy iHD hn hh.1) fun hh => B.L.old B.vj hy hh.1
  have g3 : ∀ {i v}, PTree.get i le2 = some v → i ≠ idOf 228 → i ≠ POS → PTree.get i (PTree.set POS (.Vlong (lr (0 : Nat))) (PTree.set (idOf 228) v' le2)) = some v := fun h h1 h2 => (temps_gso _ _ h2).trans ((temps_gso _ _ h1).trans h)
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (v := .Vlong (lr (0 : Nat))) (eval_cast (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]) cast0) ?_
  refine wp_loopS B hr hs (x := x) (l := x.len + (cat ps).length) (N := x.len + (cat ps ++ restB (cat ps) tx).length) (s := sum0 (cat ps)) (q := Homeros.le 4 (Hash.hash (sum0 (cat ps)) (sumText (List.replicate 32 0) tx)).toNat) hsh
    ⟨Nat.zero_le _, .inl rfl, temps_gss _ _ _, g3 gX (by decide) (by decide), g3 gJ (by decide) (by decide), g3 gL (by decide) (by decide), W2, ⟨_, _, J, fun _ => rfl⟩, n1.only w2 (aw iNV (by decide)), s1.only w2 (aw iS2 (by decide)), ?_, ?_⟩ fun t3 le3 m3 I3 => ?_
  · rw [List.take_zero, show sumText (List.replicate 32 0) [] = List.replicate 32 0 from by rw [sumText]; simp]; exact z1.only w2 (aw iHV (by decide))
  · exact H2.cast rfl fun t' => by simp only [append_E0, E0_append, Post.after, seqPost]
  obtain ⟨d, ms3, J3, hdy⟩ := I3.own
  have H3 := I3.owe
  have z3 := I3.h
  rw [List.take_length] at z3
  rw [List.drop_length, List.nil_append] at H3
  refine wp_tail B hh I3.j I3.len I3.only J3 hdy I3.s z3 (sumText_length _ _ List.length_replicate) (N := x.len + (cat ps ++ restB (cat ps) tx).length) ?_ ?_
  · simp only [restB, List.length_append, le_length]; omega
  · refine H3.cast rfl fun t' => ?_
    simp only [append_E0, E0_append, Post.after, seqPost]

#print axioms wp_write

end Homeros.Reader
