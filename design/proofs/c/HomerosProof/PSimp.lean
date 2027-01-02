import HomerosProof.PRun

/-! # `rn`: simp that carries `run` out

The numbers and names of the syntax tree are in binary (`Zpos xH.xI.xO`): two simprocs, checked by the kernel like any other step, read them. The lemmas below are `bin`, `cst`, ... case by case. -/

namespace Homeros.Reader.Sp

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.AST CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs

section
open Lean Meta Simp

partial def posOf? (e : Lean.Expr) : Option Nat :=
  match e.getAppFnArgs with
  | (``CompCert4Lean.Foundation.Numbers.Rocq.Coq.Numbers.BinNums.positive.xH, _) => some 1
  | (``CompCert4Lean.Foundation.Numbers.Rocq.Coq.Numbers.BinNums.positive.xO, #[a]) => (2 * ·) <$> posOf? a
  | (``CompCert4Lean.Foundation.Numbers.Rocq.Coq.Numbers.BinNums.positive.xI, #[a]) => (2 * · + 1) <$> posOf? a
  | (``NautyVerified.Proofs.idOf, #[a]) => a.nat?
  | (``Homeros.Reader.Sp.k0, _) => some 1
  | _ => none

/-- `i = j` for two names. -/
simproc_decl nameEq (@Eq CompCert4Lean.Foundation.Numbers.Rocq.Coq.Numbers.BinNums.positive _ _) := fun e => do
  let_expr Eq _ a b := e | return .continue
  let (some n, some k) := (posOf? a, posOf? b) | return .continue
  let d ← mkDecide e
  if n = k then return .done { expr := mkConst ``True, proof? := mkApp2 (mkConst ``eq_true) e (mkApp3 (mkConst ``of_decide_eq_true) e d.appArg! (← mkEqRefl (mkConst ``true))) }
  else return .done { expr := mkConst ``False, proof? := mkApp2 (mkConst ``eq_false) e (mkApp3 (mkConst ``of_decide_eq_false) e d.appArg! (← mkEqRefl (mkConst ``false))) }

/-- A constant. -/
simproc_decl constI (toI (CompCert4Lean.Lib.Integers.Int.repr _)) := fun e => do
  let z := e.appArg!.appArg!
  let n : Option Int := match z.getAppFnArgs with
    | (``CompCert4Lean.Foundation.Numbers.Rocq.Coq.zOfInt, #[a]) => a.int?
    | (``CompCert4Lean.Foundation.Numbers.Rocq.Coq.Numbers.BinNums.Z.Z0, _) => some 0
    | (``CompCert4Lean.Foundation.Numbers.Rocq.Coq.Numbers.BinNums.Z.Zpos, #[a]) => (Int.ofNat ·) <$> posOf? a
    | _ => none
  let some n := n | return .continue
  let v := toExpr n
  return .done { expr := v, proof? := mkExpectedPropHint (← mkEqRefl v) (← mkEq e v) }
end

variable {E : Env} {σ : Tm} {x : Xs} {L : Nat} {a b : Int} {n k : Nat}

theorem put_eq {K : Type} [DecidableEq K] (σ : K → V) (k k' : K) (v : V) : put σ k v k' = if k' = k then v else σ k' := rfl
theorem lk_nil {K : Type} [DecidableEq K] (k : K) : lk [] k = .u := rfl
theorem lk_cons {K : Type} [DecidableEq K] (k : K) (v : V) (l) : lk ((k, v) :: l) = put (lk l) k v := rfl

theorem b_eq : bin L .Oeq tint tint (.i a) (.i b) = bi (decide (a = b)) := rfl
theorem b_ne : bin L .One tint tint (.i a) (.i b) = bi (decide (a ≠ b)) := rfl
theorem b_lt : bin L .Olt tint tint (.i a) (.i b) = bi (decide (a < b)) := rfl
theorem b_gt : bin L .Ogt tint tint (.i a) (.i b) = bi (decide (b < a)) := rfl
theorem b_le : bin L .Ole tint tint (.i a) (.i b) = bi (decide (a ≤ b)) := rfl
theorem b_ge : bin L .Oge tint tint (.i a) (.i b) = bi (decide (b ≤ a)) := rfl
theorem b_add (h : InInt (a + b)) : bin L .Oadd tint tint (.i a) (.i b) = .i (a + b) := ite_eq_left h
theorem b_sub (h : InInt (a - b)) : bin L .Osub tint tint (.i a) (.i b) = .i (a - b) := ite_eq_left h
theorem b_cne : bin L .One tschar tint (.i a) (.i b) = bi (decide (a ≠ b)) := rfl
theorem b_ladd (h : 0 ≤ b) (h' : n + b.toNat < 2 ^ 64) : bin L .Oadd tulong tint (.l n) (.i b) = .l (n + b.toNat) := (ite_eq_left h).trans (ite_eq_left h')
theorem b_lsub (h : 0 ≤ b) (h' : b.toNat ≤ n) : bin L .Osub tulong tint (.l n) (.i b) = .l (n - b.toNat) := (ite_eq_left h).trans (ite_eq_left h')
theorem b_leq (h : 0 ≤ b) : bin L .Oeq tulong tint (.l n) (.i b) = bi (decide (n = b.toNat)) := ite_eq_left h
theorem b_lge (h : 0 ≤ b) : bin L .Oge tulong tint (.l n) (.i b) = bi (decide (b.toNat ≤ n)) := ite_eq_left h
theorem b_llsub (h : k ≤ n) : bin L .Osub tulong tulong (.l n) (.l k) = .l (n - k) := ite_eq_left h
theorem b_lleq : bin L .Oeq tulong tulong (.l n) (.l k) = bi (decide (n = k)) := rfl
theorem b_lllt : bin L .Olt tulong tulong (.l n) (.l k) = bi (decide (n < k)) := rfl
theorem b_llgt : bin L .Ogt tulong tulong (.l n) (.l k) = bi (decide (k < n)) := rfl
theorem b_qlt : bin L .Olt (.Tlong .Signed ⟨false, none⟩) tint (.q a) (.i b) = bi (decide (a < b)) := rfl
theorem b_sadd (h : n + 1 < L) : bin L .Oadd (tptr tschar) tint (.s n) (.i 1) = .s (n + 1) := ite_eq_left ⟨rfl, h⟩

theorem u_not : un .Onotbool tint (.i a) = bi (decide (a = 0)) := rfl
theorem u_neg (h : InInt (-a)) : un .Oneg tint (.i a) = .i (-a) := ite_eq_left h

abbrev tbl : type := .Tint .IBool .Signed ⟨false, none⟩
abbrev tsl : type := .Tlong .Signed ⟨false, none⟩
theorem c_ii : cst tint tint (.i a) = .i a := rfl
theorem c_ib : cst tint tbl (.i a) = bi (decide (a ≠ 0)) := rfl
theorem c_bi : cst tbl tint (.i a) = .i a := rfl
theorem c_il (h : 0 ≤ a) : cst tint tulong (.i a) = .l a.toNat := ite_eq_left h
theorem c_iq : cst tint tsl (.i a) = .q a := rfl
theorem c_ll : cst tulong tulong (.l n) = .l n := rfl
theorem c_lq (h : n < 2 ^ 63) : cst tulong tsl (.l n) = .q n := ite_eq_left h
theorem c_qq : cst tsl tsl (.q a) = .q a := rfl
theorem c_rr (t t' : type) : cst (tptr t) (tptr t') (.r k) = .r k := rfl
theorem c_ss (t t' : type) : cst (tptr t) (tptr t') (.s k) = .s k := rfl
theorem c_as (t t' : type) (z) : cst (.Tarray t z ⟨false, none⟩) (tptr t') (.s k) = .s k := rfl
theorem c_sb (t : type) : cst (tptr t) tbl (.s k) = bi true := rfl
theorem c_nb (t : type) : cst (tptr t) tbl .nul = bi false := rfl

theorem r_i : rd tint (.i a) = .i a := rfl
theorem r_l : rd tulong (.l n) = .l n := rfl

theorem t_i : tr tint (.i a) = some (decide (a ≠ 0)) := rfl
theorem t_bi {p : Bool} : tr tint (bi p) = some p := by cases p <;> rfl
theorem t_c : tr tschar (.i a) = some (decide (a ≠ 0)) := rfl
theorem t_l : tr tulong (.l n) = some (decide (n ≠ 0)) := rfl
theorem cb_b {p : Bool} : cst tint tbl (bi p) = bi p := by cases p <;> rfl
theorem ci_b {p : Bool} : cst tint tint (bi p) = bi p := by cases p <;> rfl
theorem cl_b {p : Bool} : cst tint tulong (bi p) = .l (if p then 1 else 0) := by cases p <;> rfl
theorem un_b {p : Bool} : un .Onotbool tint (bi p) = bi !p := by cases p <;> rfl

theorem kn_i : (V.i a).known = True := rfl
theorem kn_b {p : Bool} : (bi p).known = True := rfl
theorem kn_l : (V.l n).known = True := rfl
theorem kn_q : (V.q a).known = True := rfl
theorem kn_r : (V.r n).known = True := rfl
theorem kn_s : (V.s n).known = True := rfl
theorem kn_0 : V.nul.known = True := rfl

/-- Both branches of an `if`. -/
theorem m_i {p : Prop} [Decidable p] : (if p then V.i a else V.i b) = .i (if p then a else b) := by split <;> rfl
theorem m_l {p : Prop} [Decidable p] : (if p then V.l n else V.l k) = .l (if p then n else k) := by split <;> rfl
theorem m_b {p : Prop} [Decidable p] {q r : Bool} : (if p then bi q else bi r) = bi (if p then q else r) := by split <;> rfl
theorem m_ib {p : Prop} [Decidable p] {r : Bool} : (if p then V.i 1 else bi r) = bi (decide p || r) := by split <;> simp_all [bi]
theorem m_bi {p : Prop} [Decidable p] {r : Bool} : (if p then bi r else V.i 0) = bi (decide p && r) := by split <;> simp_all [bi]

theorem mrg_l {K : Type} [DecidableEq K] {p : Bool} {σ τ : K → V} {i : K} {v : V} : mrg p (put σ i v) τ = put (mrg p σ τ) i (if p then v else τ i) := by
  funext j; cases p <;> simp only [mrg, put, Bool.false_eq_true, ite_true, ite_false] <;> split <;> simp_all
theorem mrg_r {K : Type} [DecidableEq K] {p : Bool} {σ τ : K → V} {i : K} {v : V} : mrg p σ (put τ i v) = put (mrg p σ τ) i (if p then σ i else v) := by
  funext j; cases p <;> simp only [mrg, put, Bool.false_eq_true, ite_true, ite_false] <;> split <;> simp_all
theorem mrg_s {K : Type} {p : Bool} {σ : K → V} : mrg p σ σ = σ := by funext j; cases p <;> rfl
theorem put2 {K : Type} [DecidableEq K] {σ : K → V} {i : K} {v w : V} : put (put σ i v) i w = put σ i w := by
  funext j; simp only [put]; split <;> rfl

theorem ib_f {p q : Bool} : (if p = true then q else false) = (p && q) := by cases p <;> rfl
theorem ib_t {p q : Bool} : (if p = true then true else q) = (p || q) := by cases p <;> rfl

/-- `run`, carried out. Side conditions are for omega. -/
macro "rn" "[" hs:Lean.Parser.Tactic.simpLemma,* "]" : tactic => `(tactic| simp (maxSteps := 1000000) (disch := omega) only [false_implies, run, sets, both, List.cons_append, List.nil_append, ev, lv, args, typeof, List.length_cons, List.length_nil, List.mem_cons, List.not_mem_nil, nameEq, constI,
  put_eq, lk_nil, lk_cons, b_eq, b_ne, b_lt, b_gt, b_le, b_ge, b_add, b_sub, b_cne, b_ladd, b_lsub, b_leq, b_lge, b_llsub, b_lleq, b_lllt, b_llgt, b_qlt, b_sadd, u_not, u_neg,
  c_ii, c_ib, c_bi, c_il, c_iq, c_ll, c_lq, c_qq, c_rr, c_ss, c_as, c_sb, c_nb, r_i, r_l, t_i, t_bi, t_c, t_l, cb_b, ci_b, cl_b, un_b, kn_i, kn_b, kn_l, kn_q, kn_r, kn_s, kn_0, m_i, m_l, m_b, m_ib, m_bi, ib_f, ib_t,
  or_false, false_or, true_or, or_true, mrg_s, mrg_l, mrg_r, put2, ite_self, ↓reduceIte, and_self, true_and, and_true, implies_true, forall_const, ne_eq, not_true_eq_false, not_false_eq_true, reduceCtorEq, decide_true, decide_false, Bool.decide_eq_true, Prod.mk.injEq, forall_eq_or_imp, forall_eq, $hs,*])
end Homeros.Reader.Sp
