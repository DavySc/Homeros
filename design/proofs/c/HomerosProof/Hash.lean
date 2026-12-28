import HomerosProof.Logic
import HomerosProof.JSource

/-! # `str_hash`: the sum in front of every journal record (src/str/str.c) -/

namespace Homeros.Hash

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

/-! ## The specification -/

/-- One byte into the sum: FNV-1a's step. -/
def mix (h : BitVec 32) (a : UInt8) : BitVec 32 := (h ^^^ BitVec.ofNat 32 a.toNat) * 16777619#32

def hash (h : BitVec 32) (s : List UInt8) : BitVec 32 := s.foldl mix h

theorem hash_append (h : BitVec 32) (s t : List UInt8) : hash h (s ++ t) = hash (hash h s) t := List.foldl_append

/-- The multiplier is odd, so it has an inverse: `mix` loses nothing. -/
theorem mul_cancel {x y : BitVec 32} (h : x * 16777619#32 = y * 16777619#32) : x = y := by
  have := congrArg (· * 899433627#32) h
  simpa only [BitVec.mul_assoc, show 16777619#32 * 899433627#32 = 1#32 by decide, BitVec.mul_one] using this

theorem mix_sum {h k : BitVec 32} {a : UInt8} (e : mix h a = mix k a) : h = k := by
  have := congrArg (· ^^^ BitVec.ofNat 32 a.toNat) (mul_cancel e)
  simpa [BitVec.xor_assoc] using this

theorem mix_byte {h : BitVec 32} {a b : UInt8} (e : mix h a = mix h b) : a = b := by
  have := congrArg (h ^^^ ·) (mul_cancel e)
  simp only [← BitVec.xor_assoc, BitVec.xor_self, BitVec.zero_xor] at this
  have := congrArg BitVec.toNat this
  have ha := a.toNat_lt; have hb := b.toNat_lt
  simp only [BitVec.toNat_ofNat] at this
  exact UInt8.toNat_inj.1 (by omega)

theorem hash_sum {s : List UInt8} : ∀ {h k}, hash h s = hash k s → h = k := by
  induction s with
  | nil => exact fun e => e
  | cons a s ih => exact fun e => mix_sum (ih e)

/-- One damaged byte, whatever it became, always changes the sum. -/
theorem one_byte (h : BitVec 32) (s t : List UInt8) (a b : UInt8) (hab : a ≠ b) :
    hash h (s ++ a :: t) ≠ hash h (s ++ b :: t) := fun e => by
  rw [hash_append, hash_append] at e
  exact hab (mix_byte (hash_sum (s := t) e))

/-! ## The body -/

abbrev H := jr.id.h
abbrev P := jr.id.p
abbrev N := jr.id.n
abbrev I := jr.id.i

abbrev atI : expr := .Ederef (.Ebinop .Oadd (.Ecast (.Etempvar P (tptr .Tvoid)) (tptr tuchar)) (.Etempvar I tulong) (tptr tuchar)) tuchar
abbrev condS : statement :=
  .Ssequence .Sskip (.Sifthenelse (.Ebinop .Olt (.Etempvar I tulong) (.Etempvar N tulong) tint) .Sskip .Sbreak)
abbrev mixS : statement := .Ssequence .Sskip (.Sset H (.Ebinop .Omul
  (.Ebinop .Oxor (.Etempvar H tuint) (.Ecast atI tuint) tuint) (ci 16777619 tuint) tuint))
abbrev incS : statement := .Ssequence .Sskip (.Sset I (.Ebinop .Oadd (.Etempvar I tulong) (ci 1 tint) tulong))

kernel_rfl hash_body : jr.body.str_hash =
  .Ssequence (.Ssequence (.Ssequence .Sskip (.Sset I (.Ecast (ci 0 tint) tulong))) (.Sloop (.Ssequence condS mixS) incS))
    (.Ssequence .Sskip (.Sreturn (some (.Etempvar H tuint))))

/-! ## Running it -/

variable {xi : ExternalCalls} {ge : genv}

/-- A 32-bit sum as C holds it. -/
def ofBV (x : BitVec 32) : Lib.Integers.int := ir (x.toNat : Int)

@[simp] theorem bv_ofBV (x : BitVec 32) : bv32 (ofBV x) = x := by
  rw [ofBV, bv32_ir]; exact ofInt_toNat x

theorem ofBV_mix (h : BitVec 32) (a : UInt8) :
    Lib.Integers.Int.mul (Lib.Integers.Int.xor (ofBV h) (ir (a.toNat : Int))) (ir 16777619) = ofBV (mix h a) := by
  apply bv32_inj.1
  rw [bv32_mul, bv32_xor, bv_ofBV, bv_ofBV, bv32_ir, bv32_ir, mix, BitVec.ofInt_natCast]; rfl

structure At (b : block) (ofs : ptrofs) (s : List UInt8) (i : Nat) (h : BitVec 32) (le : temp_env) : Prop where
  gp : PTree.get P le = some (.Vptr b ofs)
  gn : PTree.get N le = some (.Vlong (lr s.length))
  gi : PTree.get I le = some (.Vlong (lr i))
  gh : PTree.get H le = some (.Vint (ofBV h))

/-- `str_hash(h, p, n)` returns `hash h` of the `n` bytes at `p`, and changes nothing. -/
def hashSpec (b : block) (ofs : ptrofs) (s : List UInt8) (h : BitVec 32) : FunSpec where
  pre args m := args = [.Vint (ofBV h), .Vptr b ofs, .Vlong (lr s.length)] ∧ Bytes m b ofs s ∧ s.length < 2 ^ 64
  post _ m t v m' := t = E0 ∧ m' = m ∧ v = .Vint (ofBV (hash h s))

theorem hash_ok (b : block) (ofs : ptrofs) (s : List UInt8) (h : BitVec 32) :
    Satisfies xi ge (.Internal jr.fn.str_hash) (hashSpec b ofs s h) := by
  let le0 := PTree.set N (.Vlong (lr s.length)) (PTree.set P (.Vptr b ofs)
    (PTree.set H (.Vint (ofBV h)) (create_undef_temps jr.fn.str_hash.fn_temps)))
  refine satisfies_internal (Entry := fun _ m₀ e le m => e = empty_env ∧ le = le0 ∧ m = m₀) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    exact ⟨empty_env, le0, m, ⟨.nil _, norepet_of_nodup (by decide),
      fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, .nil _ _, rfl⟩, rfl, rfl, rfl⟩
  · rintro args m₀ ⟨rfl, hm, hn⟩
    rw [triple_iff_wp]
    rintro e le m ⟨rfl, rfl, rfl⟩
    rw [jr.fn.str_hash.fn_body_eq, hash_body]
    apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_set (v := .Vlong (lr (0 : Nat))) ?_ ?_
    · simp only [Exec.evalExpr, typeof, Exec.cast_il, cast_int_long_ir (show InInt 0 by omega)]; rfl
    have h0 : At b ofs s 0 h (PTree.set I (.Vlong (lr (0 : Nat))) le0) := by
      constructor <;> simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
    refine wp_loop
      (I := fun v t e' le' m' => t = E0 ∧ e' = empty_env ∧ m' = m ∧ ∃ i k, v = s.length - i ∧ i ≤ s.length ∧
        hash h s = hash k (s.drop i) ∧ At b ofs s i k le')
      (J := fun v t e' le' m' => t = E0 ∧ e' = empty_env ∧ m' = m ∧ ∃ i k, v = s.length - i ∧ i < s.length ∧
        hash h s = hash k (s.drop (i + 1)) ∧ At b ofs s i k le') ?_ ?_
      (n := s.length) ⟨rfl, rfl, rfl, 0, h, by simp, by simp, by simp, h0⟩
    · rintro v t e' le' m' ⟨rfl, rfl, rfl, i, k, rfl, hi, hs, ha⟩
      apply wp_seq; apply wp_seq; apply wp_skip
      refine wp_if (v := Val.of_bool (decide (i < s.length))) (b := decide (i < s.length)) ?_ (by simp [typeof]) ?_
      · simp only [Exec.evalExpr, ha.gi, ha.gn, typeof, Exec.lt_ll, lr_ltu (show i < 2 ^ 64 by omega) hn]
      by_cases hlt : i < s.length
      · rw [decide_eq_true hlt]; apply wp_skip
        apply wp_seq; apply wp_skip
        have hb := hm i hlt
        have hbs : byte s i = (s[i]).toNat := by simp [byte, hlt]
        refine wp_set (v := .Vint (ofBV (mix k s[i]))) ?_ ?_
        · rw [← ofBV_mix, ← hbs]
          simp only [Exec.evalExpr, ha.gp, ha.gi, ha.gh, typeof]
          rw [show sem_cast (.Vptr b ofs) (tptr .Tvoid) (tptr tuchar) m' = some (.Vptr b ofs) from rfl]
          simp only [Exec.add_pul]
          rw [show Exec.derefLoc tuchar m' b (Ptrofs.add ofs (Ptrofs.mul (Ptrofs.repr (sizeof ge.genv_cenv tuchar))
            (Ptrofs.of_int64 (lr i)))) .Full = some (.Vint (ir (byte s i))) from hb]
          rfl
        refine ⟨rfl, rfl, rfl, i, mix k s[i], rfl, hlt, ?_, ?_⟩
        · rw [hs, List.drop_eq_getElem_cons hlt]; rfl
        · exact ⟨by rw [temps_gso _ _ (by decide)]; exact ha.gp, by rw [temps_gso _ _ (by decide)]; exact ha.gn,
            by rw [temps_gso _ _ (by decide)]; exact ha.gi, temps_gss _ _ _⟩
      · rw [decide_eq_false hlt]; apply wp_break
        apply wp_seq; apply wp_skip; apply wp_return_some_eval
        have : i = s.length := by omega
        subst this
        rw [List.drop_length] at hs
        simp only [Exec.evalExpr, ha.gh, typeof, free_empty]
        exact ⟨rfl, rfl, by rw [hs]; rfl⟩
    · rintro v t e' le' m' ⟨rfl, rfl, rfl, i, k, rfl, hi, hs, ha⟩
      apply wp_seq; apply wp_skip
      refine wp_set (v := .Vlong (lr ((i + 1 : Nat) : Int))) ?_ ?_
      · simp only [Exec.evalExpr, ha.gi, typeof, Exec.add_li, signed_ir (show InInt 1 by omega), lr_add]; rfl
      · exact ⟨s.length - (i + 1), by omega, rfl, rfl, rfl, i + 1, k, rfl, hi, hs,
          by rw [temps_gso _ _ (by decide)]; exact ha.gp, by rw [temps_gso _ _ (by decide)]; exact ha.gn,
          temps_gss _ _ _, by rw [temps_gso _ _ (by decide)]; exact ha.gh⟩

#print axioms hash_ok
#print axioms one_byte
end Homeros.Hash
