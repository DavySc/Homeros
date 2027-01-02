import HomerosProof.QNum
import HomerosProof.Main

/-! # `uni_len`, `uni_cp` and `uni_put16` (src/uni/uni.c) -/

namespace Homeros.Reader.Sq

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source
open Homeros.Reader.Sv (nullP ld8 retI dbl wp_retI adr)
open Homeros.Tds (low)
open Homeros.U16 (len conts isCont)

variable {xi : ExternalCalls} {ge : genv} {A : Out xi} {tb : block} {f : function} {Q : Post} {e : env} {le : temp_env} {m m' m'' : mem}

/-! ## The length of a character, as the C tests it -/

/-- What the first byte says. -/
def says (c : Nat) : Nat := if c < 128 then 1 else if c < 192 then 0 else if c < 224 then 2 else if c < 240 then 3 else if c < 248 then 4 else 0
/-- A byte that does not continue a character. -/
def stops (c : Nat) : Bool := decide (c < 128) || !decide (c < 192)

theorem says_le (c : Nat) : says c ≤ 4 := by unfold says; repeat' split
                                             all_goals omega

private theorem says_len (l a b c d : Nat) :
    (if !decide (a < 240) && decide (a < 248) && !decide (l < 4) && !decide (b < 128) && decide (b < 192) && !decide (c < 128) && decide (c < 192) && !decide (d < 128) && decide (d < 192) then 4
      else if !decide (a < 224) && decide (a < 240) && !decide (l < 3) && !decide (b < 128) && decide (b < 192) && !decide (c < 128) && decide (c < 192) then 3
      else if !decide (a < 192) && decide (a < 224) && !decide (l < 2) && !decide (b < 128) && decide (b < 192) then 2 else 1) =
    if decide (says a = 0) || decide (l < says a) then 1 else if (List.range (says a - 1)).any (fun j => stops ([b, c, d].getD j 0)) then 1 else says a := by
  by_cases h1 : a < 128
  · have : a < 192 := by omega
    have : a < 224 := by omega
    have : a < 240 := by omega
    simp [says, *]
  by_cases h2 : a < 192
  · have : a < 224 := by omega
    have : a < 240 := by omega
    simp [says, *]
  by_cases h3 : a < 224
  · have : a < 240 := by omega
    by_cases hl : l < 2 <;> by_cases h4 : b < 128 <;> by_cases h5 : b < 192 <;> simp [says, stops, *, List.range_succ]
  by_cases h4 : a < 240
  · by_cases hl : l < 3 <;> by_cases h5 : b < 128 <;> by_cases h6 : b < 192 <;> by_cases h7 : c < 128 <;> by_cases h8 : c < 192 <;> simp [says, stops, *, List.range_succ]
  by_cases h5 : a < 248
  · by_cases hl : l < 4
    · simp [says, *]
    by_cases h5 : b < 128 <;> by_cases h6 : b < 192 <;> by_cases h7 : c < 128 <;> by_cases h8 : c < 192 <;> by_cases h9 : d < 128 <;> by_cases h10 : d < 192 <;> simp [says, stops, *, List.range_succ]
  · simp [says, *]

theorem lenAt_says (s : List UInt8) (i : Nat) (h : i < s.length) : Homeros.lenAt s i =
    if decide (says (byte s i) = 0) || decide (s.length - i < says (byte s i)) then 1 else if (List.range (says (byte s i) - 1)).any (fun j => stops (byte s (i + (j + 1)))) then 1 else says (byte s i) := by
  have hr : (List.range (says (byte s i) - 1)).any (fun j => stops (byte s (i + (j + 1)))) = (List.range (says (byte s i) - 1)).any (fun j => stops ([byte s (i + 1), byte s (i + 2), byte s (i + 3)].getD j 0)) := by
    rw [Bool.eq_iff_iff, List.any_eq_true, List.any_eq_true]
    refine exists_congr fun j => and_congr_right fun hj => ?_
    have h1 := List.mem_range.1 hj
    have h2 := says_le (byte s i)
    match j, (show j < 3 by omega) with
    | 0, _ => rfl
    | 1, _ => rfl
    | 2, _ => rfl
  rw [Homeros.lenAt_eq s i h, hr]
  exact says_len (s.length - i) (byte s i) (byte s (i + 1)) (byte s (i + 2)) (byte s (i + 3))

/-! ## Its body -/

abbrev up : type := tptr tuchar
abbrev sx (i : expr) : expr := .Ederef (.Ebinop .Oadd (tmp 2 up) i up) tuchar
abbrev cT : expr := tmp 82 tuchar
abbrev castN : Nat → Int → statement
  | 0, k => skip1 (.Sset (idOf 165) (.Ecast (ci k tint) tint))
  | n + 1, k => .Ssequence (castN n k) (.Sset (idOf 165) (.Ecast (tmp 165 tint) tint))
abbrev ltS (k : Int) (a b : statement) : statement := skip1 (.Sifthenelse (.Ebinop .Olt cT (ci k tint) tint) a b)
abbrev saysS : statement := ltS 128 (castN 0 1) (ltS 192 (castN 1 0) (ltS 224 (castN 2 2) (ltS 240 (castN 3 3) (ltS 248 (castN 4 4) (castN 4 0)))))
abbrev ijE : expr := .Ebinop .Oadd iT (tmp 116 tulong) tulong
abbrev contL : statement := .Sloop (.Ssequence (skip1 (.Sifthenelse (.Ebinop .Olt (tmp 116 tulong) (tmp 110 tulong) tint) .Sskip .Sbreak))
  (.Ssequence (skip1 (orS 167 (.Ebinop .Olt (sx ijE) (ci 128 tint) tint) (.Ebinop .Oge (sx ijE) (ci 192 tint) tint))) (thenRet 167 (ci 1 tint))))
  (skip1 (.Sset (idOf 116) (.Ebinop .Oadd (tmp 116 tulong) (ci 1 tint) tulong)))
kernel_rfl len_body : sq.body.uni_len = .Ssequence (skip1 (.Sset (idOf 82) (.Ecast (sx iT) tuchar)))
  (.Ssequence (.Ssequence saysS (.Sset (idOf 110) (.Ecast (tmp 165 tint) tulong)))
  (.Ssequence (.Ssequence (skip1 (orS 166 (.Ebinop .Oeq (tmp 110 tulong) (ci 0 tint) tint) (.Ebinop .Ogt (tmp 110 tulong) (.Ebinop .Osub (tmp 3 tulong) iT tulong) tint))) (thenRet 166 (ci 1 tint)))
  (.Ssequence (.Ssequence (skip1 (.Sset (idOf 116) (.Ecast (ci 1 tint) tulong))) contL) (skip1 (.Sreturn (some (tmp 110 tulong)))))))

/-! ## Reading it -/

abbrev Ps (b : block) (n i : Nat) : List (ident × val) := [(idOf 2, .Vptr b (ofs 0)), (idOf 3, .Vlong (lr n)), (idOf 91, .Vlong (lr i))]

theorem addu {b : block} {p i : Nat} : sem_binary_operation ge.genv_cenv .Oadd (.Vptr b (ofs p)) up (.Vlong (lr i)) tulong m = some (.Vptr b (ofs (p + i))) := addc (ge := ge) (m := m)

theorem eval_sx {b : block} {s : List UInt8} {x : expr} {i : Nat} (h : Held m b 0 s) (g : PTree.get (idOf 2) le = some (.Vptr b (ofs 0))) (hx : Exec.evalExpr ge e le m x = some (.Vlong (lr i)))
    (ht : typeof x = tulong) (hi : i < s.length) (hs : s.length < 2 ^ 64) : Exec.evalExpr ge e le m (sx x) = some (.Vint (ir (byte s i))) := by
  have h1 : Exec.evalExpr ge e le m (.Ebinop .Oadd (tmp 2 up) x up) = some (.Vptr b (ofs (0 + i))) := eval_bin (eval_tmp g) hx (by rw [ht]; exact addu)
  simp only [Exec.evalExpr] at h1 ⊢
  simp only [h1]
  show Mem.load .Mint8unsigned m b (Ptrofs.unsigned (ofs (0 + i))) = _
  rw [unsigned_ofs (by omega)]; exact h.byte_at hi

theorem ltc {a k : Nat} (ha : a < 256) (hk : k < 256) : sem_binary_operation ge.genv_cenv .Olt (.Vint (ir a)) tuchar (.Vint (ir k)) tint m = some (Val.of_bool (decide (a < k))) := by
  rw [Homeros.lt_ci, ir_lt ⟨by omega, by omega⟩ ⟨by omega, by omega⟩]; congr 3; exact propext Int.ofNat_lt
theorem gec {a k : Nat} (ha : a < 256) (hk : k < 256) : sem_binary_operation ge.genv_cenv .Oge (.Vint (ir a)) tuchar (.Vint (ir k)) tint m = some (Val.of_bool (!decide (a < k))) := by
  refine (rfl : _ = some (Val.of_bool (!Lib.Integers.Int.lt (ir a) (ir k)))).trans ?_
  rw [ir_lt ⟨by omega, by omega⟩ ⟨by omega, by omega⟩]; congr 4; exact propext Int.ofNat_lt

theorem wp_castN {k : Nat} : ∀ n {Q : Post}, (∀ le', (∀ i, i ≠ idOf 165 → PTree.get i le' = PTree.get i le) → PTree.get (idOf 165) le' = some (.Vint (ir k)) → Q.normal E0 e le' m) → Wp xi ge f (castN n k) Q e le m
  | 0, _, h => by apply wp_seq; apply wp_skip; exact wp_set (eval_cast ev_ci rfl) (h _ (fun i hi => temps_gso _ _ hi) (temps_gss _ _ _))
  | n + 1, _, h => by
    apply wp_seq
    exact wp_castN n fun le' h1 h2 => wp_set (eval_cast (eval_tmp h2) rfl) (h _ (fun i hi => (temps_gso _ _ hi).trans (h1 i hi)) (temps_gss _ _ _))

theorem wp_says {c : Nat} (hc : c < 256) (g : PTree.get (idOf 82) le = some (.Vint (ir c)))
    (h : ∀ le', (∀ i, i ≠ idOf 165 → PTree.get i le' = PTree.get i le) → PTree.get (idOf 165) le' = some (.Vint (ir (says c))) → Q.normal E0 e le' m) : Wp xi ge f saysS Q e le m := by
  have st : ∀ {k : Nat} {a b : statement}, k < 256 → (c < k → Wp xi ge f a Q e le m) → (¬ c < k → Wp xi ge f b Q e le m) → Wp xi ge f (ltS k a b) Q e le m := by
    intro k a b hk h1 h2
    apply wp_seq; apply wp_skip
    refine wp_if (v := Val.of_bool (decide (c < k))) (b := decide (c < k)) (eval_bin (eval_tmp g) ev_ci (ltc hc hk)) (by simp [typeof]) ?_
    by_cases hh : c < k
    · rw [decide_eq_true hh]; exact h1 hh
    · rw [decide_eq_false hh]; exact h2 hh
  unfold says at h
  refine st (k := 128) (by omega) (fun h1 => ?_) fun h1 => st (k := 192) (by omega) (fun h2 => ?_) fun h2 => st (k := 224) (by omega) (fun h3 => ?_) fun h3 => st (k := 240) (by omega) (fun h4 => ?_) fun h4 =>
    st (k := 248) (by omega) (fun h5 => ?_) fun h5 => ?_
  · rw [ite_eq_left h1] at h; exact wp_castN (k := 1) _ h
  · rw [ite_eq_right h1, ite_eq_left h2] at h; exact wp_castN (k := 0) _ h
  · rw [ite_eq_right h1, ite_eq_right h2, ite_eq_left h3] at h; exact wp_castN (k := 2) _ h
  · rw [ite_eq_right h1, ite_eq_right h2, ite_eq_right h3, ite_eq_left h4] at h; exact wp_castN (k := 3) _ h
  · rw [ite_eq_right h1, ite_eq_right h2, ite_eq_right h3, ite_eq_right h4, ite_eq_left h5] at h; exact wp_castN (k := 4) _ h
  · rw [ite_eq_right h1, ite_eq_right h2, ite_eq_right h3, ite_eq_right h4, ite_eq_right h5] at h; exact wp_castN (k := 0) _ h

def lenSpec (b : block) (s : List UInt8) (i : Nat) : FunSpec where
  pre args m := args = [.Vptr b (ofs 0), .Vlong (lr s.length), .Vlong (lr i)] ∧ Held m b 0 s ∧ i < s.length ∧ s.length < 2 ^ 63
  post _ m t v m' := t = E0 ∧ m' = m ∧ v = .Vlong (lr (Homeros.lenAt s i))

theorem wp_retL {r : expr} {v w : val} (hf : f.fn_return = tulong) (hr : Exec.evalExpr ge empty_env le m r = some v) (hc : sem_cast v (typeof r) tulong m = some w) (h : Q.ret E0 w m) :
    Wp xi ge f (skip1 (.Sreturn (some r))) Q empty_env le m := by
  apply wp_seq; apply wp_skip; apply wp_return_some_eval
  rw [hr, hf]; simp only [hc]
  exact h

theorem len_ok (b : block) (s : List UInt8) (i : Nat) : Satisfies xi ge (.Internal sq.fn.uni_len) (lenSpec b s i) := by
  refine plain rfl (by decide) (by decide) ?_
  rintro args m ⟨rfl, h, hi, hn⟩
  refine ⟨_, rfl, ?_⟩
  have g : Tmp (PTree.set (idOf 91) (.Vlong (lr i)) (PTree.set (idOf 3) (.Vlong (lr s.length)) (PTree.set (idOf 2) (.Vptr b (ofs 0)) (create_undef_temps sq.fn.uni_len.fn_temps)))) (Ps b s.length i) := by
    intro x hx; simp only [List.mem_cons, List.not_mem_nil, or_false] at hx
    rcases hx with rfl | rfl | rfl <;> simp (config := {decide := true}) only [temps_gso, temps_gss]
  change Wp xi ge _ _ _ _ (PTree.set (idOf 91) _ (PTree.set (idOf 3) _ (PTree.set (idOf 2) _ _))) _
  revert g; generalize PTree.set (idOf 91) _ (PTree.set (idOf 3) _ (PTree.set (idOf 2) _ _)) = le1; intro g
  have hl := lenAt_says s i hi
  have hc := byte_lt s i
  have h4 := says_le (byte s i)
  rw [sq.fn.uni_len.fn_body_eq, len_body]
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (eval_cast (eval_sx h g.head (eval_tmp g.tail.tail.head) rfl hi (by omega)) (w := .Vint (ir (byte s i))) ?_) ?_
  · exact congrArg (fun x => some (Common.Values.val.Vint x)) (Homeros.zext8 _ hc)
  have g1 := g.put (idOf 82) (.Vint (ir (byte s i))) rfl
  apply wp_seq; apply wp_seq
  refine wp_says hc g1.head fun le2 k2 r2 => ?_
  generalize hk : says (byte s i) = k at *
  refine wp_set (eval_cast (w := .Vlong (lr k)) (eval_tmp r2) ?_) ?_
  · show some (Common.Values.val.Vlong (Lib.Integers.Int64.repr (Lib.Integers.Int.signed (ir k)))) = _
    rw [signed_ir ⟨by omega, by omega⟩]
  have g2 : Tmp (PTree.set (idOf 110) (.Vlong (lr k)) le2) ((idOf 110, .Vlong (lr k)) :: Ps b s.length i) := by
    refine Tmp.put (fun x hx => (k2 _ ?_).trans (g1.tail x hx)) _ _ rfl
    simp only [List.mem_cons, List.not_mem_nil, or_false] at hx
    rcases hx with rfl | rfl | rfl <;> (show idOf _ ≠ idOf _; decide)
  revert g2; generalize PTree.set (idOf 110) _ le2 = le3; intro g2
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_orS (p := decide (k = 0)) (q := decide (s.length - i < k)) (eval_bin (eval_tmp g2.head) ev_ci ?_) rfl rfl
    (fun _ => eval_bin (eval_tmp g2.head) (eval_bin (eval_tmp g2.tail.tail.head) (eval_tmp g2.tail.tail.tail.head) (sub_ll ..)) ?_) ?_
  · refine (rfl : _ = some (Val.of_bool (Lib.Integers.Int64.eq (lr k) (lr (0 : Nat))))).trans ?_
    rw [lr_eq (by omega) (by omega)]
  · rw [lr_sub, show ((s.length : Int) - (i : Int)) = ((s.length - i : Nat) : Int) by omega]
    exact (Exec.gt_ll ..).trans (by rw [lr_ltu (by omega) (by omega)])
  have g3 := g2.put (idOf 166) (Val.of_bool (decide (k = 0) || decide (s.length - i < k))) rfl
  refine wp_thenRet g3.head (fun hp => ?_) fun hp => ?_
  · refine wp_retL rfl ev_ci rfl ⟨rfl, rfl, ?_⟩
    rw [hl, ite_eq_left hp]; rfl
  rw [hp, ite_eq_right (by decide)] at hl
  have hp : ¬ (k = 0 ∨ s.length - i < k) := by simpa using hp
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (eval_cast (v := .Vint (ir 1)) (w := .Vlong (lr (1 : Nat))) ev_ci rfl) ?_
  let I : Nat → trace → Assn := fun n t e' le' m' => t = E0 ∧ e' = empty_env ∧ m' = m ∧ ∃ j, n = k - j ∧ 1 ≤ j ∧ j ≤ k ∧ Tmp le' ((idOf 116, .Vlong (lr j)) :: (idOf 110, .Vlong (lr k)) :: Ps b s.length i) ∧
    ∀ x < j - 1, stops (byte s (i + (x + 1))) = false
  refine wp_loop (I := I) (J := fun n t e' le' m' => t = E0 ∧ e' = empty_env ∧ m' = m ∧ ∃ j, n = k - j ∧ 1 ≤ j ∧ j < k ∧ Tmp le' ((idOf 116, .Vlong (lr j)) :: (idOf 110, .Vlong (lr k)) :: Ps b s.length i) ∧
    ∀ x < j, stops (byte s (i + (x + 1))) = false) ?_ ?_ (n := k - 1) ⟨rfl, rfl, rfl, 1, rfl, Nat.le_refl _, by omega, g3.tail.put _ _ rfl, fun x hx => by omega⟩
  case refine_2 =>
    rintro n t e' le' m' ⟨rfl, rfl, rfl, j, rfl, h1, h2, g4, hs⟩
    apply wp_seq; apply wp_skip
    exact wp_set (eval_bin (eval_tmp g4.head) ev_ci add1) ⟨k - (j + 1), by omega, rfl, rfl, rfl, j + 1, rfl, by omega, by omega, g4.tail.put _ _ rfl, fun x hx => hs x (by omega)⟩
  rintro n t e' le4 m' ⟨rfl, rfl, rfl, j, rfl, h1, h2, g4, hs⟩
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool (decide (j < k))) (b := decide (j < k)) (eval_bin (eval_tmp g4.head) (eval_tmp g4.tail.head) ((Exec.lt_ll ..).trans (by rw [lr_ltu (by omega) (by omega)]))) (by simp [typeof]) ?_
  by_cases hlt : j < k
  · rw [decide_eq_true hlt]
    apply wp_skip
    have ex : Exec.evalExpr ge empty_env le4 m' (sx ijE) = some (.Vint (ir (byte s (i + j)))) :=
      eval_sx h g4.tail.tail.head (eval_bin (eval_tmp g4.tail.tail.tail.tail.head) (eval_tmp g4.head) add2) rfl (by omega) (by omega)
    have hb := byte_lt s (i + j)
    apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_orS (eval_bin ex ev_ci (ltc hb (k := 128) (by omega))) rfl rfl (fun _ => eval_bin ex ev_ci (gec hb (k := 192) (by omega))) ?_
    have g5 := g4.set (idOf 167) (Val.of_bool (stops (byte s (i + j)))) rfl
    refine wp_thenRet (temps_gss _ _ _) (fun hp => ?_) fun hp => ?_
    · refine wp_retL rfl ev_ci rfl ⟨rfl, rfl, ?_⟩
      rw [hl, ite_eq_left]; · rfl
      exact List.any_eq_true.2 ⟨j - 1, List.mem_range.2 (by omega), by rw [show i + (j - 1 + 1) = i + j by omega]; exact hp⟩
    · refine ⟨rfl, rfl, rfl, j, rfl, h1, hlt, g5, fun x hx => ?_⟩
      by_cases hx' : x < j - 1
      · exact hs x hx'
      · rw [show i + (x + 1) = i + j by omega]; exact hp
  rw [decide_eq_false hlt]
  apply wp_break
  refine wp_retL rfl (eval_tmp g4.tail.head) rfl ⟨rfl, rfl, ?_⟩
  rw [hl, ite_eq_right]
  intro hany
  obtain ⟨x, hx, hx2⟩ := List.any_eq_true.1 hany
  rw [hs x (by have := List.mem_range.1 hx; omega)] at hx2; cases hx2

#print axioms len_ok
end Homeros.Reader.Sq
