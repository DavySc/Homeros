import HomerosProof.QUni

/-! # `dec`, `uni_cp` and `uni_put16` (src/uni/uni.c) -/

namespace Homeros.Reader.Sq

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source
open Homeros.Tds (low point units)
open Homeros.Reader.Sv (retI)
open Homeros.U16 (len conts isCont)

variable {xi : ExternalCalls} {ge : genv} {A : Out xi} {tb : block} {f : function} {Q : Post} {e : env} {le : temp_env} {m m' m'' : mem}

/-- The code point of the character at `i`. -/
def pointAt (s : List UInt8) (i : Nat) : Nat := match s.drop i with | [] => 0 | a :: r => point a r

theorem pointAt_eq (s : List UInt8) (i : Nat) (h : i < s.length) : pointAt s i = match Homeros.lenAt s i with
    | 2 => (byte s i - 0xC0) * 64 + (byte s (i + 1) - 0x80)
    | 3 => ((byte s i - 0xE0) * 64 + (byte s (i + 1) - 0x80)) * 64 + (byte s (i + 2) - 0x80)
    | 4 => (((byte s i - 0xF0) * 64 + (byte s (i + 1) - 0x80)) * 64 + (byte s (i + 2) - 0x80)) * 64 + (byte s (i + 3) - 0x80)
    | _ => if byte s i < 0x80 then byte s i else 0xFFFD := by
  have hb : ∀ k, byte s (i + k) = byte (s.drop i) k := by intro k; simp [byte, List.getD_eq_getElem?_getD]
  have hb0 : byte s i = byte (s.drop i) 0 := hb 0
  have hne : s.drop i ≠ [] := by simp; omega
  simp only [pointAt, Homeros.lenAt, hb, hb0]
  generalize s.drop i = t at *
  match t with
  | [] => exact absurd rfl hne
  | a :: r => rfl

/-- What a length of more than one says about the bytes. -/
theorem lenAt_more {s : List UInt8} {i : Nat} (h : i < s.length) (h2 : Homeros.lenAt s i ≠ 1) :
    says (byte s i) = Homeros.lenAt s i ∧ i + Homeros.lenAt s i ≤ s.length ∧ ∀ j < Homeros.lenAt s i - 1, 128 ≤ byte s (i + (j + 1)) := by
  rw [lenAt_says s i h] at h2 ⊢
  split at h2
  · exact absurd rfl h2
  rename_i h3
  split at h2
  · exact absurd rfl h2
  rename_i h4
  rw [ite_eq_right h3, ite_eq_right h4]
  have h3 : ¬ (says (byte s i) = 0 ∨ s.length - i < says (byte s i)) := by simpa using h3
  refine ⟨rfl, by omega, fun j hj => ?_⟩
  have h4 : ∀ x < says (byte s i) - 1, stops (byte s (i + (x + 1))) = false := by simpa using h4
  have := h4 j hj
  simp only [stops, Bool.or_eq_false_iff, decide_eq_false_iff_not] at this
  omega

theorem lenAt_le (s : List UInt8) (i : Nat) (h : i < s.length) : 1 ≤ Homeros.lenAt s i ∧ Homeros.lenAt s i ≤ 4 ∧ i + Homeros.lenAt s i ≤ s.length := by
  by_cases h1 : Homeros.lenAt s i = 1
  · omega
  have := lenAt_more h h1
  have := says_le (byte s i)
  have h0 : Homeros.lenAt s i ≠ 0 := by rw [Homeros.lenAt_eq s i h]; repeat' split
                                        all_goals omega
  omega

/-! ## `dec` -/

abbrev uT : expr := tmp 82 tuint
abbrev si (k : Int) : expr := .Ebinop .Osub (sx (.Ebinop .Oadd iT (ci k tint) tulong)) (ci 128 tuint) tuint
abbrev s64 (a : expr) (k : Int) : expr := .Ebinop .Oadd (.Ebinop .Omul a (ci 64 tint) tuint) (si k) tuint
abbrev ltK (k : Int) (r : expr) : statement := skip1 (.Sifthenelse (.Ebinop .Oeq (tmp 110 tulong) (ci k tint) tint) (skip1 (.Sreturn (some r))) .Sskip)
abbrev ldE (k : Int) : expr := .Ebinop .Osub uT (ci k tint) tuint
kernel_rfl dec_body : sq.body.dec = .Ssequence (skip1 (.Sset (idOf 82) (sx iT))) (skip1 (.Ssequence (ltK 1 uT) (.Ssequence (ltK 2 (s64 (ldE 192) 1)) (.Ssequence (ltK 3 (s64 (s64 (ldE 224) 1) 2)) (skip1 (.Sreturn (some (s64 (s64 (s64 (ldE 240) 1) 2) 3))))))))

theorem subu {a k : Int} : sem_binary_operation ge.genv_cenv .Osub (.Vint (ir a)) tuint (.Vint (ir k)) tint m = some (.Vint (ir (a - k))) :=
  (rfl : _ = some (Common.Values.val.Vint (Lib.Integers.Int.sub (ir a) (ir k)))).trans (by rw [ir_sub])
theorem subb {a k : Int} : sem_binary_operation ge.genv_cenv .Osub (.Vint (ir a)) tuchar (.Vint (ir k)) tuint m = some (.Vint (ir (a - k))) :=
  (rfl : _ = some (Common.Values.val.Vint (Lib.Integers.Int.sub (ir a) (ir k)))).trans (by rw [ir_sub])
theorem mulu {a k : Int} : sem_binary_operation ge.genv_cenv .Omul (.Vint (ir a)) tuint (.Vint (ir k)) tint m = some (.Vint (ir (a * k))) :=
  (rfl : _ = some (Common.Values.val.Vint (Lib.Integers.Int.mul (ir a) (ir k)))).trans (by rw [ir_mul])
theorem adduu {a k : Int} : sem_binary_operation ge.genv_cenv .Oadd (.Vint (ir a)) tuint (.Vint (ir k)) tuint m = some (.Vint (ir (a + k))) :=
  (rfl : _ = some (Common.Values.val.Vint (Lib.Integers.Int.add (ir a) (ir k)))).trans (by rw [ir_add])
theorem addk {i k : Nat} (hk : k < 2 ^ 31) : sem_binary_operation ge.genv_cenv .Oadd (.Vlong (lr i)) tulong (.Vint (ir k)) tint m = some (.Vlong (lr (i + k : Nat))) := by
  refine (rfl : _ = some (Common.Values.val.Vlong (Lib.Integers.Int64.add (lr i) (Lib.Integers.Int64.repr (Lib.Integers.Int.signed (ir k)))))).trans ?_
  rw [signed_ir ⟨by omega, by omega⟩, lr_add]; rfl
theorem eqk {i k : Nat} (hi : i < 2 ^ 64) (hk : k < 2 ^ 31) : sem_binary_operation ge.genv_cenv .Oeq (.Vlong (lr i)) tulong (.Vint (ir k)) tint m = some (Val.of_bool (decide (i = k))) := by
  refine (rfl : _ = some (Val.of_bool (Lib.Integers.Int64.eq (lr i) (Lib.Integers.Int64.repr (Lib.Integers.Int.signed (ir k)))))).trans ?_
  rw [signed_ir ⟨by omega, by omega⟩, lr_eq hi (by omega)]

theorem ev_cu {n : Int} : Exec.evalExpr ge e le m (ci n tuint) = some (.Vint (ir n)) := by simp only [Exec.evalExpr]

theorem wp_retU {r : expr} {i : Lib.Integers.int} (hf : f.fn_return = tuint) (hr : Exec.evalExpr ge empty_env le m r = some (.Vint i)) (ht : typeof r = tuint) (h : Q.ret E0 (.Vint i) m) :
    Wp xi ge f (skip1 (.Sreturn (some r))) Q empty_env le m := by
  apply wp_seq; apply wp_skip; apply wp_return_some_eval
  rw [hr, hf, ht]
  exact h

def decSpec (b : block) (s : List UInt8) (i : Nat) : FunSpec where
  pre args m := args = [.Vptr b (ofs 0), .Vlong (lr s.length), .Vlong (lr i), .Vlong (lr (Homeros.lenAt s i))] ∧ Held m b 0 s ∧ i < s.length ∧ s.length < 2 ^ 63 ∧ (Homeros.lenAt s i = 1 → byte s i < 128)
  post _ m t v m' := t = E0 ∧ m' = m ∧ v = .Vint (ir (pointAt s i))

theorem dec_ok (b : block) (s : List UInt8) (i : Nat) : Satisfies xi ge (.Internal sq.fn.dec) (decSpec b s i) := by
  refine plain rfl (by decide) (by decide) ?_
  rintro args m ⟨rfl, h, hi, hn, h1⟩
  refine ⟨_, rfl, ?_⟩
  have hp := pointAt_eq s i hi
  have hle := lenAt_le s i hi
  have hmo := lenAt_more hi
  generalize Homeros.lenAt s i = k at *
  have g : Tmp (PTree.set (idOf 110) (.Vlong (lr k)) (PTree.set (idOf 91) (.Vlong (lr i)) (PTree.set (idOf 3) (.Vlong (lr s.length)) (PTree.set (idOf 2) (.Vptr b (ofs 0)) (create_undef_temps sq.fn.dec.fn_temps)))))
      ((idOf 110, .Vlong (lr k)) :: Ps b s.length i) := by
    intro x hx; simp only [List.mem_cons, List.not_mem_nil, or_false] at hx
    rcases hx with rfl | rfl | rfl | rfl <;> simp (config := {decide := true}) only [temps_gso, temps_gss]
  change Wp xi ge _ _ _ _ (PTree.set (idOf 110) _ (PTree.set (idOf 91) _ (PTree.set (idOf 3) _ (PTree.set (idOf 2) _ _)))) _
  revert g; generalize PTree.set (idOf 110) _ (PTree.set (idOf 91) _ (PTree.set (idOf 3) _ (PTree.set (idOf 2) _ _))) = le1; intro g
  rw [sq.fn.dec.fn_body_eq, dec_body]
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (eval_sx h g.tail.head (eval_tmp g.tail.tail.tail.head) rfl hi (by omega)) ?_
  have g1 := g.put (idOf 82) (.Vint (ir (byte s i))) rfl
  revert g1; generalize PTree.set (idOf 82) _ le1 = le2; intro g1
  have gs := g1.tail.tail.head
  have gi := g1.tail.tail.tail.tail.head
  have ex : ∀ {j : Nat}, i + j < s.length → j < 2 ^ 31 → Exec.evalExpr ge empty_env le2 m (si j) = some (.Vint (ir (byte s (i + j) - 128))) := fun hj h2 =>
    eval_bin (eval_sx h gs (eval_bin (eval_tmp gi) ev_ci (addk h2)) rfl hj (by omega)) ev_cu subb
  have e64 : ∀ {a : expr} {x : Int} {j : Nat}, Exec.evalExpr ge empty_env le2 m a = some (.Vint (ir x)) → typeof a = tuint → i + j < s.length → j < 2 ^ 31 →
      Exec.evalExpr ge empty_env le2 m (s64 a j) = some (.Vint (ir (x * 64 + (byte s (i + j) - 128)))) := fun ha ht hj h2 =>
    eval_bin (eval_bin ha ev_ci (by rw [ht]; exact mulu)) (ex hj h2) adduu
  have ld : ∀ {k : Int}, Exec.evalExpr ge empty_env le2 m (ldE k) = some (.Vint (ir (byte s i - k))) := eval_bin (eval_tmp g1.head) ev_ci subu
  have st : ∀ {j : Nat} {r : expr} {Q : Post}, j < 2 ^ 31 → (k = j → Wp xi ge sq.fn.dec (skip1 (.Sreturn (some r))) Q empty_env le2 m) → (k ≠ j → Q.normal E0 empty_env le2 m) →
      Wp xi ge sq.fn.dec (ltK j r) Q empty_env le2 m := by
    intro j r Q hj ha hb
    apply wp_seq; apply wp_skip
    refine wp_if (v := Val.of_bool (decide (k = j))) (b := decide (k = j)) (eval_bin (eval_tmp g1.tail.head) ev_ci (eqk (by omega) hj)) (by simp [typeof]) ?_
    by_cases hh : k = j
    · rw [decide_eq_true hh]; exact ha hh
    · rw [decide_eq_false hh]; exact wp_skip (hb hh)
  have sy : ∀ {k}, says (byte s i) = k → (k = 2 → 192 ≤ byte s i) ∧ (k = 3 → 224 ≤ byte s i) ∧ (k = 4 → 240 ≤ byte s i) := by
    intro k hk; unfold says at hk; repeat' split at hk
    all_goals omega
  apply wp_seq; apply wp_skip
  apply wp_seq
  refine st (j := 1) (by omega) (fun hk => ?_) fun hk1 => ?_
  · subst hk
    refine wp_retU rfl (eval_tmp g1.head) rfl ⟨rfl, rfl, ?_⟩
    rw [hp]; simp only [ite_eq_left (show byte s i < 0x80 from h1 rfl)]
  obtain ⟨h2, h3, h4⟩ := hmo hk1
  obtain ⟨y2, y3, y4⟩ := sy h2
  apply wp_seq
  refine st (j := 2) (by omega) (fun hk => ?_) fun hk2 => ?_
  · subst hk
    have := h4 0 (by omega); have := y2 rfl
    refine wp_retU rfl (e64 (j := 1) ld rfl (by omega) (by omega)) rfl ⟨rfl, rfl, ?_⟩
    rw [hp]; congr 2; simp only [Nat.zero_add, Int.natCast_add, Int.natCast_mul] at *; omega
  apply wp_seq
  refine st (j := 3) (by omega) (fun hk => ?_) fun hk3 => ?_
  · subst hk
    have := h4 0 (by omega); have := h4 1 (by omega); have := y3 rfl
    refine wp_retU rfl (e64 (j := 2) (e64 (j := 1) ld rfl (by omega) (by omega)) rfl (by omega) (by omega)) rfl ⟨rfl, rfl, ?_⟩
    rw [hp]; congr 2; simp only [Nat.zero_add, Nat.reduceAdd, Int.natCast_add, Int.natCast_mul] at *; omega
  obtain rfl : k = 4 := by omega
  have := h4 0 (by omega); have := h4 1 (by omega); have := h4 2 (by omega); have := y4 rfl
  refine wp_retU rfl (e64 (j := 3) (e64 (j := 2) (e64 (j := 1) ld rfl (by omega) (by omega)) rfl (by omega) (by omega)) rfl (by omega) (by omega)) rfl ⟨rfl, rfl, ?_⟩
  rw [hp]; congr 2; simp only [Nat.zero_add, Nat.reduceAdd, Int.natCast_add, Int.natCast_mul] at *; omega

#print axioms dec_ok

/-! ## `uni_cp` -/

def cpSpec (b : block) (s : List UInt8) (i : Nat) : FunSpec where
  pre args m := args = [.Vptr b (ofs 0), .Vlong (lr s.length), .Vlong (lr i)] ∧ Held m b 0 s ∧ i < s.length ∧ s.length < 2 ^ 63
  post _ m t v m' := t = E0 ∧ m' = m ∧ v = .Vint (ir (pointAt s i))

kernel_rfl cp_body : sq.body.uni_cp = .Ssequence (.Ssequence (skip1 (.Scall (some (idOf 166)) (.Evar (idOf 121) (tfun [up, tulong, tulong] tulong)) [tmp 2 up, tmp 3 tulong, iT])) (.Sset (idOf 110) (tmp 166 tulong)))
  (.Ssequence (.Ssequence (skip1 (.Sifthenelse (.Ebinop .Oeq (tmp 110 tulong) (ci 1 tint) tint) (skip1 (.Sset (idOf 167) (.Ecast (.Ebinop .Oge (sx iT) (ci 128 tint) tint) tbool))) (.Sset (idOf 167) (ci 0 tint))))
    (.Sifthenelse (tmp 167 tint) (skip1 (.Sset (idOf 168) (.Ecast (ci 65533 tint) tuint)))
      (.Ssequence (skip1 (.Scall (some (idOf 169)) (.Evar (idOf 123) (tfun [up, tulong, tulong, tulong] tuint)) [tmp 2 up, tmp 3 tulong, iT, tmp 110 tulong])) (.Sset (idOf 168) (.Ecast (tmp 169 tuint) tuint)))))
  (.Sreturn (some (tmp 168 tuint))))

theorem wp_retV {r : expr} {i : Lib.Integers.int} (hf : f.fn_return = tuint) (hr : Exec.evalExpr ge empty_env le m r = some (.Vint i)) (ht : typeof r = tuint) (h : Q.ret E0 (.Vint i) m) :
    Wp xi ge f (.Sreturn (some r)) Q empty_env le m := by
  apply wp_return_some_eval
  rw [hr, hf, ht]
  exact h

def Lens (xi : ExternalCalls) (ge : genv) : Prop := ∀ b s i, Calls xi ge (idOf 121) [up, tulong, tulong] tulong (lenSpec b s i)
def Decs (xi : ExternalCalls) (ge : genv) : Prop := ∀ b s i, Calls xi ge (idOf 123) [up, tulong, tulong, tulong] tuint (decSpec b s i)

theorem cp_ok (N : Lens xi ge) (D : Decs xi ge) (b : block) (s : List UInt8) (i : Nat) : Satisfies xi ge (.Internal sq.fn.uni_cp) (cpSpec b s i) := by
  refine plain rfl (by decide) (by decide) ?_
  rintro args m ⟨rfl, h, hi, hn⟩
  refine ⟨_, rfl, ?_⟩
  have g : Tmp (PTree.set (idOf 91) (.Vlong (lr i)) (PTree.set (idOf 3) (.Vlong (lr s.length)) (PTree.set (idOf 2) (.Vptr b (ofs 0)) (create_undef_temps sq.fn.uni_cp.fn_temps)))) (Ps b s.length i) := by
    intro x hx; simp only [List.mem_cons, List.not_mem_nil, or_false] at hx
    rcases hx with rfl | rfl | rfl <;> simp (config := {decide := true}) only [temps_gso, temps_gss]
  change Wp xi ge _ _ _ _ (PTree.set (idOf 91) _ (PTree.set (idOf 3) _ (PTree.set (idOf 2) _ _))) _
  revert g; generalize PTree.set (idOf 91) _ (PTree.set (idOf 3) _ (PTree.set (idOf 2) _ _)) = le1; intro g
  have hle := lenAt_le s i hi
  have hb := byte_lt s i
  rw [sq.fn.uni_cp.fn_body_eq, cp_body]
  apply wp_seq; apply wp_seq
  refine wp_calls (N b s i) (nov _) (argsC (eval_tmp g.head) rfl (argsC (eval_tmp g.tail.head) rfl (args1 (eval_tmp g.tail.tail.head) rfl))) ⟨rfl, h, hi, hn⟩ ?_
  rintro t v m1 ⟨rfl, rfl, rfl⟩
  refine wp_set (eval_tmp (temps_gss _ _ _)) ?_
  have g1 := (g.set (idOf 166) (.Vlong (lr (Homeros.lenAt s i))) rfl).put (idOf 110) (.Vlong (lr (Homeros.lenAt s i))) rfl
  change Wp xi ge _ _ _ _ (PTree.set (idOf 110) _ (PTree.set (idOf 166) _ _)) _
  revert g1; generalize PTree.set (idOf 110) _ (PTree.set (idOf 166) _ _) = le2; intro g1
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
  have hset : ∀ {Q : Post}, Q.normal E0 empty_env (PTree.set (idOf 167) (Val.of_bool (decide (Homeros.lenAt s i = 1) && !decide (byte s i < 128))) le2) m1 →
      Wp xi ge sq.fn.uni_cp (.Sifthenelse (.Ebinop .Oeq (tmp 110 tulong) (ci 1 tint) tint) (skip1 (.Sset (idOf 167) (.Ecast (.Ebinop .Oge (sx iT) (ci 128 tint) tint) tbool))) (.Sset (idOf 167) (ci 0 tint))) Q empty_env le2 m1 := by
    intro Q hq
    refine wp_if (v := Val.of_bool (decide (Homeros.lenAt s i = 1))) (b := decide (Homeros.lenAt s i = 1)) (eval_bin (eval_tmp g1.head) ev_ci (eqk (k := 1) (by omega) (by omega))) (by simp [typeof]) ?_
    by_cases h1 : Homeros.lenAt s i = 1
    · rw [decide_eq_true h1] at hq ⊢
      apply wp_seq; apply wp_skip
      exact wp_set (eval_cast (eval_bin (eval_sx h g1.tail.head (eval_tmp g1.tail.tail.tail.head) rfl hi (by omega)) ev_ci (gec hb (k := 128) (by omega))) (Homeros.Reader.of_boolT _)) hq
    · rw [decide_eq_false h1] at hq ⊢
      exact wp_set (v := .Vint (ir 0)) ev_ci hq
  refine hset ?_
  have g2 := g1.put (idOf 167) (Val.of_bool (decide (Homeros.lenAt s i = 1) && !decide (byte s i < 128))) rfl
  revert g2; generalize PTree.set (idOf 167) _ le2 = le3; intro g2
  refine wp_if (b := decide (Homeros.lenAt s i = 1) && !decide (byte s i < 128)) (eval_tmp g2.head) (by simp [typeof]) ?_
  cases hc : decide (Homeros.lenAt s i = 1) && !decide (byte s i < 128) with
  | true =>
    have hc : Homeros.lenAt s i = 1 ∧ ¬ byte s i < 128 := by simpa using hc
    apply wp_seq; apply wp_skip
    refine wp_set (eval_cast (v := .Vint (ir 65533)) ev_ci rfl) ?_
    refine wp_retV rfl (eval_tmp (temps_gss _ _ _)) rfl ⟨rfl, rfl, ?_⟩
    rw [pointAt_eq s i hi, hc.1]; simp only [ite_eq_right (show ¬ byte s i < 0x80 from hc.2)]; rfl
  | false =>
    have hc : Homeros.lenAt s i = 1 → byte s i < 128 := by simpa using hc
    apply wp_seq
    refine wp_calls (D b s i) (nov _) (argsC (eval_tmp g2.tail.tail.head) rfl (argsC (eval_tmp g2.tail.tail.tail.head) rfl (argsC (eval_tmp g2.tail.tail.tail.tail.head) rfl (args1 (eval_tmp g2.tail.head) rfl)))) ⟨rfl, h, hi, hn, hc⟩ ?_
    rintro t v m2 ⟨rfl, rfl, rfl⟩
    refine wp_set (eval_cast (eval_tmp (temps_gss _ _ _)) rfl) ?_
    exact wp_retV rfl (eval_tmp (temps_gss _ _ _)) rfl ⟨rfl, rfl, rfl⟩

#print axioms cp_ok

/-! ## `uni_put16` -/

/-- One or two units in `w`. -/
def putSpec (b : block) (c : Nat) : FunSpec where
  pre args m := args = [.Vptr b (ofs 0), .Vint (ir c)] ∧ Room m b 0 4 ∧ c < 2 ^ 23
  post _ m t v m' := t = E0 ∧ Wrote b 0 4 m m' ∧ v = .Vint (ir (units c).length) ∧ ∀ x < (units c).length, Mem.load .Mint16unsigned m' b (zOfInt (2 * x : Nat)) = some (.Vint (ir ((units c).getD x 0)))

abbrev wx (k : Int) : expr := .Ederef (.Ebinop .Oadd (tmp 105 (tptr tushort)) (ci k tint) (tptr tushort)) tushort
abbrev hiE : expr := .Ebinop .Osub uT (ci 65536 tint) tuint
kernel_rfl put_body : sq.body.uni_put16 = .Ssequence (skip1 (.Sifthenelse (.Ebinop .Olt uT (ci 65536 tint) tint) (.Ssequence (skip1 (.Sassign (wx 0) (.Ecast uT tushort))) (retI 1)) .Sskip))
  (.Ssequence (skip1 (.Sassign (wx 0) (.Ecast (.Ebinop .Oadd (ci 55296 tint) (.Ebinop .Odiv hiE (ci 1024 tint) tuint) tuint) tushort)))
  (.Ssequence (skip1 (.Sassign (wx 1) (.Ecast (.Ebinop .Oadd (ci 56320 tint) (.Ebinop .Omod hiE (ci 1024 tint) tuint) tuint) tushort))) (retI 2)))

theorem usg {a : Nat} (h : a < 2 ^ 32) : intOfZ (Lib.Integers.Int.unsigned (ir a)) = a := by rw [intOfZ_Int_unsigned, toNat_ir (by omega) (by omega)]; simp

theorem zext16 (a : Nat) (h : a < 65536) : Lib.Integers.Int.zero_ext (zOfInt 16) (ir a) = ir a := by
  apply bv32_inj.1; apply BitVec.eq_of_toNat_eq
  have := Lib.Integers.Int.zero_ext_mod_proof_api (zOfInt 16) (ir a) ⟨by change (0 : _root_.Int) ≤ 16; omega, by change (16 : _root_.Int) < 32; omega⟩
  have hx := usg (a := a) (by omega)
  rw [ZArith.BinInt.Z.mod_small _ _ ⟨by change (0 : _root_.Int) ≤ intOfZ _; omega, by change intOfZ _ < (65536 : _root_.Int); omega⟩] at this
  have h2 := congrArg intOfZ this
  rw [intOfZ_Int_unsigned, intOfZ_Int_unsigned] at h2
  exact Int.ofNat_inj.1 h2

theorem divu10 {a : Nat} (h : a < 2 ^ 32) : sem_binary_operation ge.genv_cenv .Odiv (.Vint (ir a)) tuint (.Vint (ir 1024)) tint m = some (.Vint (ir (a / 1024 : Nat))) := by
  refine (rfl : _ = some (Common.Values.val.Vint (Lib.Integers.Int.repr (ZArith.BinInt.Z.div (Lib.Integers.Int.unsigned (ir a)) (Lib.Integers.Int.unsigned (ir (1024 : Nat))))))).trans ?_
  refine congrArg (fun z => some (Common.Values.val.Vint (Lib.Integers.Int.repr z))) (intOfZ_injective ?_)
  simp only [ZArith.BinInt.Z.div, usg h, usg (show 1024 < 2 ^ 32 by omega), intOfZ_zOfInt]; show (a : Int) / 1024 = _; omega
theorem modu10 {a : Nat} (h : a < 2 ^ 32) : sem_binary_operation ge.genv_cenv .Omod (.Vint (ir a)) tuint (.Vint (ir 1024)) tint m = some (.Vint (ir (a % 1024 : Nat))) := by
  refine (rfl : _ = some (Common.Values.val.Vint (Lib.Integers.Int.repr (ZArith.BinInt.Z.modulo (Lib.Integers.Int.unsigned (ir a)) (Lib.Integers.Int.unsigned (ir (1024 : Nat))))))).trans ?_
  refine congrArg (fun z => some (Common.Values.val.Vint (Lib.Integers.Int.repr z))) (intOfZ_injective ?_)
  simp only [ZArith.BinInt.Z.modulo, usg h, usg (show 1024 < 2 ^ 32 by omega), intOfZ_zOfInt]; show (a : Int) % 1024 = _; omega
theorem addiu {a k : Int} : sem_binary_operation ge.genv_cenv .Oadd (.Vint (ir a)) tint (.Vint (ir k)) tuint m = some (.Vint (ir (a + k))) :=
  (rfl : _ = some (Common.Values.val.Vint (Lib.Integers.Int.add (ir a) (ir k)))).trans (by rw [ir_add])

theorem subk {c k : Nat} (h : k ≤ c) : sem_binary_operation ge.genv_cenv .Osub (.Vint (ir c)) tuint (.Vint (ir k)) tint m = some (.Vint (ir (c - k : Nat))) := subu.trans (by rw [Int.ofNat_sub h])
theorem ltu16 {c k : Nat} (h : c < 2 ^ 32) (hk : k < 2 ^ 32 := by omega) : sem_binary_operation ge.genv_cenv .Olt (.Vint (ir c)) tuint (.Vint (ir k)) tint m = some (Val.of_bool (decide (c < k))) :=
  (rfl : _ = some (Val.of_bool (Lib.Integers.Int.ltu (ir c) (ir k)))).trans (by rw [ir_ltu h hk])

theorem addin {a k : Nat} : sem_binary_operation ge.genv_cenv .Oadd (.Vint (ir a)) tint (.Vint (ir k)) tuint m = some (.Vint (ir (a + k : Nat))) := addiu.trans (by rw [Int.natCast_add])

/-- A unit stored. -/
theorem wp_us {a : expr} {b : block} {k v : Nat} (g : PTree.get (idOf 105) le = some (.Vptr b (ofs 0))) (hk : k < 2) (hr : Room m b 0 4) (hv : v < 65536)
    (ha : Exec.evalExpr ge e le m a = some (.Vint (ir v))) (ht : typeof a = tuint)
    (hq : ∀ m', Wrote b (2 * k) 2 m m' → Mem.load .Mint16unsigned m' b (zOfInt (2 * k : Nat)) = some (.Vint (ir v)) → Q.normal E0 e le m') : Wp xi ge f (skip1 (.Sassign (wx k) (.Ecast a tushort))) Q e le m := by
  obtain ⟨m', hs, hW, hl, -⟩ := store_ok .Mint16unsigned (.Vint (ir v)) (n := 2) rfl (show Room m b (2 * k) 2 from fun i hi => hr i ⟨by have := hi.1; omega, by have := hi.2; omega⟩)
    (by show 2 * k % 2 = 0; omega)
  have hc : sem_cast (.Vint (ir v)) tuint tushort m = some (.Vint (ir v)) := congrArg (fun x => some (Common.Values.val.Vint x)) (zext16 v hv)
  have hl : Mem.load .Mint16unsigned m' b (zOfInt (2 * k : Nat)) = some (.Vint (ir v)) := hl.trans (congrArg (fun x => some (Common.Values.val.Vint x)) (zext16 v hv))
  have hx : ∀ {m}, Exec.evalExpr ge e le m (.Ebinop .Oadd (tmp 105 (tptr tushort)) (ci k tint) (tptr tushort)) = some (.Vptr b (ofs (2 * k))) := eval_bin (eval_tmp g) ev_ci (by
    match k, hk with
    | 0, _ => rfl
    | 1, _ => rfl)
  apply wp_seq; apply wp_skip
  refine wp_assign (loc := b) (ofs := ofs (2 * k)) (bf := .Full) ?_ (eval_cast ha (by rw [ht]; exact hc)) rfl ?_ (hq m' hW hl)
  · simp only [Exec.evalLvalue, hx]
  · show Mem.store _ _ _ (Ptrofs.unsigned _) _ = _
    rw [unsigned_ofs (by omega)]; exact (congrArg (fun x => Mem.store .Mint16unsigned m b (zOfInt (2 * k : Nat)) (Common.Values.val.Vint x)) (zext16 v hv)).trans hs

theorem units_lo {c : Nat} (h : c < 65536) : units c = [c] := by unfold units; rw [ite_eq_left h]
theorem units_hi {c : Nat} (h : ¬ c < 65536) : units c = [0xD800 + (c - 0x10000) / 0x400, 0xDC00 + (c - 0x10000) % 0x400] := by unfold units; rw [ite_eq_right h]

theorem put_ok (b : block) (c : Nat) : Satisfies xi ge (.Internal sq.fn.uni_put16) (putSpec b c) := by
  refine plain rfl (by decide) (by decide) ?_
  rintro args m ⟨rfl, hr, hc⟩
  refine ⟨_, rfl, ?_⟩
  have g : Tmp (PTree.set (idOf 82) (.Vint (ir c)) (PTree.set (idOf 105) (.Vptr b (ofs 0)) (create_undef_temps sq.fn.uni_put16.fn_temps))) [(idOf 82, .Vint (ir c)), (idOf 105, .Vptr b (ofs 0))] := by
    intro x hx; simp only [List.mem_cons, List.not_mem_nil, or_false] at hx
    rcases hx with rfl | rfl <;> simp (config := {decide := true}) only [temps_gso, temps_gss]
  change Wp xi ge _ _ _ _ (PTree.set (idOf 82) _ (PTree.set (idOf 105) _ _)) _
  revert g; generalize PTree.set (idOf 82) _ (PTree.set (idOf 105) _ _) = le1; intro g
  rw [sq.fn.uni_put16.fn_body_eq, put_body]
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool (decide (c < 65536))) (b := decide (c < 65536)) (eval_bin (eval_tmp g.head) ev_ci (ltu16 (k := 65536) (by omega))) (by simp [typeof]) ?_
  by_cases h1 : c < 65536
  · rw [decide_eq_true h1]
    apply wp_seq
    refine wp_us (k := 0) g.tail.head (by omega) hr h1 (eval_tmp g.head) rfl fun m1 w1 l1 => ?_
    have hu : units c = [c] := units_lo h1
    refine wp_ret1 rfl ev_ci rfl ⟨rfl, w1.mono fun _ _ h => ⟨h.1, by have := h.2.1; omega, by have := h.2.2; omega⟩, by rw [hu]; rfl, ?_⟩
    rw [hu]; intro x hx
    obtain rfl : x = 0 := by simpa using hx
    exact l1
  rw [decide_eq_false h1]
  apply wp_skip
  have eh : ∀ {m}, Exec.evalExpr ge empty_env le1 m hiE = some (.Vint (ir (c - 65536 : Nat))) := eval_bin (eval_tmp g.head) ev_ci (subk (k := 65536) (by omega))
  apply wp_seq
  refine wp_us (k := 0) (v := 0xD800 + (c - 65536) / 1024) g.tail.head (by omega) hr (by omega) (eval_bin ev_ci (eval_bin eh ev_ci (divu10 (by omega))) (addin (a := 0xD800))) rfl fun m1 w1 l1 => ?_
  apply wp_seq
  refine wp_us (k := 1) (v := 0xDC00 + (c - 65536) % 1024) g.tail.head (by omega) (hr.keep w1) (by omega) (eval_bin ev_ci (eval_bin eh ev_ci (modu10 (by omega))) (addin (a := 0xDC00))) rfl fun m2 w2 l2 => ?_
  have hu : units c = [0xD800 + (c - 0x10000) / 0x400, 0xDC00 + (c - 0x10000) % 0x400] := units_hi h1
  refine wp_ret1 rfl ev_ci rfl ⟨rfl, (w1.mono fun _ _ h => ⟨h.1, by have := h.2.1; omega, by have := h.2.2; omega⟩).trans (w2.mono fun _ _ h => ⟨h.1, by have := h.2.1; omega, by have := h.2.2; omega⟩), by rw [hu]; rfl, ?_⟩
  rw [hu]; intro x hx
  match x, (show x < 2 from hx) with
  | 0, _ => rw [List.getD_cons_zero]; exact w2.load l1 (n := 2) rfl fun i hi h => by have := hi.2; have := h.2.1; omega
  | 1, _ => rw [List.getD_cons_succ, List.getD_cons_zero]; exact l2

#print axioms put_ok
end Homeros.Reader.Sq
