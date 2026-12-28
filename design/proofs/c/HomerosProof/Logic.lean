import HomerosProof.Source
import HomerosProof.Spec
import NautyVerified.Exec.Cop
import NautyVerified.Logic.Wp
import NautyVerified.Logic.Simp
import NautyVerified.Proofs.Syntax
import NautyVerified.Word.Repr

/-! # What u16.c needs beyond nauty-verified's logic

C's operators on `unsigned char`, `unsigned` and `size_t`, integers held in
`size_t`, one `&&`, and bytes in memory. -/

namespace Homeros

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs

section Cop
variable (ce : composite_env) (m : mem) (a b : attr) (x y : Lib.Integers.int) (l k : Lib.Integers.int64)

@[simp, cop] theorem ge_ui : sem_binary_operation ce .Oge (.Vint x) (Tint .I32 .Unsigned a)
    (.Vint y) (Tint .I32 .Signed b) m = some (Val.of_bool (!Lib.Integers.Int.ltu x y)) := rfl
@[simp, cop] theorem lt_ui : sem_binary_operation ce .Olt (.Vint x) (Tint .I32 .Unsigned a)
    (.Vint y) (Tint .I32 .Signed b) m = some (Val.of_bool (Lib.Integers.Int.ltu x y)) := rfl
@[simp, cop] theorem ge_ci : sem_binary_operation ce .Oge (.Vint x) (Tint .I8 .Unsigned a)
    (.Vint y) (Tint .I32 .Signed b) m = some (Val.of_bool (!Lib.Integers.Int.lt x y)) := rfl
@[simp, cop] theorem lt_ci : sem_binary_operation ce .Olt (.Vint x) (Tint .I8 .Unsigned a)
    (.Vint y) (Tint .I32 .Signed b) m = some (Val.of_bool (Lib.Integers.Int.lt x y)) := rfl
@[simp, cop] theorem sub_ll : sem_binary_operation ce .Osub (.Vlong l) (Tlong .Unsigned a)
    (.Vlong k) (Tlong .Unsigned b) m = some (.Vlong (Lib.Integers.Int64.sub l k)) := rfl
@[simp, cop] theorem ge_li : sem_binary_operation ce .Oge (.Vlong l) (Tlong .Unsigned a)
    (.Vint x) (Tint .I32 .Signed b) m =
      some (Val.of_bool (!Lib.Integers.Int64.ltu l (cast_int_long .Signed x))) := rfl
end Cop

/-! ## `size_t` values as natural numbers -/

theorem lr_nat (n : Nat) (h : n < 2 ^ 64) : (bv64 (lr n)).toNat = n := by
  simp only [bv64_repr, intOfZ_zOfInt, BitVec.toNat_ofInt]; omega

@[simp] theorem lr_add (a b : Int) : Lib.Integers.Int64.add (lr a) (lr b) = lr (a + b) :=
  bv64_inj.1 (by simp [intOfZ_zOfInt, BitVec.ofInt_add])

@[simp] theorem lr_sub (a b : Int) : Lib.Integers.Int64.sub (lr a) (lr b) = lr (a - b) := by
  apply bv64_inj.1
  simp only [bv64_sub, bv64_repr, intOfZ_zOfInt, Int.sub_eq_add_neg, BitVec.ofInt_add, BitVec.ofInt_neg,
    BitVec.sub_eq_add_neg]

theorem lr_ltu {a b : Nat} (ha : a < 2 ^ 64) (hb : b < 2 ^ 64) :
    Lib.Integers.Int64.ltu (lr a) (lr b) = decide (a < b) := by
  rw [bv64_ltu, lr_nat a ha, lr_nat b hb]

theorem lr_eq {a b : Nat} (ha : a < 2 ^ 64) (hb : b < 2 ^ 64) :
    Lib.Integers.Int64.eq (lr a) (lr b) = decide (a = b) := by
  rw [bv64_eq]
  refine decide_eq_decide.2 ⟨fun h => ?_, fun h => by rw [h]⟩
  rw [← lr_nat a ha, ← lr_nat b hb, h]

theorem ir_ltu {a b : Nat} (ha : a < 2 ^ 32) (hb : b < 2 ^ 32) :
    Lib.Integers.Int.ltu (ir a) (ir b) = decide (a < b) := by
  rw [bv32_ltu, toNat_ir (by omega) (by omega), toNat_ir (by omega) (by omega)]; simp

theorem signed_ir {a : Int} (h : InInt a) : Lib.Integers.Int64.repr (Lib.Integers.Int.signed (ir a)) = lr a :=
  cast_int_long_ir h

/-! ## `a && c` -/

variable {xi : ExternalCalls} {ge : genv}

/-- One `&&`, as SimplExpr writes it: `t = a && c`, `c` only looked at when `a`. -/
theorem wp_and {f : function} {Q : Post} {e : env} {le : temp_env} {m : mem} {t : ident} {a c : expr} (p q : Bool)
    (ha : Exec.evalExpr ge e le m a = some (Val.of_bool p)) (hta : typeof a = tint) (htc : typeof c = tint)
    (hc : p = true → Exec.evalExpr ge e le m c = some (Val.of_bool q))
    (h : Q.normal E0 e (PTree.set t (Val.of_bool (p && q)) le) m) :
    Wp xi ge f (.Sifthenelse a (.Ssequence .Sskip (.Sset t (.Ecast c tbool))) (.Sset t (ci 0 tint))) Q e le m := by
  refine wp_if (b := p) ha (by rw [hta]; simp) ?_
  cases p with
  | false => exact wp_set (v := .Vint (ir 0)) rfl (by rw [Bool.false_and] at h; exact h)
  | true =>
    apply wp_seq; apply wp_skip
    refine wp_set (v := Val.of_bool q) ?_ (by simpa [seqPost, Post.after] using h)
    simp only [Exec.evalExpr, hc rfl, htc]
    cases q <;> rfl

/-! ## Entering and leaving a function without variables in memory -/

theorem norepet_of_nodup {A : Type} : ∀ {l : List A}, l.Nodup → Lib.Coqlib.list_norepet l
  | [], _ => .nil _
  | _ :: _, h => .cons _ (List.nodup_cons.1 h).1 (norepet_of_nodup (List.nodup_cons.1 h).2)

theorem free_empty (m : mem) : Mem.free_list m (blocks_of_env ge empty_env) = some m := rfl

/-! ## Bytes in memory -/

/-- Byte `i` of `s` as a number (0 past the end, never used). -/
def byte (s : List UInt8) (i : Nat) : Nat := (s.getD i 0).toNat

theorem byte_lt (s : List UInt8) (i : Nat) : byte s i < 256 := UInt8.toNat_lt _

/-- C's `p + i` for a `char` pointer. -/
def plus (ofs : ptrofs) (i : Nat) : ptrofs :=
  Ptrofs.add ofs (Ptrofs.mul (Ptrofs.repr (zOfInt 1)) (Ptrofs.of_int64 (lr i)))

/-- The bytes `s` lie at `ofs` in block `b`, readable. -/
def Bytes (m : mem) (b : block) (ofs : ptrofs) (s : List UInt8) : Prop :=
  ∀ i < s.length, Mem.loadv .Mint8unsigned m (.Vptr b (plus ofs i)) = some (.Vint (ir (byte s i)))

/-- `p[idx]`. -/
theorem eval_byte {m : mem} {b : block} {ofs : ptrofs} {s : List UInt8} (hs : Bytes m b ofs s) {e : env} {le : temp_env}
    {p : ident} {idx : expr} {i : Nat} (hp : PTree.get p le = some (.Vptr b ofs))
    (hi : Exec.evalExpr ge e le m idx = some (.Vlong (lr i))) (ht : typeof idx = tulong) (hl : i < s.length) :
    Exec.evalExpr ge e le m (.Ederef (.Ebinop .Oadd (.Etempvar p (tptr tuchar)) idx (tptr tuchar)) tuchar) =
      some (.Vint (ir (byte s i))) := by
  simp only [Exec.evalExpr, hp, hi, ht, show ∀ t, typeof (.Etempvar p t) = t from fun _ => rfl, Exec.add_pul]
  exact hs i hl

end Homeros
