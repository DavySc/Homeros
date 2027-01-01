import HomerosProof.Loop

/-! # `replay` meets its contract -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

section
variable {xi : ExternalCalls} {ge : genv} {f : function} {Q : Post} {e : env} {le : temp_env} {m₀ m : mem} {P : Pl} {T : TextLib xi ge} {s fn : List UInt8} {g : Option Got} {k : Nat}

/-- `*end` holds the length of what was read. -/
abbrev EndIs (m : mem) (P : Pl) (g : Option Got) (k : Nat) : Prop := g ≠ none → Mem.load .Mint64 m P.z (zOfInt P.zo) = some (.Vlong (lr k))

/-- Returning `i`: the variables can be freed, and the rest is as `Fin'` says. -/
abbrev Out4 (T : TextLib xi ge) (m₀ : mem) (P : Pl) (s fn : List UInt8) (ge' : genv) (e : env) (Q : Post) : Prop :=
  ∀ i m, (∀ b n, (b, n) ∈ [(P.r, 24), (P.e, 24), (P.st, 4), (P.s, 4)] → Own m b (zOfInt (n : Nat))) → Fin' T (P.New m₀) m₀ P s fn i m → Rets ge' e Q i m

/-- The edit in the loop's round. -/
theorem wp_edit (H : Places P m₀ s fn) (V : Mine4 P m₀) (K : TextMake T) (hf : f.fn_return = tint) (hl : Layout ge) (ht : takeFn xi ge) (hh : hashFn xi ge)
    (hv : Locals e P.r P.e P.st P.s) {g : Got} (I : Inv T m₀ m P s fn (some g) k) (hz : EndIs m P (some g) k) (hb : isB (some g) (s.drop k) = false)
    (gT : PTree.get TP le = some (.Vptr P.t (ofs P.to))) (gU : PTree.get jr.id.state le = some (.Vptr P.u (ofs P.uo))) (hR : Out4 T m₀ P s fn ge e Q)
    (hq : ∀ le' m' g' k', Params le le' → k < k' → Inv T m₀ m' P s fn (some g') k' → Q.normal E0 e le' m') : Wp xi ge f editS Q e le m := by
  have O := H.olds
  have valid := fun {b} (h : Mem.valid_block m₀ b) => I.thru.valid h
  have no := fun {b} (h : Mem.valid_block m₀ b) (ho : P.ours b) => V.new b ho h
  obtain ⟨x, h1, h2, h3, h4, h5⟩ := I.shows
  have own := fun b (n : Nat) hb => (I.own b n hb).room (n := n) (intOfZ_zOfInt _)
  have hA : Apart (P.blk x) := ⟨V.er, V.tr, V.sr, V.te, V.se, V.st, no O.j, no O.t, no O.u, H.j.2.2, H.tu, H.ua, H.uf, H.tf⟩
  have hO : ∀ {W} {m'}, Thru (fun b => T.foot m x b) W m m' → (∀ b i, Mem.valid_block m₀ b → W b i → P.W b i) → Thru (fun _ => False) P.W m₀ m' := fun h hW =>
    I.thru.trans' h (fun b hv hb => (h3 b hb).1 hv) hW
  have moved : ∀ {m'}, Moved T (P.blk x) m m' → Thru (fun b => T.foot m x b) (fun b i => P.ours b ∨ Span P.u P.uo 4 b i) m m' := fun h =>
    ⟨Mem.unchanged_on_implies _ _ _ _ h.rest fun b i hb _ => ⟨hb.1, fun h => hb.2.2 (.inl h), hb.2.1, fun h => hb.2.2 (.inr h)⟩, h.perm⟩
  have mW : ∀ b i, Mem.valid_block m₀ b → P.ours b ∨ Span P.u P.uo 4 b i → P.W b i := fun b i hv h => h.elim (fun h => absurd h (no hv)) fun h => .inr (.inr (.inl (.inr (.inr h))))
  have hown : ∀ b, T.foot m x b → ¬ P.ours b := fun b h => (h3 b h).2
  have grown : ∀ {m'}, Moved T (P.blk x) m m' → ∀ b, T.foot m' x b → P.New m₀ b := fun h b hb => (h.grown b hb).elim (h3 b) fun hn => ⟨fun h => hn (valid h), fun h => hn (I.oursValid h)⟩
  have nf : ∀ {b}, Mem.valid_block m₀ b → ¬ T.foot m x b := fun hv h => (h3 _ h).1 hv
  refine edit_ok (B := P.blk x) (t := g.text) T hf hl ht hh hv hA ⟨I.rd, own P.e 24 (by simp), own P.st 4 (by simp), own P.s 4 (by simp), I.thru.room H.ru O.u id, h1, h2, ?_⟩ gT gU ?_ ?_ ?_
  · rintro b (h | rfl | rfl | rfl) hf
    · exact hown b hf h
    · exact nf O.j hf
    · exact nf O.t hf
    · exact nf O.u hf
  · intro m' hne hu
    have hu' := hu.thru
    refine hR 0 m' (I.ownAll hu' fun _ h => h.elim) (.stop I.path (by unfold Stuck; rw [hb]; intro g₀ hg; cases hg; exact hne) (I.file.keep hu' id fun _ _ => no O.fb)
      (I.shows.keep K hu' (fun b _ hN => hN.2) (valid O.t) (valid O.i) (valid O.u) (fun _ => no O.t) (fun _ => no O.i) fun _ => no O.u)
      (fun hg => load_keep (hz hg) hu'.rest fun _ => ⟨valid O.z, id, no O.z⟩) (I.thru.trans' hu' (fun _ _ => id) fun b i hv h => absurd h (no hv)))
  · intro m' hE hM ⟨t', ht'⟩
    refine hR (-1) m' (I.ownAll (moved hM) hown) (.memory I.path (.edit hb hE) (.inr ⟨x, t', ?_, ht', grown hM⟩) (hO (moved hM) mW))
    exact load_keep h1 (moved hM).rest fun _ => ⟨valid O.t, nf O.t, fun h => h.elim (no O.t) fun h => H.tu h.1⟩
  · intro le' m' hE hp hM hH hst
    refine hq le' m' _ (k + (28 + eLen (s.drop k) + 4)) hp (by omega) ⟨.turn I.path (.edit hb hE), ?_, I.ownAll (moved hM) hown, ?_, ⟨x, hH.tp, hH.text, grown hM, fun y hy => ?_, hst⟩, hO (moved hM) mW⟩
    · rw [← List.drop_drop, ← Nat.add_assoc]; exact hH.rd
    · exact I.file.keep (moved hM) (nf O.fb) fun i _ h => h.elim (no O.fb) fun h => H.fbD.2.2 h.1
    · exact load_keep (h4 y hy) (moved hM).rest fun _ => ⟨valid O.i, nf O.i, fun h => h.elim (no O.i) fun h => H.iu h.1⟩

/-- One round. -/
theorem wp_round (H : Places P m₀ s fn) (V : Mine4 P m₀) (K : TextMake T) (hf : f.fn_return = tint) (G : Glob xi ge P.err P.g) (hbase : baseFn T P.err P.g)
    (hv : Locals e P.r P.e P.st P.s) (I : Inv T m₀ m P s fn g k) (hz : EndIs m P g k)
    (gT : PTree.get TP le = some (.Vptr P.t (ofs P.to))) (gU : PTree.get jr.id.state le = some (.Vptr P.u (ofs P.uo))) (gF : PTree.get jr.id.file le = some (.Vptr P.fb (ofs P.fo)))
    (gI : PTree.get jr.id.id le = some (.Vptr P.i (ofs P.io))) (hR : Out4 T m₀ P s fn ge e Q)
    (hq : ∀ le' m' g' k', Params le le' → k < k' → Inv T m₀ m' P s fn (some g') k' → Q.normal E0 e le' m')
    (hc : ∀ le' m' g' k', Params le le' → k < k' → Inv T m₀ m' P s fn (some g') k' → Q.cont E0 e le' m') :
    Wp xi ge f (.Ssequence (.Ssequence .Sskip .Sskip) (.Ssequence isBase editS)) Q e le m := by
  obtain ⟨p, F, hB, hF⟩ := I.before H V
  apply wp_seq; apply wp_seq; apply wp_skip; apply wp_skip
  apply wp_seq
  refine wp_isB K G.lay G.cmp G.magic hv H I hB.magic gT fun le1 p1 g1 => ?_
  refine wp_if (v := Val.of_bool (isB g (s.drop k))) (b := isB g (s.drop k)) (eval_tmp g1) (by simp [typeof]) ?_
  cases hb : isB g (s.drop k) with
  | false =>
    refine wp_skip ?_
    cases g with
    | none => simp [isB] at hb
    | some g₀ =>
      refine wp_edit H V K hf G.lay G.take G.hash hv I hz hb ((p1 _ (by decide)).trans gT) ((p1 _ (by decide)).trans gU) (fun i m ho hF => hR i m ho hF) fun le' m' g' k' hp hk hI => hq le' m' g' k' ?_ hk hI
      exact fun j hj => (hp j hj).trans (p1 j hj)
  | true =>
    apply wp_seq; apply wp_seq
    refine wp_calls (hbase P.out P.dst P.fb P.fo (P.jo + k) (s.drop k) (nameOf fn g) p F rfl rfl) (hv.none _ (by decide))
      (argsC (v := .Vptr P.r (ofs 0)) (eval_addr hv.r) rfl (argsC (eval_tmp ((p1 _ (by decide)).trans gF)) rfl (argsC (eval_tmp ((p1 _ (by decide)).trans gT)) rfl
        (argsC (eval_tmp ((p1 _ (by decide)).trans gU)) rfl (args1 (eval_tmp ((p1 _ (by decide)).trans gI)) rfl))))) ⟨rfl, hB⟩ ?_
    rintro tr v m' ⟨rfl, i, rfl, hA⟩
    obtain ⟨ho, hr⟩ := I.after H V K hb hz hF hA
    refine wp_set (eval_tmp (temps_gss _ _ _)) ?_
    have p2 : Params le (PTree.set jr.id.k (.Vint (ir i)) (set_opttemp (some (idOf 224)) (.Vint (ir i)) le1)) := (p1.set _ (by decide)).set _ (by decide)
    have gk : PTree.get jr.id.k (PTree.set jr.id.k (.Vint (ir i)) (set_opttemp (some (idOf 224)) (.Vint (ir i)) le1)) = some (.Vint (ir i)) := temps_gss _ _ _
    revert p2 gk
    generalize PTree.set jr.id.k (.Vint (ir i)) (set_opttemp (some (idOf 224)) (.Vint (ir i)) le1) = le2
    intro p2 gk
    have hi : InInt i := by rcases hA with _ | _ | _ | _ | _ <;> exact ⟨by omega, by omega⟩
    apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_if (v := Val.of_bool (decide (i ≤ 0))) (b := decide (i ≤ 0)) (eval_bin (eval_tmp gk) (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) ?_) (by simp [typeof]) ?_
    · rcases hA with _ | _ | _ | _ | _ <;> rfl
    rcases hr with ⟨h0, hr⟩ | ⟨rfl, g', k', hk, hr⟩
    · rw [decide_eq_true h0]
      exact wp_ret hf (eval_tmp gk) rfl (hR i m' ho hr)
    · refine wp_skip (wp_continue (hc le2 m' g' k' p2 hk hr))
/-- `*end = (size_t)(r.p - b);` -/
theorem wp_end (H : Places P m₀ s fn) (V : Mine4 P m₀) (K : TextMake T) (hl : Layout ge) (hv : Locals e P.r P.e P.st P.s) (I : Inv T m₀ m P s fn g k)
    (gB : PTree.get jr.id.b le = some (.Vptr P.j (ofs P.jo))) (gE : PTree.get jr.id.end le = some (.Vptr P.z (ofs P.zo)))
    (hq : ∀ m', Inv T m₀ m' P s fn g k → EndIs m' P g k → Q.normal E0 e le m') : Wp xi ge f endS Q e le m := by
  have O := H.olds
  have hk := I.path.le
  have hfit := H.fit
  have hzf := H.zfit
  have valid := fun {b} (h : Mem.valid_block m₀ b) => I.thru.valid h
  have no := fun {b} (h : Mem.valid_block m₀ b) (ho : P.ours b) => V.new b ho h
  obtain ⟨m', hs, hW, hL, -⟩ := store_ok .Mint64 (.Vlong (lr k)) (n := 8) rfl (I.thru.room H.rz O.z id) H.za
  apply wp_seq; apply wp_skip
  refine wp_assign (loc := P.z) (ofs := ofs P.zo) (bf := .Full) (v2 := .Vlong (lr k)) (v := .Vlong (lr k)) (m' := m') (by simp only [Exec.evalLvalue, eval_tmp gE])
    (eval_cast (eval_bin (eval_p (B := P.blk P.r) hl hv I.rd) (eval_tmp gB) (ptr_diff _ _ _ (by omega))) (by
      show some (Common.Values.val.Vlong _) = _; congr 3; omega)) rfl ?_ ?_
  · show Mem.store _ _ _ (Ptrofs.unsigned _) _ = _
    rw [unsigned_ofs (by omega)]; exact hs
  have hu := hW.thru
  have ne : ∀ {b}, b ≠ P.z → ∀ i, ¬ Span P.z P.zo 8 b i := fun h i hs => h hs.1
  refine hq m' ⟨I.path, ?_, I.ownAll hu fun _ h => h.elim, I.file.keep hu id fun i hi h => ?_,
    I.shows.keep K hu (fun b i hN h => hN.1 (h.1 ▸ O.z)) (valid O.t) (valid O.i) (valid O.u) (ne H.z.1.symm) (ne H.z.2.1.symm) (ne H.z.2.2.1.symm),
    I.thru.trans' hu (fun _ _ => id) fun b i _ h => .inr (.inr (.inr h))⟩ fun _ => hL
  · exact I.rd.keep hW.rest (ne fun h => no O.z (.inl h.symm)) (ne H.z.2.2.2.1.symm)
  · have := H.zf h.1.symm; have h1 := hi.1; have h2 := hi.2; have h3 := h.2.1; have h4 := h.2.2; omega

/-- The loop. -/
theorem wp_replay (H : Places P m₀ s fn) (V : Mine4 P m₀) (K : TextMake T) (hf : f.fn_return = tint) (G : Glob xi ge P.err P.g) (hbase : baseFn T P.err P.g)
    (hv : Locals e P.r P.e P.st P.s) (I : Inv T m₀ m P s fn none 0) (gB : PTree.get jr.id.b le = some (.Vptr P.j (ofs P.jo))) (gE : PTree.get jr.id.end le = some (.Vptr P.z (ofs P.zo)))
    (gT : PTree.get TP le = some (.Vptr P.t (ofs P.to))) (gU : PTree.get jr.id.state le = some (.Vptr P.u (ofs P.uo))) (gF : PTree.get jr.id.file le = some (.Vptr P.fb (ofs P.fo)))
    (gI : PTree.get jr.id.id le = some (.Vptr P.i (ofs P.io))) (hR : Out4 T m₀ P s fn ge e Q) :
    Wp xi ge f (.Sloop (.Ssequence (.Ssequence .Sskip .Sskip) (.Ssequence isBase editS)) endS) Q e le m := by
  refine wp_loop (I := fun n t e' le' m' => e' = e ∧ t = E0 ∧ Params le le' ∧ ∃ g k, n = s.length - k ∧ Inv T m₀ m' P s fn g k ∧ EndIs m' P g k)
    (J := fun n t e' le' m' => e' = e ∧ t = E0 ∧ Params le le' ∧ ∃ g k, s.length - k < n ∧ Inv T m₀ m' P s fn (some g) k) ?_ ?_
    ⟨rfl, rfl, fun _ _ => rfl, none, 0, rfl, I, fun h => absurd rfl h⟩
  · rintro n t e' le1 m1 ⟨rfl, rfl, p1, g, k, rfl, I1, hz⟩
    have next : ∀ le' m' (g' : Got) k', Params le1 le' → k < k' → Inv T m₀ m' P s fn (some g') k' →
        e' = e' ∧ E0 ++ E0 = E0 ∧ Params le le' ∧ ∃ g k_1, s.length - k_1 < s.length - k ∧ Inv T m₀ m' P s fn (some g) k_1 := fun le' m' g' k' hp hk hI =>
      ⟨rfl, rfl, fun j hj => (hp j hj).trans (p1 j hj), g', k', by have := hI.path.le; omega, hI⟩
    exact wp_round H V K hf G hbase hv I1 hz ((p1 _ (by decide)).trans gT) ((p1 _ (by decide)).trans gU) ((p1 _ (by decide)).trans gF) ((p1 _ (by decide)).trans gI)
      (fun i m ho hF => hR i m ho hF) next next
  · rintro n t e' le1 m1 ⟨rfl, rfl, p1, g, k, hn, I1⟩
    exact wp_end H V K G.lay hv I1 ((p1 _ (by decide)).trans gB) ((p1 _ (by decide)).trans gE) fun m' I2 hz => ⟨s.length - k, hn, rfl, rfl, p1, some g, k, rfl, I2, hz⟩
end

/-! ## The function -/

/-- The contract of `replay`: `P` says where the caller's places are, `s` is
the journal, `fn` the file's name (none: the journal's first base names it). -/
def replaySpec {xi ge} (T : TextLib xi ge) (P : Pl) (s fn : List UInt8) : FunSpec where
  pre args m := args = [.Vptr P.j (ofs P.jo), .Vlong (lr s.length), .Vptr P.fb (ofs P.fo), .Vptr P.t (ofs P.to), .Vptr P.u (ofs P.uo), .Vptr P.i (ofs P.io), .Vptr P.z (ofs P.zo)] ∧
    Places P m s fn
  post _ m tr v m' := tr = E0 ∧ ∃ i, v = .Vint (ir i) ∧ Fin' T (fun b => ¬ Mem.valid_block m b) m P s fn i m'

theorem Shows.mono {xi ge} {T : TextLib xi ge} {N N' : block → Prop} {m P g} (h : Shows T N m P g) (hN : ∀ b, N b → N' b) : Shows T N' m P g := by
  cases g with
  | none => exact h
  | some g => obtain ⟨x, h1, h2, h3, h4⟩ := h; exact ⟨x, h1, h2, fun b hb => hN b (h3 b hb), h4⟩

/-- Freeing the variables changes nothing of the answer. -/
theorem Fin'.leave {xi ge} {T : TextLib xi ge} (K : TextMake T) {P : Pl} {m₀ m m' : mem} {s fn i} (h : Fin' T (P.New m₀) m₀ P s fn i m) (O : Olds P m₀) (V : Mine4 P m₀)
    (hu : Thru P.ours (fun _ _ => False) m m') : Fin' T (fun b => ¬ Mem.valid_block m₀ b) m₀ P s fn i m' := by
  have no := fun {b} (h : Mem.valid_block m₀ b) (ho : P.ours b) => V.new b ho h
  have ht : Thru (fun _ => False) P.W m₀ m → Thru (fun _ => False) P.W m₀ m' := fun h =>
    ⟨Mem.unchanged_on_trans _ _ _ _ h.rest (Mem.unchanged_on_implies _ _ _ _ hu.rest fun b _ hb _ => ⟨h.valid hb.1, no hb.1, id⟩), fun b i k p hv hF hp => hu.perm _ _ _ _ (h.valid hv) (no hv) (h.perm _ _ _ _ hv hF hp)⟩
  have hr : Mem.unchanged_on (fun b _ => Mem.valid_block m b ∧ ¬ P.ours b) m m' := Mem.unchanged_on_implies _ _ _ _ hu.rest fun _ _ hb _ => ⟨hb.1, hb.2, id⟩
  have hs : ∀ {g}, Thru (fun _ => False) P.W m₀ m → Shows T (P.New m₀) m P g → Shows T (fun b => ¬ Mem.valid_block m₀ b) m' P g := fun h hg =>
    (hg.keep' K hr (fun _ _ hN => hN.2) (h.valid O.t) (h.valid O.i) (h.valid O.u) (fun _ => no O.t) (fun _ => no O.i) fun _ => no O.u).mono fun _ hb => hb.1
  rcases h with ⟨h1, h2, h3, h4, h5, h6⟩ | ⟨h1, h2, h3, h4⟩ | ⟨h1, h2, h3, h4⟩
  · exact .stop h1 h2 (h3.keep hu (no O.fb) fun _ _ => id) (hs h6 h4) (fun hg => load_keep (h5 hg) hr fun _ => ⟨h6.valid O.z, no O.z⟩) (ht h6)
  · exact .refused h1 h2 (hs h4 h3) (ht h4)
  · refine .memory h1 h2 (h3.imp (fun h => load_keep h hr fun _ => ⟨h4.valid O.t, no O.t⟩) fun ⟨x, t, h5, h6, h7⟩ => ?_) (ht h4)
    obtain ⟨h8, h9⟩ := T.keep h6 (Mem.unchanged_on_implies _ _ _ _ hr fun b i hb _ => ⟨K.old h6 hb, (h7 b hb).2⟩)
    exact ⟨x, t, load_keep h5 hr fun _ => ⟨h4.valid O.t, no O.t⟩, h8, fun b hb => (h7 b ((h9 b).1 hb)).1⟩

theorem replay_ok {xi ge} {T : TextLib xi ge} (K : TextMake T) (P : Pl) (G : Glob xi ge P.err P.g) (hbase : baseFn T P.err P.g) (s fn : List UInt8) :
    Satisfies xi ge (.Internal jr.fn.replay) (replaySpec T P s fn) := by
  let le0 := PTree.set jr.id.end (.Vptr P.z (ofs P.zo)) (PTree.set jr.id.id (.Vptr P.i (ofs P.io)) (PTree.set jr.id.state (.Vptr P.u (ofs P.uo)) (PTree.set TP (.Vptr P.t (ofs P.to))
    (PTree.set jr.id.file (.Vptr P.fb (ofs P.fo)) (PTree.set N (.Vlong (lr s.length)) (PTree.set jr.id.b (.Vptr P.j (ofs P.jo)) (create_undef_temps jr.fn.replay.fn_temps)))))))
  have hnd : (jr.fn.replay.fn_vars.map Prod.fst).Nodup := by decide
  refine satisfies_internal (Entry := fun _ m₀ e le m => Entered ge m₀ jr.fn.replay.fn_vars empty_env e m ∧ le = le0) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    obtain ⟨e, m1, ha, h⟩ := enter ge jr.fn.replay.fn_vars m empty_env hnd
    exact ⟨e, le0, m1, ⟨norepet_of_nodup hnd, norepet_of_nodup (by decide),
      fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, ha, rfl⟩, h, rfl⟩
  rintro args m₀ ⟨rfl, H⟩
  rw [triple_iff_wp]
  rintro e le m₁ ⟨hE, rfl⟩
  rw [jr.fn.replay.fn_body_eq, replay_body]
  have var : ∀ (i : ident) (t : type), (i, t) ∈ [(R, tRd), (VE, tarray tulong 3), (VST, tuint), (VS, tuint)] →
      ∃ b, PTree.get i e = some (b, t) ∧ ¬ Mem.valid_block m₀ b ∧ Own m₁ b (sizeof ge.genv_cenv t) := fun i t hi => by
    obtain ⟨b, u, hu, h1, h2, -, h3⟩ := hE.new i ((by decide : ∀ x ∈ [(R, tRd), (VE, tarray tulong 3), (VST, tuint), (VS, tuint)], x.1 ∈ jr.fn.replay.fn_vars.map Prod.fst) _ hi)
    have : u = t := by
      simp only [jr.fn.replay, List.mem_cons, List.not_mem_nil, or_false, Prod.mk.injEq] at hu hi
      rcases hu with ⟨rfl, rfl⟩ | ⟨rfl, rfl⟩ | ⟨rfl, rfl⟩ | ⟨rfl, rfl⟩ <;> rcases hi with ⟨h, rfl⟩ | ⟨h, rfl⟩ | ⟨h, rfl⟩ | ⟨h, rfl⟩ <;> first | rfl | exact absurd h (by decide)
    subst this
    exact ⟨b, h1, h2, h3⟩
  obtain ⟨rb, gr, nr, or⟩ := var R tRd (by simp)
  obtain ⟨eb, ge', ne, oe⟩ := var VE (tarray tulong 3) (by simp)
  obtain ⟨tb, gt, nt, ot⟩ := var VST tuint (by simp)
  obtain ⟨sb, gs, ns, os⟩ := var VS tuint (by simp)
  rw [G.rd] at or
  have hnone : ∀ i, i ∉ [R, VE, VST, VS] → PTree.get i e = none := fun i hi => by
    rw [hE.old i fun h => hi ((by decide : ∀ x ∈ jr.fn.replay.fn_vars.map Prod.fst, x ∈ [R, VE, VST, VS]) i h)]
    exact PTree.gempty _ _
  have dist : ∀ {i j b c t u}, PTree.get i e = some (b, t) → PTree.get j e = some (c, u) → i ∈ jr.fn.replay.fn_vars.map Prod.fst → i ≠ j → b ≠ c := fun {i j b c t u} h1 h2 hi hij h => by
    subst h
    exact hij (hE.apart i j b t u hi h1 h2 fun k b t hk => by rw [show PTree.get k (empty_env : env) = none from PTree.gempty _ _] at hk; cases hk)
  let P' : Pl := { P with r := rb, e := eb, st := tb, s := sb }
  have H' : Places P' m₀ s fn := { H with }
  have V : Mine4 P' m₀ := ⟨fun b hb => by rcases hb with rfl | rfl | rfl | rfl <;> assumption, dist ge' gr (by decide) (by decide), dist gt gr (by decide) (by decide), dist gs gr (by decide) (by decide),
    dist gt ge' (by decide) (by decide), dist gs ge' (by decide) (by decide), dist gs gt (by decide) (by decide)⟩
  have hv : Locals e P'.r P'.e P'.st P'.s := ⟨gr, ge', gt, gs, hnone⟩
  have O := H.olds
  have hr : Room m₁ rb 0 24 := or.room rfl
  -- Rd r = { b, n, 1 };
  apply wp_seq
  refine wp_fld (isRd_var gr) G.lay.p rfl (n := 8) rfl (by omega) rfl hr (by omega) (v := .Vptr P.j (ofs P.jo)) (eval_tmp (by simp (config := {decide := true}) only [le0, temps_gso, temps_gss]; rfl)) rfl rfl fun m2 w2 l2 => ?_
  apply wp_seq
  refine wp_fld (isRd_var gr) G.lay.n rfl (n := 8) rfl (by omega) rfl (hr.keep w2) (by omega) (v := .Vlong (lr s.length)) (eval_tmp (by simp (config := {decide := true}) only [le0, temps_gso, temps_gss]; rfl)) rfl rfl fun m3 w3 l3 => ?_
  apply wp_seq
  refine wp_fld (isRd_var gr) G.lay.ok rfl (n := 4) rfl (by omega) rfl ((hr.keep w2).keep w3) (by omega) (v := .Vint (ir 1)) (by simp only [Exec.evalExpr]; rfl) rfl rfl fun m4 w4 l4 => ?_
  have hu : Only (fun b _ => b = rb) m₁ m4 := ((w2.mono fun _ _ h => h.1).trans (w3.mono fun _ _ h => h.1)).trans (w4.mono fun _ _ h => h.1)
  have ht : Thru (fun _ => False) (fun b _ => b = rb) m₀ m4 := (hE.only.mono fun _ _ h => h.elim).thru.trans' hu.thru (fun _ _ => id) fun _ _ _ h => h
  have old : ∀ {b}, Mem.valid_block m₀ b → b ≠ rb := fun hv h => nr (h ▸ hv)
  have own4 : ∀ {b z}, Own m₁ b z → Own m4 b z := fun h i hi => hu.perm _ _ _ _ (h i hi)
  have I : Inv T m₀ m4 P' s fn none 0 := by
    refine ⟨.nil, ⟨?_, ?_, l4, hr.keep hu, ht.held H.held O.j id fun _ => old O.j, old O.j, rfl, by omega, by have := H.fit; have : P'.jo = P.jo := rfl; rw [List.drop_zero]; omega⟩, ?_, H.file.keep ht id fun _ _ => old O.fb,
      load_keep H.tp ht.rest fun _ => ⟨O.t, id, old O.t⟩, ⟨Mem.unchanged_on_implies _ _ _ _ ht.rest fun b i hb _ => ⟨hb.1, id, old hb.1⟩, ht.perm⟩⟩
    · exact w4.load (w3.load l2 (n := 8) rfl fun i hi h => by have := hi.2; have := h.2.1; omega) (n := 8) rfl fun i hi h => by have := hi.2; have := h.2.1; omega
    · exact w4.load l3 (n := 8) rfl fun i hi h => by have := hi.2; have := h.2.1; omega
    · intro b n hb
      simp only [List.mem_cons, List.not_mem_nil, or_false, Prod.mk.injEq] at hb
      rcases hb with ⟨rfl, rfl⟩ | ⟨rfl, rfl⟩ | ⟨rfl, rfl⟩ | ⟨rfl, rfl⟩
      · exact own4 or
      · exact own4 oe
      · exact own4 ot
      · exact own4 os
  refine wp_replay (P := P') H' V K rfl G hbase hv I ?_ ?_ ?_ ?_ ?_ ?_ ?_
  iterate 6 simp (config := {decide := true}) only [le0, temps_gso, temps_gss]; rfl
  intro i m hO hF
  have cases4 : ∀ {i b t}, PTree.get i e = some (b, t) → (b = rb ∧ t = tRd) ∨ (b = eb ∧ t = tarray tulong 3) ∨ (b = tb ∧ t = tuint) ∨ (b = sb ∧ t = tuint) := fun {i b t} hi => by
    by_cases hin : i ∈ [R, VE, VST, VS]
    · simp only [List.mem_cons, List.not_mem_nil, or_false] at hin
      rcases hin with rfl | rfl | rfl | rfl
      · rw [gr] at hi; cases hi; exact .inl ⟨rfl, rfl⟩
      · rw [ge'] at hi; cases hi; exact .inr (.inl ⟨rfl, rfl⟩)
      · rw [gt] at hi; cases hi; exact .inr (.inr (.inl ⟨rfl, rfl⟩))
      · rw [gs] at hi; cases hi; exact .inr (.inr (.inr ⟨rfl, rfl⟩))
    · rw [hnone i hin] at hi; cases hi
  obtain ⟨m3, h1, h2, h3⟩ := leave' hE m fun i b t hi => by
    rcases cases4 hi with ⟨rfl, rfl⟩ | ⟨rfl, rfl⟩ | ⟨rfl, rfl⟩ | ⟨rfl, rfl⟩
    · rw [G.rd]; exact hO _ 24 (by simp [P'])
    · exact hO _ 24 (by simp [P'])
    · exact hO _ 4 (by simp [P'])
    · exact hO _ 4 (by simp [P'])
  have hx : ∀ {b}, ¬ P'.ours b → ∀ i t, PTree.get i e ≠ some (b, t) := fun h i t hi => h (by
    rcases cases4 hi with ⟨rfl, -⟩ | ⟨rfl, -⟩ | ⟨rfl, -⟩ | ⟨rfl, -⟩ <;> simp [Pl.ours, P'])
  have := hF.leave K H'.olds V ⟨Mem.unchanged_on_implies _ _ _ _ h2 fun _ _ hb _ => hx hb.2.1, fun b i k p _ hb => h3 b i k p (hx hb)⟩
  refine ⟨m3, h1, rfl, i, rfl, ?_⟩
  rcases this with ⟨h1, h2, h3, h4, h5, h6⟩ | ⟨h1, h2, h3, h4⟩ | ⟨h1, h2, h3, h4⟩
  · exact .stop h1 h2 h3 h4 h5 h6
  · exact .refused h1 h2 h3 h4
  · exact .memory h1 h2 h3 h4

#print axioms replay_ok

end Homeros.Reader
