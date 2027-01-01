import HomerosProof.Logic

/-! # `step`: one character

`step(s, n, i)` returns `len` of the bytes from `i` on, reads only bytes of
`s`, and changes nothing. -/

namespace Homeros

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

open Homeros.U16 (len conts isCont)

/-! ## `len`, as the C tests it -/

/-- Bytes in the character at `i`. -/
def lenAt (s : List UInt8) (i : Nat) : Nat := match s.drop i with | [] => 0 | a :: r => len a r

/-- `s[i + k]` continues a character. -/
def ge80 (s : List UInt8) (i : Nat) : Bool := !decide (byte s i < 128)
def ltC0 (s : List UInt8) (i : Nat) : Bool := decide (byte s i < 192)

/-- `lo <= s[i] < hi` and `k` bytes are left. -/
def lead (s : List UInt8) (i lo hi k : Nat) : Bool :=
  !decide (byte s i < lo) && decide (byte s i < hi) && !decide (s.length - i < k)

def is4 (s : List UInt8) (i : Nat) : Bool :=
  lead s i 240 248 4 && ge80 s (i + 1) && ltC0 s (i + 1) && ge80 s (i + 2) && ltC0 s (i + 2) && ge80 s (i + 3) && ltC0 s (i + 3)
def is3 (s : List UInt8) (i : Nat) : Bool :=
  lead s i 224 240 3 && ge80 s (i + 1) && ltC0 s (i + 1) && ge80 s (i + 2) && ltC0 s (i + 2)
def is2 (s : List UInt8) (i : Nat) : Bool :=
  lead s i 192 224 2 && ge80 s (i + 1) && ltC0 s (i + 1)

theorem lenAt_eq (s : List UInt8) (i : Nat) (h : i < s.length) :
    lenAt s i = if is4 s i then 4 else if is3 s i then 3 else if is2 s i then 2 else 1 := by
  have hb : ∀ k, byte s (i + k) = byte (s.drop i) k := by intro k; simp [byte, List.getD_eq_getElem?_getD]
  have hb0 : byte s i = byte (s.drop i) 0 := hb 0
  have hl : s.length - i = (s.drop i).length := by simp
  have hne : s.drop i ≠ [] := by simp; omega
  simp only [is4, is3, is2, lead, ge80, ltC0, lenAt, hb, hb0, hl]
  generalize s.drop i = t at *
  match t with
  | [] => exact absurd rfl hne
  | [a] => simp [byte, len, conts, isCont, UInt8.le_iff_toNat_le, UInt8.lt_iff_toNat_lt]
  | [a, b] => simp [byte, len, conts, isCont, UInt8.le_iff_toNat_le, UInt8.lt_iff_toNat_lt, and_assoc]
  | [a, b, c] => simp [byte, len, conts, isCont, UInt8.le_iff_toNat_le, UInt8.lt_iff_toNat_lt, and_assoc]
  | a :: b :: c :: d :: r => simp [byte, len, conts, isCont, UInt8.le_iff_toNat_le, UInt8.lt_iff_toNat_lt, and_assoc]

/-! ## The body of `step` -/

abbrev I := prog.id.i
abbrev N := prog.id.n
abbrev S := prog.id.s
abbrev C := prog.id.c

abbrev idx (k : Int) : expr := .Ebinop .Oadd (.Etempvar I tulong) (ci k tint) tulong
abbrev sAt (x : expr) : expr := .Ederef (.Ebinop .Oadd (.Etempvar S (tptr tuchar)) x (tptr tuchar)) tuchar
abbrev cGe (k : Int) : expr := .Ebinop .Oge (.Etempvar C tuint) (ci k tint) tint
abbrev cLt (k : Int) : expr := .Ebinop .Olt (.Etempvar C tuint) (ci k tint) tint
abbrev left (k : Int) : expr := .Ebinop .Oge (.Ebinop .Osub (.Etempvar N tulong) (.Etempvar I tulong) tulong) (ci k tint) tint
abbrev sGe (k : Int) : expr := .Ebinop .Oge (sAt (idx k)) (ci 128 tint) tint
abbrev sLt (k : Int) : expr := .Ebinop .Olt (sAt (idx k)) (ci 192 tint) tint

abbrev andS (t : Nat) (a c : expr) : statement :=
  .Sifthenelse a (.Ssequence .Sskip (.Sset (idOf t) (.Ecast c tbool))) (.Sset (idOf t) (ci 0 tint))
abbrev more (s : statement) (t : Nat) (c : expr) : statement := .Ssequence s (andS (t + 1) (.Etempvar (idOf t) tint) c)
abbrev ret (k : Int) : statement := .Ssequence .Sskip (.Sreturn (some (ci k tint)))
abbrev leadS (t : Nat) (lo hi k : Int) : statement := more (.Ssequence .Sskip (andS t (cGe lo) (cLt hi))) t (left k)
abbrev contS (s : statement) (t : Nat) (k : Int) : statement := more (more s t (sGe k)) (t + 1) (sLt k)
abbrev retIf (s : statement) (t : Nat) (k : Int) : statement :=
  .Ssequence s (.Sifthenelse (.Etempvar (idOf t) tint) (ret k) .Sskip)

kernel_rfl step_body : prog.body.«u16:step» =
  .Ssequence (.Ssequence .Sskip (.Sset C (sAt (.Etempvar I tulong))))
    (.Ssequence (retIf (contS (contS (contS (leadS 72 240 248 4) 73 1) 75 2) 77 3) 79 4)
      (.Ssequence (retIf (contS (contS (leadS 80 224 240 3) 81 1) 83 2) 85 3)
        (.Ssequence (retIf (contS (leadS 86 192 224 2) 87 1) 89 2) (ret 1))))


/-! ## Running it -/

variable {xi : ExternalCalls} {ge : genv}

/-- The temporaries while `step` runs. -/
structure Regs (b : block) (ofs : ptrofs) (s : List UInt8) (i : Nat) (le : temp_env) : Prop where
  gs : PTree.get S le = some (.Vptr b ofs)
  gn : PTree.get N le = some (.Vlong (lr s.length))
  gi : PTree.get I le = some (.Vlong (lr i))
  gc : PTree.get C le = some (.Vint (ir (byte s i)))

/-- `t` is none of the function's own variables. -/
abbrev Temp (t : Nat) : Prop := S ≠ idOf t ∧ N ≠ idOf t ∧ I ≠ idOf t ∧ C ≠ idOf t

theorem Regs.set {b ofs s i le} (h : Regs b ofs s i le) {t : Nat} (ht : Temp t) (v : val) :
    Regs b ofs s i (PTree.set (idOf t) v le) :=
  ⟨by rw [temps_gso _ _ ht.1]; exact h.gs, by rw [temps_gso _ _ ht.2.1]; exact h.gn,
   by rw [temps_gso _ _ ht.2.2.1]; exact h.gi, by rw [temps_gso _ _ ht.2.2.2]; exact h.gc⟩

/-- After a chain of `&&`: temporary `t` holds `p`, nothing else changed. -/
abbrev Holds (e : env) (m : mem) (b : block) (ofs : ptrofs) (s : List UInt8) (i t : Nat) (p : Bool) : Post where
  normal tr e' le' m' := tr = E0 ∧ e' = e ∧ m' = m ∧ Regs b ofs s i le' ∧
    PTree.get (idOf t) le' = some (Val.of_bool p)

section
variable {f : function} {e : env} {m : mem} {b : block} {ofs : ptrofs} {s : List UInt8} {i : Nat}
  (hm : Bytes m b ofs s) (hn : s.length < 2 ^ 64) (hi : i < s.length)

theorem eval_cGe {le} (h : Regs b ofs s i le) (k : Nat) (hk : k < 256) :
    Exec.evalExpr ge e le m (cGe k) = some (Val.of_bool (!decide (byte s i < k))) := by
  have := byte_lt s i
  simp only [Exec.evalExpr, h.gc, typeof, ge_ui, ir_ltu (show byte s i < 2 ^ 32 by omega) (show k < 2 ^ 32 by omega)]

theorem eval_cLt {le} (h : Regs b ofs s i le) (k : Nat) (hk : k < 256) :
    Exec.evalExpr ge e le m (cLt k) = some (Val.of_bool (decide (byte s i < k))) := by
  have := byte_lt s i
  simp only [Exec.evalExpr, h.gc, typeof, lt_ui, ir_ltu (show byte s i < 2 ^ 32 by omega) (show k < 2 ^ 32 by omega)]

include hn hi in
theorem eval_left {le} (h : Regs b ofs s i le) (k : Nat) (hk : k < 256) :
    Exec.evalExpr ge e le m (left k) = some (Val.of_bool (!decide (s.length - i < k))) := by
  simp only [Exec.evalExpr, h.gn, h.gi, typeof, sub_ll, ge_li, lr_sub, cast_int_long_ir (show InInt (k : Int) by omega)]
  rw [show ((s.length : Int) - i) = ((s.length - i : Nat) : Int) by omega,
    lr_ltu (by omega) (by omega)]

include hm in
theorem eval_sGe {le} (h : Regs b ofs s i le) (k : Nat) (h8 : k < 256) (hk : i + k < s.length) :
    Exec.evalExpr ge e le m (sGe k) = some (Val.of_bool (ge80 s (i + k))) := by
  have := byte_lt s (i + k)
  have hx : Exec.evalExpr ge e le m (idx k) = some (.Vlong (lr ((i + k : Nat) : Int))) := by
    simp only [Exec.evalExpr, h.gi, typeof, Exec.add_li, signed_ir (show InInt (k : Int) by omega), lr_add]
    rfl
  have := eval_byte (ge := ge) hm (e := e) h.gs hx rfl hk
  rw [Exec.evalExpr, this]
  simp only [Exec.evalExpr, typeof, ge_ci, ge80]
  rw [ir_lt ⟨by omega, by omega⟩ ⟨by omega, by omega⟩, decide_eq_decide.2 (show ((byte s (i + k) : Int) < 128) ↔ byte s (i + k) < 128 by omega)]

include hm in
theorem eval_sLt {le} (h : Regs b ofs s i le) (k : Nat) (h8 : k < 256) (hk : i + k < s.length) :
    Exec.evalExpr ge e le m (sLt k) = some (Val.of_bool (ltC0 s (i + k))) := by
  have := byte_lt s (i + k)
  have hx : Exec.evalExpr ge e le m (idx k) = some (.Vlong (lr ((i + k : Nat) : Int))) := by
    simp only [Exec.evalExpr, h.gi, typeof, Exec.add_li, signed_ir (show InInt (k : Int) by omega), lr_add]
    rfl
  have := eval_byte (ge := ge) hm (e := e) h.gs hx rfl hk
  rw [Exec.evalExpr, this]
  simp only [Exec.evalExpr, typeof, lt_ci, ltC0]
  rw [ir_lt ⟨by omega, by omega⟩ ⟨by omega, by omega⟩, decide_eq_decide.2 (show ((byte s (i + k) : Int) < 192) ↔ byte s (i + k) < 192 by omega)]

/-- `s0 && c`. -/
theorem wp_more {s0 : statement} {c : expr} {t : Nat} {p q : Bool} {le} (ht : Temp (t + 1)) (htc : typeof c = tint)
    (h0 : Wp xi ge f s0 (Holds e m b ofs s i t p) e le m)
    (hc : ∀ le', p = true → Regs b ofs s i le' → Exec.evalExpr ge e le' m c = some (Val.of_bool q)) :
    Wp xi ge f (more s0 t c) (Holds e m b ofs s i (t + 1) (p && q)) e le m := by
  apply wp_seq
  refine wp_conseq (Q := Holds e m b ofs s i t p) ?_ (fun _ _ _ _ h => h.elim) (fun _ _ _ _ h => h.elim) (fun _ _ _ h => h.elim) h0
  rintro t' e' le' m' ⟨rfl, rfl, rfl, hr, hp⟩
  refine wp_and p q ?_ rfl htc (fun h => hc _ h hr) ⟨rfl, rfl, rfl, hr.set ht _, temps_gss _ _ _⟩
  simpa only [Exec.evalExpr] using hp

include hn hi in
theorem wp_lead {t lo hi' k : Nat} {le} (ht : Temp t) (ht1 : Temp (t + 1)) (h1 : lo < 256) (h2 : hi' < 256) (h3 : k < 256)
    (hr : Regs b ofs s i le) :
    Wp xi ge f (leadS t lo hi' k) (Holds e m b ofs s i (t + 1) (lead s i lo hi' k)) e le m := by
  refine wp_more ht1 rfl ?_ (fun le' _ h => eval_left hn hi h k h3)
  apply wp_seq; apply wp_skip
  exact wp_and _ _ (eval_cGe hr lo h1) rfl rfl (fun _ => eval_cLt hr hi' h2)
    ⟨rfl, rfl, rfl, hr.set ht _, temps_gss _ _ _⟩

include hm in
theorem wp_cont {s0 : statement} {t k : Nat} {p : Bool} {le} (ht1 : Temp (t + 1)) (ht2 : Temp (t + 1 + 1)) (hk : k < 256)
    (hp : p = true → i + k < s.length) (h0 : Wp xi ge f s0 (Holds e m b ofs s i t p) e le m) :
    Wp xi ge f (contS s0 t k) (Holds e m b ofs s i (t + 1 + 1) (p && ge80 s (i + k) && ltC0 s (i + k))) e le m :=
  wp_more ht2 rfl (wp_more ht1 rfl h0 fun _ h hr => eval_sGe hm hr k hk (hp h))
    fun _ h hr => eval_sLt hm hr k hk (hp (Bool.and_eq_true_iff.1 h).1)

/-- What `return k` gives. -/
abbrev Rets (e : env) (m : mem) (k : Nat) (Q : Post) : Prop := e = empty_env ∧ Q.ret E0 (.Vlong (lr k)) m

theorem wp_ret {k : Nat} (hk : k < 256) {Q : Post} {le} (hf : f.fn_return = tulong) (h : Q.ret E0 (.Vlong (lr k)) m) :
    Wp xi ge f (ret k) Q empty_env le m := by
  apply wp_seq; apply wp_skip
  apply wp_return_some_eval
  simp only [Exec.evalExpr, typeof, hf, Exec.cast_il, cast_int_long_ir (show InInt (k : Int) by omega), free_empty]
  exact h

/-- `if (chain) return k;` and then `s2`. -/
theorem wp_retIf {s0 s2 : statement} {t k : Nat} {p : Bool} {Q : Post} {le} (hk : k < 256) (hf : f.fn_return = tulong)
    (h0 : Wp xi ge f s0 (Holds empty_env m b ofs s i t p) empty_env le m)
    (h1 : p = true → Q.ret E0 (.Vlong (lr k)) m)
    (h2 : p = false → ∀ le', Regs b ofs s i le' → Wp xi ge f s2 Q empty_env le' m) :
    Wp xi ge f (.Ssequence (retIf s0 t k) s2) Q empty_env le m := by
  apply wp_seq; apply wp_seq
  refine wp_conseq (Q := Holds empty_env m b ofs s i t p) ?_ (fun _ _ _ _ h => h.elim) (fun _ _ _ _ h => h.elim) (fun _ _ _ h => h.elim) h0
  rintro t' e' le' m' ⟨rfl, rfl, rfl, hr, hp⟩
  refine wp_if (b := p) (by simpa only [Exec.evalExpr] using hp) (by simp [typeof]) ?_
  cases p with
  | true => exact wp_ret hk hf (h1 rfl)
  | false => exact wp_skip (h2 rfl _ hr)

end

/-! ## Its specification -/

/-- `step(s, n, i)` for a byte `i` of `s`. -/
def stepSpec (b : block) (ofs : ptrofs) (s : List UInt8) (i : Nat) : FunSpec where
  pre args m := args = [.Vptr b ofs, .Vlong (lr s.length), .Vlong (lr i)] ∧ Bytes m b ofs s ∧
    s.length < 2 ^ 64 ∧ i < s.length
  post _ m t v m' := t = E0 ∧ m' = m ∧ v = .Vlong (lr (lenAt s i))

theorem step_ok (b : block) (ofs : ptrofs) (s : List UInt8) (i : Nat) :
    Satisfies xi ge (.Internal prog.fn.«u16:step») (stepSpec b ofs s i) := by
  let le0 := PTree.set I (.Vlong (lr i)) (PTree.set N (.Vlong (lr s.length))
    (PTree.set S (.Vptr b ofs) (create_undef_temps prog.fn.«u16:step».fn_temps)))
  refine satisfies_internal (Entry := fun _ m₀ e le m => e = empty_env ∧ le = le0 ∧ m = m₀) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    exact ⟨empty_env, le0, m, ⟨.nil _, norepet_of_nodup (by decide),
      fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, .nil _ _, rfl⟩, rfl, rfl, rfl⟩
  · rintro args m₀ ⟨rfl, hm, hn, hi⟩
    rw [triple_iff_wp]
    rintro e le m ⟨rfl, rfl, rfl⟩
    rw [prog.fn.«u16:step».fn_body_eq, step_body]
    have hl := lenAt_eq s i hi
    have le4 : ∀ {lo hi' k}, lead s i lo hi' k = true → i + k ≤ s.length := by
      intro lo hi' k h; simp [lead] at h; omega
    have an : ∀ {p q : Bool}, (p && q) = true → p = true := fun h => (Bool.and_eq_true_iff.1 h).1
    have gs : PTree.get S le0 = some (.Vptr b ofs) := by simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
    have gn : PTree.get N le0 = some (.Vlong (lr s.length)) := by simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
    have gi : PTree.get I le0 = some (.Vlong (lr i)) := by simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
    apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_set (eval_byte hm gs (by simpa only [Exec.evalExpr] using gi) rfl hi) ?_
    have hr : Regs b ofs s i (PTree.set C (.Vint (ir (byte s i))) le0) :=
      ⟨by rw [temps_gso _ _ (by decide)]; exact gs, by rw [temps_gso _ _ (by decide)]; exact gn,
       by rw [temps_gso _ _ (by decide)]; exact gi, temps_gss _ _ _⟩
    refine wp_retIf (p := is4 s i) (by decide) rfl
      (wp_cont (k := 3) hm (by decide) (by decide) (by decide) (fun h => by have := le4 (an (an (an (an h)))); omega)
        (wp_cont (k := 2) hm (by decide) (by decide) (by decide) (fun h => by have := le4 (an (an h)); omega)
          (wp_cont (k := 1) hm (by decide) (by decide) (by decide) (fun h => by have := le4 h; omega)
            (wp_lead hn hi (by decide) (by decide) (by decide) (by decide) (by decide) hr))))
      (fun h => ?_) (fun h4 le' hr => ?_)
    · exact ⟨rfl, rfl, by rw [hl, h]; rfl⟩
    refine wp_retIf (p := is3 s i) (by decide) rfl
      (wp_cont (k := 2) hm (by decide) (by decide) (by decide) (fun h => by have := le4 (an (an h)); omega)
        (wp_cont (k := 1) hm (by decide) (by decide) (by decide) (fun h => by have := le4 h; omega)
          (wp_lead hn hi (by decide) (by decide) (by decide) (by decide) (by decide) hr)))
      (fun h => ?_) (fun h3 le' hr => ?_)
    · exact ⟨rfl, rfl, by rw [hl, h4, h]; rfl⟩
    refine wp_retIf (p := is2 s i) (by decide) rfl
      (wp_cont (k := 1) hm (by decide) (by decide) (by decide) (fun h => by have := le4 h; omega)
        (wp_lead hn hi (by decide) (by decide) (by decide) (by decide) (by decide) hr))
      (fun h => ?_) (fun h2 le' hr => ?_)
    · exact ⟨rfl, rfl, by rw [hl, h4, h3, h]; rfl⟩
    exact wp_ret (k := 1) (by decide) rfl ⟨rfl, rfl, by rw [hl, h4, h3, h2]; rfl⟩

end Homeros
