import HomerosProof.BaseMeta

/-! # `replay_base`: the sum -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

theorem _root_.Homeros.Only.ofValid {W : block → Z → Prop} {m m' : mem} (h : Mem.unchanged_on (fun b i => ¬ W b i ∧ Mem.valid_block m b) m m')
    (p : ∀ b i k q, Mem.valid_block m b → Mem.perm m b i k q → Mem.perm m' b i k q) : Only W m m' :=
  ⟨⟨h.unchanged_on_nextblock, fun b i k q hw hv => h.unchanged_on_perm b i k q ⟨hw, hv⟩ hv, fun b i hw hp =>
    h.unchanged_on_contents b i ⟨hw, Mem.perm_valid_block _ _ _ _ _ hp⟩ hp⟩, fun b i k q hp => p b i k q (Mem.perm_valid_block _ _ _ _ _ hp) hp⟩

theorem _root_.Homeros.Held.valid {m : mem} {b : block} {o : Nat} {s : List UInt8} (h : Held m b o s) (hs : 0 < s.length) : Mem.valid_block m b :=
  valid_load (h.byte_at hs)

abbrev sumFn (xi : ExternalCalls) (ge : genv) : Prop := ∀ hb ho sb so H s,
  Calls xi ge jr.id.sum_text [tptr tulong, tptr tschar, tulong] .Tvoid (sumSpec hb ho sb so H s)

/-- The bytes of the journal from where the base starts are `s₀`. -/
structure Src (m₁ : mem) (O : Out) (so₀ : Nat) (s₀ : List UInt8) : Prop where
  held : Held m₁ O.j so₀ s₀
  apart : O.j ≠ O.r
  fit : so₀ + s₀.length + 32 < 2 ^ 64

theorem Src.at' {m₁ m : mem} {V : Vr → block} {O : Out} {so₀ : Nat} {s₀ : List UInt8} (S : Src m₁ O so₀ s₀) (hF : Far V O) (h : Only (Mine V O) m₁ m) : Held m O.j so₀ s₀ :=
  S.held.only h fun _ _ hs => hs.elim (fun ⟨v, hv⟩ => hF.j v hv.symm) fun hs => hs.elim (fun h => S.apart h.1) fun hs => hs.elim hF.ej.symm fun h => (hF.x _ _ h).1 rfl

/-- The sum a base must have; `a` bytes come before its text of `n`. -/
def baseSum (old : Bool) (s : List UInt8) (a n : Nat) : BitVec 32 :=
  if old then sum0 (s.take (a + n)) else Hash.hash (sum0 (s.take a)) (sumText (List.replicate 32 0) ((s.drop a).take n))

section
variable {xi : ExternalCalls} {ge : genv} {f : function} {Q : Post} {e : env} {le : temp_env} {m m₁ : mem} {V : Vr → block} {O : Out} {so so₀ a n : Nat}
  {s s₀ : List UInt8} {k old : Bool} {vs : List (Vr × List UInt8)} {ts : List (ident × val)}

theorem of_not (b : Bool) : sem_unary_operation .Onotbool (Val.of_bool b) tint m = some (Val.of_bool (!b)) := by cases b <;> rfl

/-- `if (!old) sum_text(h, base, len);` -/
theorem wp_sumB {rest : statement} (C : Ctx xi ge e V O m₁) (hs : sumFn xi ge) (S : Src m₁ O so₀ s₀) (h : St m₁ V O m so s k ((.h, List.replicate 32 0) :: vs))
    (hv : (vs.map Prod.fst).contains .h = false) {lb : List UInt8} (hl : (.len, lb) ∈ vs) (hll : lb.length = 8) (hln : num lb = n) (ha : a + n ≤ s₀.length)
    (g : Tmp le ts) (hO : (TOLD, Val.of_bool old) ∈ ts) (hB : (TBASE, .Vptr O.j (ofs (so₀ + a))) ∈ ts) (h0 : 0 < s₀.length)
    (hq : ∀ m', St m₁ V O m' so s k ((.h, if old then List.replicate 32 0 else sumText (List.replicate 32 0) ((s₀.drop a).take n)) :: vs) → Wp xi ge f rest Q e le m') :
    Wp xi ge f (.Ssequence sumB rest) Q e le m := by
  have fit := S.fit
  have hlb : Held m (V .len) 0 lb := h.vs (.len, lb) (.tail _ hl)
  have hz : Held m (V .h) 0 (List.replicate 32 0) := h.vs (.h, _) (.head _)
  have hj := S.at' C.far h.only
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool (!old)) (b := !old) (eval_un (eval_tmp (g _ hO)) (of_not old)) (by simp [typeof]) ?_
  cases old with
  | true => exact wp_skip (hq m h)
  | false =>
    have hx : ((s₀.drop a).take n).length = n := by simp; omega
    refine wp_calls (hs (V .h) 0 O.j (so₀ + a) (List.replicate 32 0) ((s₀.drop a).take n)) (C.inE.none _ (by decide))
      (vargs := [.Vptr (V .h) (ofs 0), .Vptr O.j (ofs (so₀ + a)), .Vlong (lr ((s₀.drop a).take n).length)])
      (argsC (eval_array (C.inE.get .h)) rfl (argsC (eval_tmp (g _ hB)) rfl (args1 (eval_cast (eval_v64 (C.inE.get .len) hlb hll) rfl) (by rw [hx, ← hln]; rfl))))
      ⟨rfl, hz, List.length_replicate, hj.sub a n (by omega), (C.rooms.v .h).keep h.only, C.far.j .h, hj.valid h0, rfl, by omega, by rw [hx]; omega⟩ ?_
    rintro t v m' ⟨rfl, h1, h2, h3⟩
    exact hq m' (((h.sub fun x hx => .tail _ hx).step C.far C.inE.inj (Only.ofValid h2 h3) hv).add h1)

theorem hash_args {b : block} {o : Nat} {s : List UInt8} {h : BitVec 32} (hh : hashFn xi ge) (C : Ctx xi ge e V O m₁) {rest : statement} (t : Nat) {eh ep en : expr} {vh vp vn : val}
    (e1 : Exec.evalExpr ge e le m eh = some vh) (c1 : sem_cast vh (typeof eh) tuint m = some (.Vint (Hash.ofBV h)))
    (e2 : Exec.evalExpr ge e le m ep = some vp) (c2 : sem_cast vp (typeof ep) (tptr .Tvoid) m = some (.Vptr b (ofs o)))
    (e3 : Exec.evalExpr ge e le m en = some vn) (c3 : sem_cast vn (typeof en) tulong m = some (.Vlong (lr s.length)))
    (hs : Held m b o s) (hf : o + s.length < 2 ^ 64)
    (hq : Wp xi ge f rest Q e (PTree.set (idOf t) (.Vint (Hash.ofBV (Hash.hash h s))) le) m) :
    Wp xi ge f (.Ssequence (skip1 (.Scall (some (idOf t)) hashE [eh, ep, en])) rest) Q e le m := by
  apply wp_seq
  refine wp_calls (hh b (ofs o) s h) (C.inE.none _ (by decide)) (argsC e1 c1 (argsC e2 c2 (args1 e3 c3))) ⟨rfl, hs.bytes hf, by omega⟩ ?_
  rintro tr v m' ⟨rfl, rfl, rfl⟩
  exact hq

/-- `want`: the sum of the head, or of an older build's whole record. -/
theorem wp_wantS {rest : statement} (C : Ctx xi ge e V O m₁) (hh : hashFn xi ge) (S : Src m₁ O so₀ s₀) (h : St m₁ V O m (so₀ + (a + n + 4)) s k vs) (ha : a + n + 4 ≤ s₀.length)
    (g : Tmp le ts) (hR : (R, .Vptr O.r (ofs O.ro)) ∈ ts) (hO : (TOLD, Val.of_bool old) ∈ ts) (hB : (TBASE, .Vptr O.j (ofs (so₀ + a))) ∈ ts) (hb : (TB, .Vptr O.j (ofs so₀)) ∈ ts)
    (h2 : (ts.map Prod.fst).contains (idOf 232) = false) (h3 : (ts.map Prod.fst).contains (idOf 233) = false) (h4 : (ts.map Prod.fst).contains TWANT = false)
    (hq : ∀ le', Tmp le' ((TWANT, .Vint (Hash.ofBV (sum0 (s₀.take (if old then a + n else a))))) :: ts) → Wp xi ge f rest Q e le' m) :
    Wp xi ge f (.Ssequence wantS rest) Q e le m := by
  have fit := S.fit
  have hj := S.at' C.far h.only
  have hle : (if old then a + n else a) ≤ s₀.length := by split <;> omega
  revert hq
  suffices H : ∀ {Q : Post}, (∀ le', Tmp le' ts → PTree.get (idOf 232) le' = some (.Vptr O.j (ofs (so₀ + (if old then a + n else a)))) → Q.normal E0 e le' m) →
      Wp xi ge f (skip1 (.Sifthenelse oldT (skip1 (.Sset (idOf 232) (.Ecast (.Ebinop .Osub pE (ci 4 tint) (tptr tschar)) (tptr tschar))))
        (skip1 (.Sset (idOf 232) (.Ecast baseT (tptr tschar)))))) Q e le m by
    generalize (if old then a + n else a) = c at H hle
    intro hq
    have hc : (s₀.take c).length = c := by simp [hle]
    apply wp_seq; apply wp_seq; apply wp_seq
    refine H fun le1 g1 g2 => ?_
    have hj0 := hj.sub 0 c (by omega)
    rw [List.drop_zero] at hj0
    obtain ⟨b, fd, hsym, hfun, hty, hS⟩ := (hh O.j (ofs so₀) (s₀.take c) 2166136261#32).ex
    refine wp_call (vf := .Vptr b Ptrofs.zero) (vargs := [.Vint (Hash.ofBV 2166136261#32), .Vptr O.j (ofs so₀), .Vlong (lr (s₀.take c).length)]) fd _ hS rfl
      (by simp only [Exec.evalExpr, Exec.lvalOfVar, C.inE.none jr.id.str_hash (by decide), hsym]; rfl)
      (argsC (v := .Vint (ir 2166136261)) (by simp only [Exec.evalExpr]) rfl (argsC (eval_tmp (g1 _ hb)) rfl (args1 (eval_cast (eval_bin
        (eval_tmp g2) (eval_tmp (g1 _ hb)) (ptr_diff _ _ _ (by omega))) rfl) (by
          rw [hc]; show some (Common.Values.val.Vlong _) = _; congr 3; omega)))) hfun hty ⟨rfl, hj0.bytes (by rw [hc]; omega), by rw [hc]; omega⟩ ?_
    rintro tr v m' ⟨rfl, rfl, rfl⟩
    exact wp_set (eval_tmp (temps_gss _ _ _)) (hq _ ((g1.set _ _ h3).put _ _ h4))
  intro Q hQ
  apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool old) (b := old) (eval_tmp (g _ hO)) (by simp [typeof]) ?_
  cases old with
  | false =>
    apply wp_seq; apply wp_skip
    exact wp_set (eval_cast (eval_tmp (g _ hB)) rfl) (hQ _ (g.set _ _ h2) (temps_gss _ _ _))
  | true =>
    apply wp_seq; apply wp_skip
    refine wp_set (v := .Vptr O.j (ofs (so₀ + (a + n)))) (eval_cast (eval_bin (h.p C.lay (g _ hR)) (w := .Vint (ir 4)) (by simp only [Exec.evalExpr]) (ptr_minus4 _ _ (by omega))) (by
      show some (Common.Values.val.Vptr _ _) = _; congr 3)) (hQ _ (g.set _ _ h2) (temps_gss _ _ _))

/-- `if (s != (old ? want : str_hash(want, h, sizeof h))) return 0;` -/
theorem wp_checkS {rest : statement} (C : Ctx xi ge e V O m₁) (hf : f.fn_return = tint) (hh : hashFn xi ge) (h : St m₁ V O m so s k vs) {sb hb : List UInt8} {w : BitVec 32}
    (hsb : (.s, sb) ∈ vs) (hsl : sb.length = 4) (hhb : (.h, hb) ∈ vs) (hhl : hb.length = 32)
    (g : Tmp le ts) (hO : (TOLD, Val.of_bool old) ∈ ts) (hW : (TWANT, .Vint (Hash.ofBV w)) ∈ ts)
    (h4 : (ts.map Prod.fst).contains (idOf 234) = false) (h5 : (ts.map Prod.fst).contains (idOf 235) = false)
    (hret : BitVec.ofNat 32 (num sb) ≠ (if old then w else Hash.hash w hb) → Rets ge e Q 0 m)
    (hq : ∀ le', BitVec.ofNat 32 (num sb) = (if old then w else Hash.hash w hb) → Tmp le' ts → Wp xi ge f rest Q e le' m) :
    Wp xi ge f (.Ssequence checkS rest) Q e le m := by
  have hsH : Held m (V .s) 0 sb := h.vs (.s, sb) hsb
  have hhH : Held m (V .h) 0 hb := h.vs (.h, hb) hhb
  revert hret hq
  suffices H : ∀ {Q : Post}, (∀ le', Tmp le' ts → PTree.get (idOf 234) le' = some (.Vint (Hash.ofBV (if old then w else Hash.hash w hb))) → Q.normal E0 e le' m) →
      Wp xi ge f (skip1 (.Sifthenelse oldT (skip1 (.Sset (idOf 234) (.Ecast (.Etempvar TWANT tuint) tuint)))
        (.Ssequence (skip1 (.Scall (some (idOf 235)) hashE [.Etempvar TWANT tuint, hA, .Esizeof (tarray tulong 4) tulong]))
          (.Sset (idOf 234) (.Ecast (tmp 235 tuint) tuint))))) Q e le m by
    generalize (if old then w else Hash.hash w hb) = W at H
    intro hret hq
    apply wp_seq; apply wp_seq
    refine H fun le1 g1 g4 => ?_
    refine wp_if (v := Val.of_bool (!decide (BitVec.ofNat 32 (num sb) = W))) (b := !decide (BitVec.ofNat 32 (num sb) = W))
      (eval_bin (eval_v32 (C.inE.get .s) hsH hsl) (eval_tmp g4) (by simp only [typeof, ne_uu, eq_sum])) (by simp [typeof]) ?_
    by_cases hw : BitVec.ofNat 32 (num sb) = W
    · rw [decide_eq_true hw]; exact wp_skip (hq le1 hw g1)
    · rw [decide_eq_false hw]; exact wp_ret0 hf (hret hw)
  intro Q hQ
  apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool old) (b := old) (eval_tmp (g _ hO)) (by simp [typeof]) ?_
  cases old with
  | true => apply wp_seq; apply wp_skip; exact wp_set (eval_cast (eval_tmp (g _ hW)) rfl) (hQ _ (g.set _ _ h4) (temps_gss _ _ _))
  | false =>
    refine hash_args hh C (t := 235) (eval_tmp (g _ hW)) rfl (eval_array (C.inE.get .h)) rfl (vn := .Vlong (lr 32)) (by simp only [Exec.evalExpr]; rfl) (by rw [hhl]; rfl) hhH (by omega) ?_
    exact wp_set (eval_cast (eval_tmp (temps_gss _ _ _)) rfl) (hQ _ ((g.set _ _ h5).set _ _ h4) (temps_gss _ _ _))
end

end Homeros.Reader
