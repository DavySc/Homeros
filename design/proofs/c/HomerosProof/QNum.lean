import HomerosProof.QStr

/-! # `tds_le`: a number, its low byte first -/

namespace Homeros.Reader.Sq

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source
open Homeros.Reader.Sv (nullP ld8 retI dbl wp_retI adr)
open Homeros.Tds (low)

variable {xi : ExternalCalls} {ge : genv} {A : Out xi} {tb : block} {f : function} {Q : Post} {e : env} {le : temp_env} {m m' m'' : mem}

/-! ## A char of a number -/

theorem sext8 (v : Nat) : Lib.Integers.Int.sign_ext (zOfInt 8) (ir v) = ir (sval (UInt8.ofNat v)) := by
  have h : Lib.Integers.Int.sign_ext (zOfInt 8) (ir v) = Lib.Integers.Int.sign_ext (zOfInt 8) (ir (v % 256 : Nat)) := by
    have b := (⟨by show (0 : Int) < 8; omega, by show (8 : Int) ≤ 32; omega⟩ : (ZArith.BinInt.Z.lt .Z0 (zOfInt 8)) ∧ ZArith.BinInt.Z.le (zOfInt 8) (zOfInt 32))
    rw [Lib.Integers.Int.sign_ext_shr_shl_proof (zOfInt 8) (ir v) b, Lib.Integers.Int.sign_ext_shr_shl_proof (zOfInt 8) (ir (v % 256 : Nat)) b]
    congr 1; apply bv32_inj.1; rw [bv32_shl, bv32_shl]
    generalize hk : (bv32 _).toNat = k
    have hk : k = 24 := by rw [← hk]; decide +kernel
    subst hk
    apply BitVec.eq_of_toNat_eq
    rw [bv32_ir, bv32_ir, BitVec.toNat_shiftLeft, BitVec.toNat_shiftLeft, BitVec.toNat_ofInt, BitVec.toNat_ofInt, Nat.shiftLeft_eq, Nat.shiftLeft_eq]; omega
  have key : ∀ n : Fin 256, bv32 (Lib.Integers.Int.sign_ext (zOfInt 8) (ir (n.val : Nat))) = bv32 (ir (if n.val < 128 then (n.val : Int) else (n.val : Int) - 256)) := by decide +kernel
  rw [h, bv32_inj.1 (key ⟨v % 256, Nat.mod_lt _ (by omega)⟩)]
  simp only [sval, UInt8.toNat_ofNat']

theorem char_long {v : Nat} (h : v < 2 ^ 64) : sem_cast (.Vlong (lr v)) tulong tschar m = some (.Vint (ir (sval (UInt8.ofNat v)))) := by
  refine (rfl : _ = some (Common.Values.val.Vint (Lib.Integers.Int.sign_ext (zOfInt 8) (Lib.Integers.Int.repr (Lib.Integers.Int64.unsigned (lr v)))))).trans ?_
  rw [show Lib.Integers.Int64.unsigned (lr v) = zOfInt v from intOfZ_injective (by rw [intOfZ_Int64_unsigned, lr_nat _ h, intOfZ_zOfInt])]
  exact congrArg (fun x => some (Common.Values.val.Vint x)) (sext8 v)

theorem shr8 {v i : Nat} (h : v < 2 ^ 64) (hi : i < 8) : sem_binary_operation ge.genv_cenv .Oshr (.Vlong (lr v)) tulong (.Vlong (lr (i * 8 : Nat))) tulong m = some (.Vlong (lr (v / 256 ^ i : Nat))) := by
  have h1 : Lib.Integers.Int64.ltu (lr (i * 8 : Nat)) Lib.Integers.Int64.iwordsize = true := by
    rw [show Lib.Integers.Int64.iwordsize = lr (64 : Nat) from rfl, lr_ltu (by omega) (by omega)]; exact decide_eq_true (by omega)
  show (if Lib.Integers.Int64.ltu (lr (i * 8 : Nat)) Lib.Integers.Int64.iwordsize = true then some (Common.Values.val.Vlong (Lib.Integers.Int64.shru (lr v) (lr (i * 8 : Nat)))) else none) = _
  rw [ite_eq_left h1]
  refine congrArg (fun x => some (Common.Values.val.Vlong x)) (bv64_inj.1 (BitVec.eq_of_toNat_eq ?_))
  have hp : 256 ^ i = 2 ^ (i * 8) := by rw [Nat.mul_comm, Nat.pow_mul]
  rw [bv64_shru, BitVec.toNat_ushiftRight, lr_nat _ h, lr_nat _ (by omega), lr_nat _ (Nat.lt_of_le_of_lt (Nat.div_le_self _ _) h), Nat.shiftRight_eq_div_pow, hp]

theorem low_len : ∀ k v, (low k v).length = k
  | 0, _ => rfl
  | k + 1, v => by simp [low, low_len k]

theorem low_snoc : ∀ k v, low (k + 1) v = low k v ++ [UInt8.ofNat (v / 256 ^ k)]
  | 0, v => by simp [low]
  | k + 1, v => by rw [low, low_snoc k, low]; simp [Nat.pow_succ, Nat.div_div_eq_div_mul, Nat.mul_comm]

/-! ## The function -/

/-- What `tds_le(b, v, n)` does: `low n v` comes behind what is there; or -1, and it does not. -/
def leSpec (A : Out xi) (tb b : block) (d : Dat) (s : List UInt8) (v n : Nat) : FunSpec where
  pre args m := args = [.Vptr b (ofs 0), .Vlong (lr v), .Vlong (lr n)] ∧ StrAt A tb m b d s ∧ A.conn m tb ∧ s.length + n + 1 ≤ 2 ^ 63 ∧ v < 2 ^ 64 ∧ n ≤ 8
  post _ m t r m' := A.acts t = [] ∧ ∃ d', Moved m d d' ∧ Step A tb d.gone (Span b 0 24) m m' ∧ ((r = .Vint (ir 0) ∧ StrAt A tb m' b d' (s ++ low n v)) ∨ (r = .Vint (ir (-1)) ∧ StrAt A tb m' b d' s))

abbrev chA : expr := .Evar (idOf 2) (tarray tschar 8)
abbrev iT : expr := tmp 91 tulong
abbrev leS : statement := .Sloop (.Ssequence (skip1 (.Sifthenelse (.Ebinop .Olt iT (tmp 3 tulong) tint) .Sskip .Sbreak))
  (skip1 (.Sassign (.Ederef (.Ebinop .Oadd chA iT cp) tschar) (.Ecast (.Ebinop .Oshr (tmp 89 tulong) (.Ebinop .Omul (ci 8 tint) iT tulong) tulong) tschar)))) (skip1 (.Sset (idOf 91) (.Ebinop .Oadd iT (ci 1 tint) tulong)))
kernel_rfl le_body : sq.body.tds_le = .Ssequence (.Ssequence (skip1 (.Sset (idOf 91) (.Ecast (ci 0 tint) tulong))) leS)
  (.Ssequence (skip1 (.Scall (some (idOf 165)) (.Evar (idOf 86) (tfun [tptr tStr, cp, tulong] tint)) [tmp 105 (tptr tStr), chA, tmp 3 tulong])) (.Sreturn (some (tmp 165 tint))))

theorem mul8 {i : Nat} (h : i < 2 ^ 60) : sem_binary_operation ge.genv_cenv .Omul (.Vint (ir 8)) tint (.Vlong (lr i)) tulong m = some (.Vlong (lr (i * 8 : Nat))) := by
  refine (rfl : _ = some (Common.Values.val.Vlong (Lib.Integers.Int64.mul (lr (8 : Nat)) (lr i)))).trans ?_
  congr 2; apply bv64_inj.1; apply BitVec.eq_of_toNat_eq
  rw [bv64_mul, BitVec.toNat_mul, lr_nat _ (by omega), lr_nat _ (by omega), lr_nat _ (by omega)]; omega

theorem adda {b : block} {p i : Nat} {n : Int} : sem_binary_operation ge.genv_cenv .Oadd (.Vptr b (ofs p)) (tarray tschar n) (.Vlong (lr i)) tulong m = some (.Vptr b (ofs (p + i))) := addc (m := m)

/-- `return r;` -/
theorem wp_retT {r : expr} {i : Lib.Integers.int} (hr : Exec.evalExpr ge e le m r = some (.Vint i)) (hf : f.fn_return = tint) (ht : typeof r = tint)
    (h : ∃ m', Mem.free_list m (blocks_of_env ge e) = some m' ∧ Q.ret E0 (.Vint i) m') : Wp xi ge f (.Sreturn (some r)) Q e le m := by
  obtain ⟨m', h1, h2⟩ := h
  apply wp_return_some_eval
  rw [hr, ht, hf]
  simp only [show sem_cast (.Vint i) tint tint m = some (.Vint i) from rfl, h1]
  exact h2

/-- What leaving the function does to a string that is not its own. -/
theorem StrAt.exit {vars : List (ident × type)} {V : ident → block} {b d s} (h : StrAt A tb m b d s) (t : Step A tb (Var vars V) (fun _ _ => False) m m') (hb : ∀ x ∈ vars, V x.1 ≠ b)
    (hd : ∀ x ∈ vars, ¬ d.gone (V x.1)) : StrAt A tb m' b d s :=
  h.step t (fun ⟨x, hx, e⟩ => hb x hx e) (fun _ g ⟨x, hx, e⟩ => hd x hx (e ▸ g)) (fun _ _ => id) fun _ _ _ => id

theorem Moved.back {d d' : Dat} (h : Moved m' d d') (hv : ∀ b, Mem.valid_block m b → Mem.valid_block m' b) : Moved m d d' := fun q c e => (h q c e).imp id fun n q => n (hv _ q)

theorem le_ok (D : Adds A ge) (tb b : block) (d : Dat) (s : List UInt8) (v n : Nat) (hsz : sizeof ge.genv_cenv (tarray tschar 8) = zOfInt 8) :
    Satisfies xi ge (.Internal sq.fn.tds_le) (leSpec A tb b d s v n) := by
  refine framed (by decide) (by decide) (by decide) ?_
  rintro args m ⟨rfl, h, hc, hn, hv, h8⟩
  refine ⟨_, rfl, fun e m1 V E => ?_⟩
  have iz : (idOf 2, tarray tschar 8) ∈ sq.fn.tds_le.fn_vars := by decide
  have hz : intOfZ (sizeof ge.genv_cenv (tarray tschar 8)) = 8 := by rw [hsz, intOfZ_zOfInt]
  have only : ∀ {P : ident → Prop}, P (idOf 2) → ∀ x ∈ sq.fn.tds_le.fn_vars, P x.1 := fun h x hx => by cases List.mem_singleton.1 hx; exact h
  obtain ⟨s1, hm⟩ := E.enter hc (by intro x hx; cases List.mem_singleton.1 hx; show 0 < intOfZ (sizeof ge.genv_cenv (tarray tschar 8)); omega)
  let P : List (ident × val) := [(idOf 3, .Vlong (lr n)), (idOf 105, .Vptr b (ofs 0)), (idOf 89, .Vlong (lr v))]
  have g : Tmp (PTree.set (idOf 3) (.Vlong (lr n)) (PTree.set (idOf 89) (.Vlong (lr v)) (PTree.set (idOf 105) (.Vptr b (ofs 0)) (create_undef_temps sq.fn.tds_le.fn_temps)))) P := by
    intro x hx; simp only [P, List.mem_cons, List.not_mem_nil, or_false] at hx
    rcases hx with rfl | rfl | rfl <;> simp (config := {decide := true}) only [temps_gso, temps_gss]
  change Wp xi ge _ _ _ e (PTree.set (idOf 3) _ (PTree.set (idOf 89) _ (PTree.set (idOf 105) _ _))) _
  revert g; generalize PTree.set (idOf 3) _ (PTree.set (idOf 89) _ (PTree.set (idOf 105) _ _)) = le1; intro g
  have mz := hm _ iz
  have zb : V (idOf 2) ≠ b := E.old h.mine.valid iz
  have zd : ¬ d.gone (V (idOf 2)) := fun ⟨c, e⟩ => E.new _ iz (h.some _ c e).1.mine.valid
  have ea : ∀ {le m}, Exec.evalExpr ge e le m chA = some (.Vptr (V (idOf 2)) (ofs 0)) := Homeros.Reader.eval_array (E.get _ iz)
  rw [sq.fn.tds_le.fn_body_eq, le_body]
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (eval_cast (v := .Vint (ir 0)) ev_ci rfl) ?_
  let I : Nat → trace → Assn := fun k t e' le' m' => t = E0 ∧ e' = e ∧ ∃ i, k = n - i ∧ i ≤ n ∧ Tmp le' ((idOf 91, .Vlong (lr i)) :: P) ∧ Wrote (V (idOf 2)) 0 8 m1 m' ∧ Held m' (V (idOf 2)) 0 (low i v)
  refine wp_loop (I := I) (J := fun k t e' le' m' => t = E0 ∧ e' = e ∧ ∃ i, k = n - i ∧ i < n ∧ Tmp le' ((idOf 91, .Vlong (lr i)) :: P) ∧ Wrote (V (idOf 2)) 0 8 m1 m' ∧ Held m' (V (idOf 2)) 0 (low (i + 1) v)) ?_ ?_
    (n := n) ⟨rfl, rfl, 0, rfl, Nat.zero_le _, g.put _ _ rfl, Only.refl _ _, Held.nil _ _ _⟩
  case refine_2 =>
    rintro k t e' le' m' ⟨rfl, rfl, i, rfl, hi, g2, w, hh⟩
    apply wp_seq; apply wp_skip
    exact wp_set (eval_bin (eval_tmp g2.head) ev_ci add1) ⟨n - (i + 1), by omega, rfl, rfl, i + 1, rfl, by omega, g2.tail.put _ _ rfl, w, hh⟩
  rintro k t e' le2 m2 ⟨rfl, rfl, i, rfl, hi, g2, w, hh⟩
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool (decide (i < n))) (b := decide (i < n)) (eval_bin (eval_tmp g2.head) (eval_tmp g2.tail.head) ((Exec.lt_ll ..).trans (by rw [lr_ltu (by omega) (by omega)]))) (by simp [typeof]) ?_
  by_cases hlt : i < n
  · rw [decide_eq_true hlt]
    apply wp_skip
    apply wp_seq; apply wp_skip
    refine wp_ch (c := UInt8.ofNat (v / 256 ^ i)) (o := 0 + i) (eval_bin ea (eval_tmp g2.head) (adda (n := 8))) (by omega)
      (fun j hj => (((E.own _ iz).room (n := 8) hz).keep w) j ⟨by have := hj.1; omega, by have := hj.2; omega⟩)
      (eval_cast (eval_bin (eval_tmp g2.tail.tail.tail.head) (eval_bin ev_ci (eval_tmp g2.head) (mul8 (by omega))) (shr8 hv (by omega))) (char_long (Nat.lt_of_le_of_lt (Nat.div_le_self _ _) hv))) (Homeros.Reader.cast_char _) fun m3 w3 h3 => ?_
    refine ⟨rfl, rfl, i, rfl, hlt, g2, w.trans (w3.mono fun _ _ h => ⟨h.1, by have := h.2.1; omega, by have := h.2.2; omega⟩), ?_⟩
    rw [low_snoc]
    refine Held.append (hh.only w3 fun j hj h => by have := h.2.1; have := hj.2; rw [low_len] at this; omega) ?_
    rw [low_len]; exact h3
  rw [decide_eq_false hlt]
  obtain rfl : i = n := by omega
  apply wp_break
  have s2 := Step.wrote s1.conn w mz.ne mz.own
  have s12 : Step A tb d.gone (Span b 0 24) m m2 := (s1.mono (W' := Span b 0 24) (fun _ _ => False.elim) fun _ _ _ => False.elim).trans s2 (fun _ _ => False.elim) fun b' i hb' h => (E.old hb' iz h.1.symm).elim
  have h1 := (h.step s1 id (fun _ _ => id) (fun _ _ => id) fun _ _ _ => id).step s2 id (fun _ _ => id) (fun _ _ h => zb h.1.symm) fun q _ g h => zd (h.1 ▸ g)
  apply wp_seq
  refine wp_calls (D tb b d s (V (idOf 2)) 0 (low i v)) (E.none _ (by decide)) (argsC (eval_tmp g2.tail.tail.head) rfl (argsC ea rfl (args1 (eval_tmp g2.tail.head) rfl)))
    ⟨by rw [low_len], h1, s2.conn, by rw [low_len]; omega, hh, by rw [low_len]; omega, fun _ => ⟨mz.step s2, zb, zd⟩⟩ ?_
  rintro t1 r m3 ⟨a1, d', mv, s3, hr⟩
  have vz := (mz.step s2).valid
  have zd' : ¬ d'.gone (V (idOf 2)) := fun g => zd (mv.gone vz g)
  have b3 : StrAt A tb m2 b d s := h1
  have st : Step A tb d.gone (fun b' i => Span b 0 24 b' i ∨ b' = V (idOf 2)) m1 m3 :=
    ((s2.mono (F' := d.gone) (W' := fun b' i => Span b 0 24 b' i ∨ b' = V (idOf 2)) (fun _ _ => False.elim) fun _ _ _ h => .inr h.1)).trans s3 (fun _ _ => id) fun _ _ _ => .inl
  obtain ⟨m4, hf, s4⟩ := E.exit hm st (only (P := fun i => ¬ d.gone (V i)) zd)
  have mv' : Moved m d d' := mv.back fun b hb => (s1.valid hb |> s2.valid)
  obtain ⟨i, rfl⟩ : ∃ i, r = .Vint i := by rcases hr with ⟨h, _⟩ | ⟨h, _⟩ <;> exact ⟨_, h⟩
  refine wp_retT (eval_tmp (temps_gss _ _ _)) rfl rfl ⟨m4, hf, by simp only [A.app, A.nil, a1]; rfl, d', mv', ?_, hr.imp (fun h => ⟨h.1, ?_⟩) fun h => ⟨h.1, ?_⟩⟩
  · refine ((s1.mono (F' := d.gone) (W' := Span b 0 24) (fun _ _ => False.elim) fun _ _ _ => False.elim).trans st (fun _ _ => id) fun b' i hv h => h.elim id fun e => (E.old hv iz e.symm).elim).trans s4
      (fun b' hv ⟨x, hx, e⟩ => (only (P := fun i => V i ≠ b') (E.old hv iz) x hx e).elim) fun _ _ _ => False.elim
  all_goals exact h.2.exit s4 (only (P := fun i => V i ≠ b) zb) (only (P := fun i => ¬ d'.gone (V i)) zd')
#print axioms le_ok
end Homeros.Reader.Sq
