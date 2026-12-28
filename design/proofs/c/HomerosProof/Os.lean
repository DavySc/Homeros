import HomerosProof.Link

/-! # What the writing side of src/file/journal.c asks of the system, and `sums` -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv} {f : function} {Q : Post} {e : env} {le : temp_env} {m : mem}

/-! ## `goto` -/

theorem call_cont_idem (k : cont) : call_cont (call_cont k) = call_cont k := by
  induction k <;> simp_all [call_cont]

/-- A jump forward to `s`, after which `r` ends the function. -/
theorem wp_goto {l : ident} {s r : statement} (hl : ∀ k, find_label l f.fn_body k = some (s, .Kseq r k))
    (h : Wp xi ge f s (seqPost xi ge f r { normal := fun _ _ _ _ => False, ret := Q.ret }) e le m) : Wp xi ge f (.Sgoto l) Q e le m := by
  rintro k _ _ _ ⟨rfl, rfl, rfl⟩
  have hg := fun e le m => (step.step_goto (xi := xi) (ge := ge) (function_entry := function_entry2 ge) f l k e le m s _ (hl (call_cont k)))
  refine .inr (.inr (.inr ?_))
  rcases h (.Kseq r (call_cont k)) _ _ _ ⟨rfl, rfl, rfl⟩ with ⟨t, le', m', hs, hq⟩ | ⟨_, _, _, _, hq⟩ | ⟨_, _, _, _, hq⟩ | ⟨t, v, m', hs, hq⟩
  · rcases hq (call_cont k) _ _ _ ⟨rfl, rfl, rfl⟩ with ⟨_, _, _, _, hq⟩ | ⟨_, _, _, _, hq⟩ | ⟨_, _, _, _, hq⟩ | ⟨t2, v, m2, hs2, hq2⟩
    · exact hq.elim
    · exact hq.elim
    · exact hq.elim
    · rw [call_cont_idem] at hs2
      exact ⟨t ++ t2, v, m2, Steps.silent (hg _ _ _) (hs.trans (Steps.silent (.step_skip_seq _ _ _ _ _ _) hs2)), hq2⟩
  · exact hq.elim
  · exact hq.elim
  · exact ⟨t, v, m', Steps.silent (hg _ _ _) (by simpa [call_cont, call_cont_idem] using hs), hq⟩

/-! ## A struct's fields -/

/-- Field `i` of `tS` lies `d` bytes in. -/
abbrev Fld (ge : genv) (tS : type) (i : ident) (d : Nat) : Prop := ∀ b o, Exec.lvalOfField ge tS i (.Vptr b o) = some (b, Ptrofs.add o (ofs d), .Full)

section
variable {tS t : type} {i : ident} {d o : Nat} {b : block} {x : expr} {c : memory_chunk}

theorem lval_fld (hF : Fld ge tS i d) (hx : typeof x = tS) (ha : Exec.evalExpr ge e le m x = some (.Vptr b (ofs o))) :
    Exec.evalLvalue ge e le m (.Efield x i t) = some (b, ofs (o + d), .Full) := by simp only [Exec.evalLvalue, ha, hx, hF b (ofs o), ofs_add]

theorem eval_fld (hF : Fld ge tS i d) (hx : typeof x = tS) (ha : Exec.evalExpr ge e le m x = some (.Vptr b (ofs o))) (hc : access_mode t = .By_value c) (hf : o + d < 2 ^ 64) :
    Exec.evalExpr ge e le m (.Efield x i t) = Mem.load c m b (zOfInt (o + d : Nat)) := by
  simp only [Exec.evalExpr, ha, hx, hF b (ofs o), ofs_add, Exec.derefLoc, hc]
  show Mem.load _ _ _ (Ptrofs.unsigned _) = _
  rw [unsigned_ofs hf]

/-- `x.i = a;` -/
theorem wp_sfld {n : Nat} {a : expr} {v w : val} (hF : Fld ge tS i d) (hx : typeof x = tS) (gx : Exec.evalExpr ge e le m x = some (.Vptr b (ofs o)))
    (hc : access_mode t = .By_value c) (hn : intOfZ (size_chunk c) = n) (hal : (o + d) % (intOfZ (align_chunk c)).toNat = 0) (hr : Room m b (o + d) n) (hf : o + d < 2 ^ 64)
    (ha : Exec.evalExpr ge e le m a = some w) (hw : sem_cast w (typeof a) t m = some v) (hv : Val.load_result c v = v)
    (hq : ∀ m', Wrote b (o + d) n m m' → Mem.load c m' b (zOfInt (o + d : Nat)) = some v → Q.normal E0 e le m') : Wp xi ge f (.Sassign (.Efield x i t) a) Q e le m := by
  obtain ⟨m', hs, hW, hL, -⟩ := store_ok c v hn hr hal
  refine wp_assign (lval_fld hF hx gx) ha hw ?_ (hq m' hW (by rw [hL, hv]))
  simp only [Exec.assignLoc, typeof, hc]
  show Mem.store _ _ _ (Ptrofs.unsigned _) _ = _
  rw [unsigned_ofs hf]; exact hs
end

/-! ## The pieces of a write -/

abbrev tV : type := .Tstruct (idOf 5) at0
abbrev IB := idOf 6
abbrev IL := idOf 7
abbrev VV := idOf 148
abbrev II := idOf 115
abbrev KK := idOf 112
abbrev iT : expr := .Etempvar II tint
abbrev kT : expr := .Etempvar KK tint
/-- `v[i]` -/
abbrev viP : expr := .Ebinop .Oadd (.Etempvar VV (tptr tV)) iT (tptr tV)
abbrev viE : expr := .Ederef viP tV

structure VLayout (ge : genv) : Prop where
  base : Fld ge tV IB 0
  len : Fld ge tV IL 8
  size : sizeof ge.genv_cenv tV = zOfInt 16

/-- A piece: where it is, and its bytes. -/
structure Pc where
  v : val
  s : List UInt8

abbrev cat (ps : List Pc) : List UInt8 := (ps.map (·.s)).flatten

theorem cat_cons (p : Pc) (ps : List Pc) : cat (p :: ps) = p.s ++ cat ps := rfl

structure PcOk (m : mem) (p : Pc) : Prop where
  ptr : (∃ b o, p.v = .Vptr b (ofs o)) ∨ ∃ n, p.v = .Vlong n
  short : p.s.length < 2 ^ 63
  at_ : p.s = [] ∨ ∃ b o, p.v = .Vptr b (ofs o) ∧ Held m b o p.s ∧ o + p.s.length < 2 ^ 64

/-- The array of pieces at `vo` in `vb`. -/
structure Vec (m : mem) (vb : block) (vo : Nat) (ps : List Pc) : Prop where
  base : ∀ i (h : i < ps.length), Mem.load Mptr m vb (zOfInt (vo + 16 * i : Nat)) = some ps[i].v
  len : ∀ i (h : i < ps.length), Mem.load .Mint64 m vb (zOfInt (vo + 16 * i + 8 : Nat)) = some (.Vlong (lr ps[i].s.length))
  ok : ∀ p ∈ ps, PcOk m p
  fit : vo + 16 * ps.length < 2 ^ 64
  few : ps.length < 2 ^ 31

theorem ofs_mul16 (o k : Nat) (hk : k < 2 ^ 31) : Ptrofs.add (ofs o) (Ptrofs.mul (Ptrofs.repr (zOfInt 16)) (Ptrofs.of_ints (ir k))) = ofs (o + 16 * k) := by
  apply bvp_inj.1
  rw [bvp_add, bvp_mul, bvp_repr, bvp_repr, bvp_repr, bvp_of_ints, toInt_ir ⟨by omega, by omega⟩, intOfZ_zOfInt, intOfZ_zOfInt, intOfZ_zOfInt,
    ← BitVec.ofInt_mul, ← BitVec.ofInt_add]; congr 1

theorem eval_viP (hl : VLayout ge) {vb : block} {vo i : Nat} (gV : PTree.get VV le = some (.Vptr vb (ofs vo))) (gI : PTree.get II le = some (.Vint (ir i))) (hi : i < 2 ^ 31) :
    Exec.evalExpr ge e le m viP = some (.Vptr vb (ofs (vo + 16 * i))) := by
  refine eval_bin (eval_tmp gV) (eval_tmp gI) ?_
  rw [← ofs_mul16 vo i hi, ← hl.size]; rfl

theorem eval_viE (hl : VLayout ge) {vb : block} {vo i : Nat} (gV : PTree.get VV le = some (.Vptr vb (ofs vo))) (gI : PTree.get II le = some (.Vint (ir i))) (hi : i < 2 ^ 31) :
    Exec.evalExpr ge e le m viE = some (.Vptr vb (ofs (vo + 16 * i))) := by
  have h := eval_viP (e := e) (m := m) hl gV gI hi
  simp only [Exec.evalExpr] at h ⊢
  simp only [h]; rfl

theorem lt_ir {i k : Nat} (hi : i < 2 ^ 31) (hk : k < 2 ^ 31) : sem_binary_operation ge.genv_cenv .Olt (.Vint (ir i)) tint (.Vint (ir k)) tint m = some (Val.of_bool (decide (i < k))) := by
  rw [Exec.lt_ii, ir_lt ⟨by omega, by omega⟩ ⟨by omega, by omega⟩]; congr 3; exact propext Int.ofNat_lt

/-! ## `sums` -/

abbrev hT' : expr := .Etempvar HH tuint
abbrev hashI : statement := .Ssequence (skip1 (.Scall (some (idOf 221)) hashE [hT', .Efield viE IB (tptr .Tvoid), .Efield viE IL tulong])) (.Sset HH (tmp 221 tuint))
abbrev testI : statement := skip1 (.Sifthenelse (.Ebinop .Olt iT kT tint) .Sskip .Sbreak)
abbrev incI : statement := skip1 (.Sset II (.Ebinop .Oadd iT (ci 1 tint) tint))
kernel_rfl sums_body : jr.body.sums = .Ssequence (.Ssequence (skip1 (.Sset II (ci 0 tint))) (.Sloop (.Ssequence testI hashI) incI)) (skip1 (.Sreturn (some hT')))

/-- `str_hash` of no bytes looks at nothing. -/
def hash0Spec (v : val) (h : BitVec 32) : FunSpec where
  pre args _ := args = [.Vint (Hash.ofBV h), v, .Vlong (lr (0 : Nat))]
  post _ m t w m' := t = E0 ∧ m' = m ∧ w = .Vint (Hash.ofBV h)

theorem hash0_ok (v : val) (h : BitVec 32) : Satisfies xi ge (.Internal jr.fn.str_hash) (hash0Spec v h) := by
  let le0 := PTree.set N (.Vlong (lr (0 : Nat))) (PTree.set jr.id.p v (PTree.set jr.id.h (.Vint (Hash.ofBV h)) (create_undef_temps jr.fn.str_hash.fn_temps)))
  refine satisfies_internal (Entry := fun _ m₀ e le m => e = empty_env ∧ le = le0 ∧ m = m₀) ?_ ?_
  · rintro args m rfl
    exact ⟨empty_env, le0, m, ⟨.nil _, norepet_of_nodup (by decide), fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, .nil _ _, rfl⟩, rfl, rfl, rfl⟩
  rintro args m₀ rfl
  rw [triple_iff_wp]
  rintro e le m ⟨rfl, rfl, rfl⟩
  rw [jr.fn.str_hash.fn_body_eq, Hash.hash_body]
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (v := .Vlong (lr (0 : Nat))) rfl ?_
  refine wp_loop (I := fun _ t e' le' m' => t = E0 ∧ e' = empty_env ∧ m' = m ∧ PTree.get jr.id.i le' = some (.Vlong (lr (0 : Nat))) ∧ PTree.get N le' = some (.Vlong (lr (0 : Nat))) ∧
    PTree.get jr.id.h le' = some (.Vint (Hash.ofBV h))) (J := fun _ _ _ _ _ => False) ?_ ?_ (n := 0) ⟨rfl, rfl, rfl, temps_gss _ _ _, ?_, ?_⟩
  · rintro n t e' le' m' ⟨rfl, rfl, rfl, gi, gn, gh⟩
    apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_if (v := Val.of_bool false) (b := false) (eval_bin (eval_tmp gi) (eval_tmp gn) rfl) rfl ?_
    apply wp_break
    apply wp_seq; apply wp_skip; apply wp_return_some_eval
    simp only [Exec.evalExpr, gh, typeof, free_empty]
    exact ⟨rfl, rfl, rfl⟩
  · exact fun _ _ _ _ _ h => h.elim
  · simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
  · simp (config := {decide := true}) only [le0, temps_gso, temps_gss]

abbrev hash0Fn (xi : ExternalCalls) (ge : genv) : Prop := ∀ v h, Calls xi ge jr.id.str_hash [tuint, tptr .Tvoid, tulong] tuint (hash0Spec v h)

/-- `sums(h, v, k)`: the sum of the pieces' bytes. -/
def sumsSpec (vb : block) (vo : Nat) (ps qs : List Pc) (h : BitVec 32) : FunSpec where
  pre args m := args = [.Vint (Hash.ofBV h), .Vptr vb (ofs vo), .Vint (ir ps.length)] ∧ Vec m vb vo (ps ++ qs)
  post _ m t v m' := t = E0 ∧ m' = m ∧ v = .Vint (Hash.ofBV (Hash.hash h (cat ps)))

theorem sums_ok (hl : VLayout ge) (hh : hashFn xi ge) (h0 : hash0Fn xi ge) (vb : block) (vo : Nat) (ps qs : List Pc) (h : BitVec 32) :
    Satisfies xi ge (.Internal jr.fn.sums) (sumsSpec vb vo ps qs h) := by
  let le0 := PTree.set KK (.Vint (ir ps.length)) (PTree.set VV (.Vptr vb (ofs vo)) (PTree.set HH (.Vint (Hash.ofBV h)) (create_undef_temps jr.fn.sums.fn_temps)))
  refine satisfies_internal (Entry := fun _ m₀ e le m => e = empty_env ∧ le = le0 ∧ m = m₀) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    exact ⟨empty_env, le0, m, ⟨.nil _, norepet_of_nodup (by decide), fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, .nil _ _, rfl⟩, rfl, rfl, rfl⟩
  rintro args m₀ ⟨rfl, hV⟩
  rw [triple_iff_wp]
  rintro e le m ⟨rfl, rfl, rfl⟩
  have hfew := hV.few
  have hfit := hV.fit
  rw [List.length_append] at hfew hfit
  rw [jr.fn.sums.fn_body_eq, sums_body]
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (v := .Vint (ir (0 : Nat))) rfl ?_
  let G := fun (le' : temp_env) (i : Nat) (k : BitVec 32) => PTree.get II le' = some (.Vint (ir i)) ∧ PTree.get KK le' = some (.Vint (ir ps.length)) ∧
    PTree.get VV le' = some (.Vptr vb (ofs vo)) ∧ PTree.get HH le' = some (.Vint (Hash.ofBV k))
  refine wp_loop (I := fun n t e' le' m' => t = E0 ∧ e' = empty_env ∧ m' = m ∧ ∃ i k, n = ps.length - i ∧ i ≤ ps.length ∧ Hash.hash h (cat ps) = Hash.hash k (cat (ps.drop i)) ∧ G le' i k)
    (J := fun n t e' le' m' => t = E0 ∧ e' = empty_env ∧ m' = m ∧ ∃ i k, n = ps.length - i ∧ i < ps.length ∧ Hash.hash h (cat ps) = Hash.hash k (cat (ps.drop (i + 1))) ∧ G le' i k) ?_ ?_
    (n := ps.length) ⟨rfl, rfl, rfl, 0, h, by simp, by simp, by simp, ?_⟩
  · rintro n t e' le' m' ⟨rfl, rfl, rfl, i, k, rfl, hi, hs, gi, gk, gv, gh⟩
    apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_if (v := Val.of_bool (decide (i < ps.length))) (b := decide (i < ps.length)) (eval_bin (eval_tmp gi) (eval_tmp gk) (lt_ir (by omega) (by omega))) (by simp [typeof]) ?_
    by_cases hlt : i < ps.length
    · rw [decide_eq_true hlt]; apply wp_skip
      apply wp_seq
      have hi' : i < (ps ++ qs).length := by rw [List.length_append]; omega
      have hp : (ps ++ qs)[i] = ps[i] := List.getElem_append_left hlt
      have e1 := hV.base i hi'; have e2 := hV.len i hi'; have ok := hV.ok _ (List.getElem_mem hi')
      rw [hp] at e1 e2 ok
      have ev := eval_viE (e := empty_env) (m := m') hl gv gi (by omega)
      have a1 : Exec.evalExpr ge empty_env le' m' (.Efield viE IB (tptr .Tvoid)) = some ps[i].v := (eval_fld hl.base rfl ev rfl (by omega)).trans e1
      have a2 : Exec.evalExpr ge empty_env le' m' (.Efield viE IL tulong) = some (.Vlong (lr ps[i].s.length)) := (eval_fld hl.len rfl ev rfl (by omega)).trans e2
      have next : ∀ {w}, w = Common.Values.val.Vint (Hash.ofBV (Hash.hash k ps[i].s)) → ∃ i' k', ps.length - i = ps.length - i' ∧ i' < ps.length ∧
          Hash.hash h (cat ps) = Hash.hash k' (cat (ps.drop (i' + 1))) ∧ G (PTree.set HH w (set_opttemp (some (idOf 221)) w le')) i' k' := fun {w} hw =>
        ⟨i, Hash.hash k ps[i].s, rfl, hlt, by
          rw [hs, List.drop_eq_getElem_cons hlt, cat_cons, Hash.hash_append], by
          subst hw
          refine ⟨?_, ?_, ?_, temps_gss _ _ _⟩ <;> (rw [temps_gso _ _ (by decide)]; show PTree.get _ (PTree.set _ _ _) = _; rw [temps_gso _ _ (by decide)]; assumption)⟩
      have cv : sem_cast ps[i].v (tptr .Tvoid) (tptr .Tvoid) m' = some ps[i].v := by
        rcases ok.ptr with ⟨b, o, h⟩ | ⟨n, h⟩ <;> rw [h] <;> rfl
      by_cases hz : ps[i].s = []
      · refine wp_calls (h0 ps[i].v k) (PTree.gempty _ _) (argsC (eval_tmp gh) rfl (argsC a1 cv (args1 a2 rfl))) (by rw [hz]; rfl) ?_
        rintro t v m2 ⟨rfl, rfl, rfl⟩
        exact wp_set (eval_tmp (temps_gss _ _ _)) ⟨rfl, rfl, rfl, next (by rw [hz]; rfl)⟩
      · obtain ⟨b, o, hv, hh1, hh2⟩ := ok.at_.resolve_left hz
        refine wp_calls (hh b (ofs o) ps[i].s k) (PTree.gempty _ _) (argsC (eval_tmp gh) rfl (argsC a1 cv (args1 a2 rfl))) ⟨by rw [hv]; rfl, hh1.bytes hh2, by omega⟩ ?_
        rintro t v m2 ⟨rfl, rfl, rfl⟩
        exact wp_set (eval_tmp (temps_gss _ _ _)) ⟨rfl, rfl, rfl, next rfl⟩
    · rw [decide_eq_false hlt]; apply wp_break
      apply wp_seq; apply wp_skip; apply wp_return_some_eval
      have : i = ps.length := by omega
      subst this
      simp only [Exec.evalExpr, gh, typeof, free_empty]
      exact ⟨rfl, rfl, by rw [hs, List.drop_length]; rfl⟩
  · rintro n t e' le' m' ⟨rfl, rfl, rfl, i, k, rfl, hi, hs, gi, gk, gv, gh⟩
    apply wp_seq; apply wp_skip
    refine wp_set (v := .Vint (ir ((i + 1 : Nat) : Int))) (eval_bin (eval_tmp gi) (w := .Vint (ir 1)) rfl ?_) ⟨ps.length - (i + 1), by omega, rfl, rfl, rfl, i + 1, k, rfl, hi, hs,
      temps_gss _ _ _, by rw [temps_gso _ _ (by decide)]; exact gk, by rw [temps_gso _ _ (by decide)]; exact gv, by rw [temps_gso _ _ (by decide)]; exact gh⟩
    show sem_binary_operation _ .Oadd _ tint _ tint _ = _
    rw [Exec.add_ii, ir_add]; rfl
  · refine ⟨temps_gss _ _ _, ?_, ?_, ?_⟩ <;> simp (config := {decide := true}) only [le0, temps_gso, temps_gss]

#print axioms sums_ok

end Homeros.Reader
