import HomerosProof.PWorld

/-! # Reading straight code

Most of the lexer and of run.c is straight code on `int`s, `size_t`s and the bytes of a text. `ev` and `run` say what such code comes to, as functions on what is known of the variables; `ev_ok` and `run_ok` show
once that they are right, so the proofs of the C functions speak of the text alone. `V.u` is "nothing known": code that `ev` does not know of comes to `V.u`, and then nothing can be proved of it. -/

namespace Homeros.Reader.Sp

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source
open Homeros.Split (ch)

/-- What is known of a value: an `int`, a `size_t`, a `long`, where a thing of ours stands (its number), byte `n` of the string literal, NULL. -/
inductive V | u | i (n : Int) | l (n : Nat) | q (n : Int) | r (k : Nat) | s (n : Nat) | nul

abbrev Key := Nat × ident
abbrev Tm := ident → V
abbrev Xs := Key → V

def put {K : Type} [DecidableEq K] (σ : K → V) (k : K) (v : V) : K → V := fun k' => if k' = k then v else σ k'
/-- Only this is known. -/
def lk {K : Type} [DecidableEq K] : List (K × V) → K → V
  | [] => fun _ => .u
  | (k, v) :: l => put (lk l) k v

/-- What `*`, `.` and names stand for in a function: where thing `k` is, its struct, where its part `j` is in it (`k0`: the thing itself), a name's number, and the string literal. -/
structure Env where
  at_ : Nat → block × Nat
  sk : Nat → ident
  fo : Nat → ident → Option Nat
  var : ident → Option (Nat × Nat)   -- with its type: 0 int, 1 size_t, 2 TsqlRd
  sid : ident
  sb : block
  sl : List UInt8

def val' (E : Env) : V → val
  | .u => .Vundef
  | .i n => .Vint (ir n)
  | .l n => .Vlong (lr n)
  | .q n => .Vlong (lr n)
  | .r k => .Vptr (E.at_ k).1 (ofs (E.at_ k).2)
  | .s n => .Vptr E.sb (ofs n)
  | .nul => .Vlong (lr 0)

def V.ok (E : Env) : V → Prop
  | .u => True
  | .i n => InInt n
  | .l n => n < 2 ^ 64
  | .q n => -2 ^ 63 ≤ n ∧ n < 2 ^ 63
  | .r k => (E.at_ k).2 < 2 ^ 32
  | .s n => n < E.sl.length
  | .nul => True

/-- `v` is what is known, and `w` the value. -/
def Is (E : Env) (v : V) (w : Option val) : Prop := v = .u ∨ (w = some (val' E v) ∧ v.ok E)

theorem Is.u {E : Env} {w : Option val} : Is E .u w := .inl rfl

abbrev na : attr := noattr
def toI (x : Lib.Integers.int) : Int := (bv32 x).toInt
theorem toI_ir {n : Int} (h : InInt n) : toI (ir n) = n := toInt_ir h
theorem ir_toI (x : Lib.Integers.int) : ir (toI x) = x := by apply bv32_inj.1; rw [bv32_ir]; simp [toI]
theorem toI_in (x : Lib.Integers.int) : InInt (toI x) := by have := (bv32 x).toInt_lt; have := (bv32 x).le_toInt; exact ⟨by simpa [toI] using this, by simpa [toI] using (bv32 x).toInt_lt⟩

def bi (p : Bool) : V := .i (if p then 1 else 0)

def cmp : binary_operation → Int → Int → Option Bool
  | .Oeq, a, b => some (decide (a = b))
  | .One, a, b => some (decide (a ≠ b))
  | .Olt, a, b => some (decide (a < b))
  | .Ogt, a, b => some (decide (b < a))
  | .Ole, a, b => some (decide (a ≤ b))
  | .Oge, a, b => some (decide (b ≤ a))
  | _, _, _ => none
def ocmp (o : Option Bool) : V := match o with | some b => bi b | none => .u

/-- Two operands. -/
def bin (L : Nat) (o : binary_operation) (t t' : type) (v w : V) : V :=
  match t, t', v, w with
  | .Tint .I32 .Signed ⟨false, none⟩, .Tint .I32 .Signed ⟨false, none⟩, .i a, .i b =>
    match o with
    | .Oadd => if InInt (a + b) then .i (a + b) else .u
    | .Osub => if InInt (a - b) then .i (a - b) else .u
    | o => ocmp (cmp o a b)
  | .Tint .I8 .Signed ⟨false, none⟩, .Tint .I32 .Signed ⟨false, none⟩, .i a, .i b => match o with | .One => bi (decide (a ≠ b)) | _ => .u
  | .Tlong .Unsigned ⟨false, none⟩, .Tint .I32 .Signed ⟨false, none⟩, .l a, .i b =>
    if 0 ≤ b then match o with
    | .Oadd => if a + b.toNat < 2 ^ 64 then .l (a + b.toNat) else .u
    | .Osub => if b.toNat ≤ a then .l (a - b.toNat) else .u
    | .Oeq => bi (decide (a = b.toNat))
    | .Oge => bi (decide (b.toNat ≤ a))
    | _ => .u
    else .u
  | .Tlong .Unsigned ⟨false, none⟩, .Tlong .Unsigned ⟨false, none⟩, .l a, .l b =>
    match o with
    | .Osub => if b ≤ a then .l (a - b) else .u
    | .Oeq => bi (decide (a = b))
    | .Olt => bi (decide (a < b))
    | .Ogt => bi (decide (b < a))
    | _ => .u
  | .Tlong .Signed ⟨false, none⟩, .Tint .I32 .Signed ⟨false, none⟩, .q a, .i b => match o with | .Olt => bi (decide (a < b)) | _ => .u
  | .Tpointer (.Tint .I8 .Signed ⟨false, none⟩) ⟨false, none⟩, .Tint .I32 .Signed ⟨false, none⟩, .s a, .i b => match o with | .Oadd => if b = 1 ∧ a + 1 < L then .s (a + 1) else .u | _ => .u
  | _, _, _, _ => .u

def un (o : unary_operation) (t : type) (v : V) : V :=
  match t, v, o with
  | .Tint .I32 .Signed ⟨false, none⟩, .i a, .Onotbool => bi (decide (a = 0))
  | .Tint .I32 .Signed ⟨false, none⟩, .i a, .Oneg => if InInt (-a) then .i (-a) else .u
  | _, _, _ => .u

def cst (t t' : type) (v : V) : V :=
  match t, t', v with
  | .Tint .I32 .Signed ⟨false, none⟩, .Tint .I32 .Signed ⟨false, none⟩, .i a => .i a
  | .Tint .I32 .Signed ⟨false, none⟩, .Tint .IBool .Signed ⟨false, none⟩, .i a => bi (decide (a ≠ 0))
  | .Tint .IBool .Signed ⟨false, none⟩, .Tint .I32 .Signed ⟨false, none⟩, .i a => .i a
  | .Tint .I32 .Signed ⟨false, none⟩, .Tlong .Unsigned ⟨false, none⟩, .i a => if 0 ≤ a then .l a.toNat else .u
  | .Tint .I32 .Signed ⟨false, none⟩, .Tlong .Signed ⟨false, none⟩, .i a => .q a
  | .Tlong .Unsigned ⟨false, none⟩, .Tlong .Unsigned ⟨false, none⟩, .l a => .l a
  | .Tlong .Unsigned ⟨false, none⟩, .Tlong .Signed ⟨false, none⟩, .l a => if a < 2 ^ 63 then .q a else .u
  | .Tlong .Signed ⟨false, none⟩, .Tlong .Signed ⟨false, none⟩, .q a => .q a
  | .Tpointer _ ⟨false, none⟩, .Tpointer _ ⟨false, none⟩, .r k => .r k
  | .Tpointer _ ⟨false, none⟩, .Tpointer _ ⟨false, none⟩, .s k => .s k
  | .Tarray _ _ ⟨false, none⟩, .Tpointer _ ⟨false, none⟩, .s k => .s k
  | .Tpointer _ ⟨false, none⟩, .Tint .IBool .Signed ⟨false, none⟩, .s _ => bi true
  | .Tpointer _ ⟨false, none⟩, .Tint .IBool .Signed ⟨false, none⟩, .nul => bi false
  | _, _, _ => .u

/-- A value read at a type. -/
def rd (t : type) (v : V) : V :=
  match t, v with
  | .Tint .I32 .Signed ⟨false, none⟩, .i a => .i a
  | .Tlong .Unsigned ⟨false, none⟩, .l a => .l a
  | _, _ => .u

abbrev k0 : ident := idOf 1

def ev (E : Env) (σ : Tm) (x : Xs) : expr → V
  | .Econst_int n (.Tint .I32 .Signed ⟨false, none⟩) => .i (toI n)
  | .Etempvar t _ => σ t
  | .Eunop o a _ => un o (typeof a) (ev E σ x a)
  | .Ebinop o a b _ => bin E.sl.length o (typeof a) (typeof b) (ev E σ x a) (ev E σ x b)
  | .Ecast a t => cst (typeof a) t (ev E σ x a)
  | .Ederef (.Etempvar i _) t => match σ i, t with
    | .r k, t => if (E.fo k k0).isSome then rd t (x (k, k0)) else .u
    | .s n, .Tint .I8 .Signed ⟨false, none⟩ => match E.sl[n]? with | some b => .i (sval b) | none => .u
    | _, _ => .u
  | .Efield (.Ederef (.Etempvar i _) (.Tstruct s ⟨false, none⟩)) j t => match σ i with
    | .r k => if s = E.sk k ∧ j ≠ k0 ∧ (E.fo k j).isSome then rd t (x (k, j)) else .u
    | _ => .u
  | .Evar i (.Tarray _ _ ⟨false, none⟩) => if i = E.sid ∧ 0 < E.sl.length then .s 0 else .u
  | .Evar i (.Tint .I32 .Signed ⟨false, none⟩) => match E.var i with | some (k, 0) => if (E.fo k k0).isSome then rd tint (x (k, k0)) else .u | _ => .u
  | .Evar i (.Tlong .Unsigned ⟨false, none⟩) => match E.var i with | some (k, 1) => if (E.fo k k0).isSome then rd tulong (x (k, k0)) else .u | _ => .u
  | .Eaddrof (.Evar i (.Tint .I32 .Signed ⟨false, none⟩)) _ => match E.var i with | some (k, 0) => .r k | _ => .u
  | .Eaddrof (.Evar i (.Tlong .Unsigned ⟨false, none⟩)) _ => match E.var i with | some (k, 1) => .r k | _ => .u
  | .Eaddrof (.Evar i (.Tstruct s ⟨false, none⟩)) _ => match E.var i with | some (k, 2) => if s = k0 then .r k else .u | _ => .u
  | _ => .u

/-- Is it true? -/
def tr (t : type) (v : V) : Option Bool :=
  match t, v with
  | .Tint .I32 .Signed ⟨false, none⟩, .i a => some (decide (a ≠ 0))
  | .Tint .I8 .Signed ⟨false, none⟩, .i a => some (decide (a ≠ 0))
  | .Tlong .Unsigned ⟨false, none⟩, .l a => some (decide (a ≠ 0))
  | _, _ => none

/-- In memory: what `x` says is so, and the string literal is there. -/
structure Rx (E : Env) (x : Xs) (m : mem) : Prop where
  one : ∀ k j o, E.fo k j = some o → match x (k, j) with
    | .u => True
    | .i n => Mem.load .Mint32 m (E.at_ k).1 (zOfInt ((E.at_ k).2 + o : Nat)) = some (.Vint (ir n)) ∧ InInt n
    | .l n => Mem.load .Mint64 m (E.at_ k).1 (zOfInt ((E.at_ k).2 + o : Nat)) = some (.Vlong (lr n)) ∧ n < 2 ^ 64
    | _ => False
  str : Held m E.sb 0 E.sl

/-- A name's type. -/
def vt : Nat → type | 0 => tint | 1 => tulong | _ => tRd

/-- What is so of the surroundings all the while. -/
structure Fits (ge : genv) (e : env) (E : Env) : Prop where
  at_ : ∀ k, (E.at_ k).2 < 2 ^ 32
  fo0 : ∀ k o, E.fo k k0 = some o → o = 0
  fld : ∀ k j o, j ≠ k0 → E.fo k j = some o → Fld ge (.Tstruct (E.sk k) na) j o ∧ o < 2 ^ 32
  var : ∀ i k n, E.var i = some (k, n) → (E.at_ k).2 = 0 ∧ PTree.get i e = some ((E.at_ k).1, vt n)
  sid : 0 < E.sl.length → ∀ t n, Exec.lvalOfVar ge e E.sid (.Tarray t n na) = some (E.sb, ofs 0, .Full)
  sl : E.sl.length < 1000

def Rt (E : Env) (σ : Tm) (le : temp_env) : Prop := ∀ i, Is E (σ i) (PTree.get i le)

/-! ## `ev` is right -/

variable {ge : genv} {e : env} {le : temp_env} {m : mem} {E : Env} {σ : Tm} {x : Xs}

theorem of_bi {p : Bool} : val' E (bi p) = Val.of_bool p := by cases p <;> rfl
theorem bi_ok {p : Bool} : (bi p).ok E := by cases p <;> exact ⟨by decide, by decide⟩
theorem is_bi {p : Bool} {w : Option val} (h : w = some (Val.of_bool p)) : Is E (bi p) w := .inr ⟨by rw [h, of_bi], bi_ok⟩
theorem is_i {n : Int} {w : Option val} (h : w = some (.Vint (ir n))) (h' : InInt n) : Is E (.i n) w := .inr ⟨h, h'⟩
theorem is_l {n : Nat} {w : Option val} (h : w = some (.Vlong (lr n))) (h' : n < 2 ^ 64) : Is E (.l n) w := .inr ⟨h, h'⟩

theorem lr_lt {a b : Int} (ha : -2 ^ 63 ≤ a ∧ a < 2 ^ 63) (hb : -2 ^ 63 ≤ b ∧ b < 2 ^ 63) : Lib.Integers.Int64.lt (lr a) (lr b) = decide (a < b) := by
  have t : ∀ {c : Int}, -2 ^ 63 ≤ c ∧ c < 2 ^ 63 → (bv64 (lr c)).toInt = c := fun h => by rw [bv64_repr, intOfZ_zOfInt, BitVec.toInt_ofInt]; simp only [Int.bmod]; split <;> omega
  rw [show Lib.Integers.Int64.lt (lr a) (lr b) = decide ((bv64 (lr a)).toInt < (bv64 (lr b)).toInt) from toBV_lt (by decide) _ _, t ha, t hb]

theorem bin_ok (ce : composite_env) {v w : V} {t t' : type} {o : binary_operation} (hv : v.ok E) (hw : w.ok E) : Is E (bin E.sl.length o t t' v w) (sem_binary_operation ce o (val' E v) t (val' E w) t' m) := by
  unfold bin
  split
  · rename_i a b; have hv : InInt a := hv; have hw : InInt b := hw
    split
    · split
      · exact is_i (by rw [val', val', Exec.add_ii, ir_add]) ‹_›
      · exact .u
    · split
      · exact is_i (by rw [val', val', Exec.sub_ii, ir_sub]) ‹_›
      · exact .u
    · cases o <;> first | exact .u | (refine is_bi ?_; simp only [val', Exec.eq_ii, Exec.ne_ii, Exec.lt_ii, Exec.gt_ii, Exec.le_ii, Exec.ge_ii, ir_eq hv hw, ir_lt hv hw, ir_lt hw hv]; first | done | (simp; done) | (congr 2; rw [← decide_not]; exact decide_eq_decide.2 (by omega)) | (simp; done))
  · rename_i a b; have hv : InInt a := hv; have hw : InInt b := hw
    split
    · exact is_bi (show some (Val.of_bool (!Lib.Integers.Int.eq (ir a) (ir b))) = _ by rw [ir_eq hv hw, decide_not])
    · exact .u
  · rename_i a b; have hv : a < 2 ^ 64 := hv; have hw : InInt b := hw
    split
    · rename_i hb; obtain ⟨n, rfl⟩ := Int.eq_ofNat_of_zero_le hb
      have hn : n < 2 ^ 64 := by omega
      split
      · split
        · exact is_l (by simp only [val', Exec.add_li, signed_ir hw, lr_add]; rfl) ‹_›
        · exact .u
      · split
        · rename_i h; have h : n ≤ a := h
          refine is_l (show some (Common.Values.val.Vlong (Lib.Integers.Int64.sub (lr a) (Lib.Integers.Int64.repr (Lib.Integers.Int.signed (ir (n : Int)))))) = _ from ?_) (by omega)
          rw [signed_ir hw, lr_sub, Int.toNat_natCast, Int.ofNat_sub h]
        · exact .u
      · exact is_bi (by simp only [val', Exec.eq_li, cast_int_long_ir hw, lr_eq hv hn]; rfl)
      · exact is_bi (by simp only [val', ge_li, cast_int_long_ir hw, lr_ltu hv hn, ← decide_not, Nat.not_lt]; rfl)
      · exact .u
    · exact .u
  · rename_i a b; have hv : a < 2 ^ 64 := hv; have hw : b < 2 ^ 64 := hw
    split
    · split
      · exact is_l (by simp only [val', sub_ll, lr_sub, Int.ofNat_sub ‹b ≤ a›]) (by omega)
      · exact .u
    · exact is_bi (show some (Val.of_bool (Lib.Integers.Int64.eq (lr a) (lr b))) = _ by rw [lr_eq hv hw])
    · exact is_bi (by simp only [val', Exec.lt_ll, lr_ltu hv hw])
    · exact is_bi (by simp only [val', Exec.gt_ll, lr_ltu hw hv])
    · exact .u
  · rename_i a b; have hv : -2 ^ 63 ≤ a ∧ a < 2 ^ 63 := hv; have hw : InInt b := hw
    split
    · refine is_bi (show some (Val.of_bool (Lib.Integers.Int64.lt (lr a) (Lib.Integers.Int64.repr (Lib.Integers.Int.signed (ir b))))) = _ from ?_)
      rw [signed_ir hw, lr_lt hv (by omega)]
    · exact .u
  · rename_i a b
    split
    · split
      · rename_i h; obtain ⟨rfl, h⟩ := h
        exact .inr ⟨congrArg (fun z => some (Common.Values.val.Vptr E.sb z)) (ofs_add a 1), h⟩
      · exact .u
    · exact .u
  · exact .u

theorem un_ok {v : V} {t : type} {o : unary_operation} (hv : v.ok E) : Is E (un o t v) (sem_unary_operation o (val' E v) t m) := by
  unfold un
  split
  · have hv : InInt _ := hv
    refine is_bi ?_
    show some (Val.of_bool (!!Lib.Integers.Int.eq (ir _) (ir 0))) = _
    rw [Bool.not_not, ir_eq hv ⟨by omega, by omega⟩]
  · split
    · rename_i a h
      refine is_i ?_ h
      rw [val', Exec.neg_i]; congr 2; apply bv32_inj.1; rw [bv32_ir, BitVec.ofInt_neg, ← bv32_ir]; exact bv32_neg _
    · exact .u
  · exact .u

theorem ob {p : Bool} : (if p = true then Lib.Integers.Int.zero else Lib.Integers.Int.one) = ir (if (!p) then 1 else 0) := by cases p <;> rfl

theorem held_weak {b : block} {s : List UInt8} (h : Held m b 0 s) {k : Nat} (hk : k < s.length) (hs : s.length < 1000) : Mem.weak_valid_pointer m b (Ptrofs.unsigned (ofs k)) = true := by
  rw [unsigned_ofs (by omega)]
  have := (Mem.loadbytes_range_perm _ _ _ _ _ h) (zOfInt k) ⟨by show intOfZ _ ≤ intOfZ _; simp only [intOfZ_zOfInt]; omega, by show intOfZ _ < intOfZ (ZArith.BinInt.Z.add _ _); simp only [intOfZ_add, intOfZ_zOfInt]; omega⟩
  exact Mem.valid_pointer_implies _ _ _ ((Mem.valid_pointer_nonempty_perm _ _ _).2 (Mem.perm_implies _ _ _ _ _ _ this (by constructor)))

theorem cst_ok {v : V} {t t' : type} (hl : E.sl.length < 1000) (hx : Held m E.sb 0 E.sl) (hv : v.ok E) : Is E (cst t t' v) (sem_cast (val' E v) t t' m) := by
  unfold cst
  split
  · exact is_i rfl hv
  · have hv : InInt _ := hv
    refine is_i ?_ (by split <;> exact ⟨by decide, by decide⟩)
    rw [val', Exec.cast_ib, show Lib.Integers.Int.zero = ir 0 from rfl, ir_eq hv ⟨by decide, by decide⟩]
    rename_i a _; by_cases h : a = 0 <;> simp [h]; rfl
  · exact is_i rfl hv
  · have hv : InInt _ := hv
    split
    · rename_i h; obtain ⟨n, rfl⟩ := Int.eq_ofNat_of_zero_le h
      exact is_l (by rw [val', Exec.cast_il, cast_int_long_ir hv]; rfl) (by omega)
    · exact .u
  · have hv : InInt _ := hv
    exact .inr ⟨congrArg some (congrArg Common.Values.val.Vlong (signed_ir hv)), by show -2 ^ 63 ≤ _ ∧ _ < 2 ^ 63; omega⟩
  · exact is_l rfl hv
  · split
    · exact .inr ⟨rfl, by show -2 ^ 63 ≤ _ ∧ _ < 2 ^ 63; omega⟩
    · exact .u
  · exact .inr ⟨rfl, hv⟩
  · exact .inr ⟨rfl, hv⟩
  · exact .inr ⟨rfl, hv⟩
  · exact .inr ⟨rfl, hv⟩
  · rename_i k; have hv : k < E.sl.length := hv
    refine is_bi ?_
    show (if Mem.weak_valid_pointer m E.sb (Ptrofs.unsigned (ofs k)) = true then _ else _) = _
    rw [ite_eq_left (held_weak hx hv hl)]; rfl
  · exact is_bi rfl
  · exact .u

theorem rd_ok {b : block} {o : Nat} {v : V} {t : type} (h : match v with
    | .u => True
    | .i n => Mem.load .Mint32 m b (zOfInt o) = some (.Vint (ir n)) ∧ InInt n
    | .l n => Mem.load .Mint64 m b (zOfInt o) = some (.Vlong (lr n)) ∧ n < 2 ^ 64
    | _ => False) (ho : o < 2 ^ 64) : Is E (rd t v) (Exec.derefLoc t m b (ofs o) .Full) := by
  unfold rd
  split
  · refine is_i ?_ h.2; show Mem.load _ _ _ (Ptrofs.unsigned (ofs o)) = _; rw [unsigned_ofs ho]; exact h.1
  · refine is_l ?_ h.2; show Mem.load _ _ _ (Ptrofs.unsigned (ofs o)) = _; rw [unsigned_ofs ho]; exact h.1
  · exact .u

theorem tmpv {i : ident} {v : V} (h : Rt E σ le) (hi : σ i = v) (hv : v ≠ .u := by nofun) : PTree.get i le = some (val' E v) := (hi ▸ h i).elim (fun h => absurd h hv) (·.1)

/-- A thing of ours, read whole. -/
theorem whole (F : Fits ge e E) (hx : Rx E x m) {k : Nat} {t : type} {a : expr} (h : Exec.evalExpr ge e le m a = Exec.derefLoc t m (E.at_ k).1 (ofs (E.at_ k).2) .Full) (hk : (E.fo k k0).isSome) :
    Is E (rd t (x (k, k0))) (Exec.evalExpr ge e le m a) := by
  obtain ⟨o, ho⟩ := Option.isSome_iff_exists.1 hk
  have := hx.one k k0 o ho
  rw [F.fo0 _ _ ho] at this
  rw [h]; exact rd_ok this (by have := F.at_ k; omega)

theorem named (F : Fits ge e E) {i : ident} {k n : Nat} (h : E.var i = some (k, n)) : Exec.lvalOfVar ge e i (vt n) = some ((E.at_ k).1, ofs (E.at_ k).2, .Full) := by
  have := F.var i k n h
  simp only [Exec.lvalOfVar, this.2, this.1]; rfl
theorem named0 (F : Fits ge e E) {i : ident} {k n : Nat} {t : type} (h : E.var i = some (k, n)) (ht : vt n = t) : Exec.evalExpr ge e le m (.Evar i t) = Exec.derefLoc t m (E.at_ k).1 (ofs (E.at_ k).2) .Full := by
  subst ht; rw [Exec.evalExpr, named F h]
theorem namedA (F : Fits ge e E) {i : ident} {k n : Nat} {t t' : type} (h : E.var i = some (k, n)) (ht : vt n = t) : Exec.evalExpr ge e le m (.Eaddrof (.Evar i t) t') = some (val' E (.r k)) := by
  subst ht; rw [Exec.evalExpr, Exec.evalLvalue, named F h]; rfl

theorem ev_ok (F : Fits ge e E) (hx : Rx E x m) (hσ : Rt E σ le) : ∀ a, Is E (ev E σ x a) (Exec.evalExpr ge e le m a) := by
  intro a
  fun_induction ev E σ x a with
  | case1 n => exact is_i (by rw [ir_toI]; rfl) (toI_in n)
  | case2 t => exact hσ t
  | case3 o a t ih =>
    rcases ih with h | ⟨h, h'⟩
    · rw [h]; unfold un; split <;> first | exact .u | contradiction
    · simp only [Exec.evalExpr, h]; exact un_ok h'
  | case4 o a b t iha ihb =>
    rcases iha with h | ⟨h, h'⟩
    · rw [h]; unfold bin; split <;> first | exact .u | contradiction
    · rcases ihb with k | ⟨k, k'⟩
      · rw [k]; unfold bin; split <;> first | exact .u | contradiction
      · simp only [Exec.evalExpr, h, k]; exact bin_ok _ h' k'
  | case5 a t ih =>
    rcases ih with h | ⟨h, h'⟩
    · rw [h]; unfold cst; split <;> first | exact .u | contradiction
    · simp only [Exec.evalExpr, h]; exact cst_ok F.sl hx.str h'
  | case6 i t k t' hi hk => exact whole F hx (by simp only [Exec.evalExpr, tmpv hσ hi]; rfl) hk
  | case8 i t n hn b hb =>
    obtain ⟨hl, rfl⟩ := List.getElem?_eq_some_iff.1 hb
    refine is_i ?_ (sval_in _)
    simp only [Exec.evalExpr, tmpv hσ hn]
    show Mem.load _ _ _ (Ptrofs.unsigned (ofs n)) = _
    rw [unsigned_ofs (by have := F.sl; omega)]; exact (by simpa using hx.str.char_at hl)
  | case11 i t s j t' k hi h =>
    obtain ⟨rfl, hj, h⟩ := h; obtain ⟨o, ho⟩ := Option.isSome_iff_exists.1 h
    obtain ⟨hF, hlt⟩ := F.fld _ _ _ hj ho
    have h1 : Exec.evalExpr ge e le m (.Ederef (.Etempvar i t) (.Tstruct (E.sk k) ⟨false, none⟩)) = some (.Vptr (E.at_ k).1 (ofs (E.at_ k).2)) := by simp only [Exec.evalExpr, tmpv hσ hi]; rfl
    rw [Exec.evalExpr, h1]
    show Is E _ (match Exec.lvalOfField ge (.Tstruct (E.sk k) na) j _ with | some (loc, ofs, bf) => _ | none => _)
    rw [hF, ofs_add]
    exact rd_ok (hx.one k j o ho) (by have := F.at_ k; omega)
  | case14 i t n h =>
    refine .inr ⟨?_, h.2⟩
    rw [h.1]; exact (by rw [Exec.evalExpr, F.sid h.2]; rfl : Exec.evalExpr ge e le m (.Evar E.sid (.Tarray t n na)) = some (.Vptr E.sb (ofs 0)))
  | case16 i k h hk => exact whole F hx (named0 F h rfl) hk
  | case19 i k h hk => exact whole F hx (named0 F h rfl) hk
  | case22 i t k h | case24 i t k h | case26 i t k h => exact .inr ⟨namedA F h rfl, F.at_ k⟩
  | _ => exact .u

/-! ## Straight code -/

/-- The functions that straight code may call: their types, and what a call comes to (what it asks, its answer, and what is then known of memory). `wr`: what may be written, and as what. -/
structure Fns where
  ty : ident → Option (List type × type)
  call : ident → List V → Xs → Prop × V × Xs
  wr : Key → type → Prop

def lv (E : Env) (σ : Tm) : expr → Option (Key × type)
  | .Ederef (.Etempvar i _) t => match σ i with | .r k => some ((k, k0), t) | _ => none
  | .Efield (.Ederef (.Etempvar i _) (.Tstruct s ⟨false, none⟩)) j t => match σ i with | .r k => if s = E.sk k ∧ j ≠ k0 then some ((k, j), t) else none | _ => none
  | .Evar i (.Tint .I32 .Signed ⟨false, none⟩) => match E.var i with | some (k, 0) => some ((k, k0), tint) | _ => none
  | .Evar i (.Tlong .Unsigned ⟨false, none⟩) => match E.var i with | some (k, 1) => some ((k, k0), tulong) | _ => none
  | _ => none

def args (E : Env) (σ : Tm) (x : Xs) : List expr → List type → List V
  | a :: as, t :: ts => cst (typeof a) t (ev E σ x a) :: args E σ x as ts
  | _, _ => []

def V.known : V → Prop | .u => False | _ => True

/-- The variables that straight code sets. -/
def sets : statement → List ident
  | .Sset i _ => [i]
  | .Ssequence a b => sets a ++ sets b
  | .Sifthenelse _ a b => sets a ++ sets b
  | .Scall (some i) _ _ => [i]
  | _ => []
/-- The variables after an `if`: those it sets in either branch come from the branch taken. -/
def both (σ : Tm) (p : Bool) (σ₁ σ₂ : Tm) : List ident → Tm
  | [] => σ
  | i :: l => put (both σ p σ₁ σ₂ l) i (if p then σ₁ i else σ₂ i)

/-- What is known after an `if`. -/
def mrg {K : Type} (p : Bool) (σ τ : K → V) : K → V := fun i => if p then σ i else τ i

def run (C : Fns) (E : Env) : statement → Tm × Xs → Prop × Tm × Xs
  | .Sskip, s => (True, s)
  | .Sset i a, s => ((ev E s.1 s.2 a).known, put s.1 i (ev E s.1 s.2 a), s.2)
  | .Ssequence a b, s => ((run C E a s).1 ∧ (run C E b (run C E a s).2).1, (run C E b (run C E a s).2).2)
  | .Sifthenelse a b c, s => match tr (typeof a) (ev E s.1 s.2 a) with
    | some p => ((p = true → (run C E b s).1) ∧ (p = false → (run C E c s).1),
        both s.1 p (run C E b s).2.1 (run C E c s).2.1 (sets b ++ sets c), mrg p (run C E b s).2.2 (run C E c s).2.2)
    | none => (False, s)
  | .Scall o (.Evar f (.Tfunction ts t ⟨none, false, false⟩)) al, s =>
    (C.ty f = some (ts, t) ∧ al.length = ts.length ∧ (∀ v ∈ args E s.1 s.2 al ts, v.known) ∧ (C.call f (args E s.1 s.2 al ts) s.2).1,
      match o with | some i => put s.1 i (C.call f (args E s.1 s.2 al ts) s.2).2.1 | none => s.1, (C.call f (args E s.1 s.2 al ts) s.2).2.2)
  | .Sassign a b, s => match lv E s.1 a with
    | some (k, t) => (C.wr k t ∧ (E.fo k.1 k.2).isSome ∧ (rd t (cst (typeof b) t (ev E s.1 s.2 b))).known, s.1, put s.2 k (rd t (cst (typeof b) t (ev E s.1 s.2 b))))
    | none => (False, s)
  | _, s => (False, s)

variable {xi : ExternalCalls} {A : Sq.Out xi} {C : Fns} {I : Xs → mem → Prop} {f : function} {N B : temp_env → mem → Prop} {R : val → mem → Prop}

/-- What `run` rests on: `I` keeps what is known of memory, each function does what `C` says, what may be written can be. -/
structure Runs (A : Sq.Out xi) (ge : genv) (e : env) (C : Fns) (E : Env) (I : Xs → mem → Prop) : Prop where
  fits : Fits ge e E
  rx : ∀ {x m}, I x m → Rx E x m
  nov : ∀ f t, C.ty f = some t → PTree.get f e = none
  call : ∀ {f ts t vs x m}, C.ty f = some (ts, t) → (C.call f vs x).1 → (∀ v ∈ vs, v.ok E) → I x m → ∃ S, Calls xi ge f ts t S ∧ S.pre (vs.map (val' E)) m ∧
    ∀ tr v m', S.post (vs.map (val' E)) m tr v m' → A.acts tr = [] ∧ Is E (C.call f vs x).2.1 (some v) ∧ I (C.call f vs x).2.2 m'
  si : ∀ {k o x m n}, C.wr k tint → E.fo k.1 k.2 = some o → I x m → InInt n → ∃ m', Mem.store .Mint32 m (E.at_ k.1).1 (zOfInt ((E.at_ k.1).2 + o : Nat)) (.Vint (ir n)) = some m' ∧ I (put x k (.i n)) m'
  sl : ∀ {k o x m} {n : Nat}, C.wr k tulong → E.fo k.1 k.2 = some o → I x m → n < 2 ^ 64 → ∃ m', Mem.store .Mint64 m (E.at_ k.1).1 (zOfInt ((E.at_ k.1).2 + o : Nat)) (.Vlong (lr n)) = some m' ∧ I (put x k (.l n)) m'

theorem Rt.put {i : ident} {v : V} {w : val} (h : Rt E σ le) (hv : Is E v (some w)) : Rt E (Sp.put σ i v) (PTree.set i w le) := by
  intro j; unfold Sp.put
  split
  · subst_vars; rw [temps_gss]; exact hv
  · rw [temps_gso _ _ ‹_›]; exact h j

theorem Is.known {v : V} {w : Option val} (h : Is E v w) (hv : v.known) : w = some (val' E v) ∧ v.ok E := h.elim (fun h => by subst h; exact hv.elim) id

/-- `a` is true or not, as `p` says. -/
def bool_val' (ge : genv) (e : env) (le : temp_env) (m : mem) (a : expr) (p : Bool) : Prop := ∃ v, Exec.evalExpr ge e le m a = some v ∧ bool_val v (typeof a) m = some p

theorem tr_ok {a : expr} {v : V} {p : Bool} (h : Is E v (Exec.evalExpr ge e le m a)) (ht : tr (typeof a) v = some p) : bool_val' ge e le m a p := by
  generalize htt : typeof a = t at ht
  unfold tr at ht
  split at ht
  · obtain ⟨h1, h2⟩ := h.known trivial; cases ht
    exact ⟨_, h1, by rw [htt]; exact (congrArg (fun b => some (!b)) (ir_eq (b := 0) h2 ⟨by decide, by decide⟩)).trans (by simp)⟩
  · obtain ⟨h1, h2⟩ := h.known trivial; cases ht
    exact ⟨_, h1, by rw [htt]; exact (congrArg (fun b => some (!b)) (ir_eq (b := 0) h2 ⟨by decide, by decide⟩)).trans (by simp)⟩
  · obtain ⟨h1, h2⟩ := h.known trivial; cases ht
    exact ⟨_, h1, by rw [htt]; exact (congrArg (fun b => some (!b)) (lr_eq h2 (by decide : 0 < 2 ^ 64))).trans (by simp)⟩
  · cases ht

theorem go_ifb {t1 t2 : statement} {a : expr} {p : Bool} (hv : bool_val' ge e le m a p) (h1 : p = true → Go A ge f t1 N B R e le m) (h2 : p = false → Go A ge f t2 N B R e le m) :
    Go A ge f (.Sifthenelse a t1 t2) N B R e le m := by
  obtain ⟨v, hv, hb⟩ := hv
  refine wp_if hv hb ?_
  cases p with
  | true => exact h1 rfl
  | false => exact h2 rfl

theorem args_ok (F : Fits ge e E) (hx : Rx E x m) (hσ : Rt E σ le) {al : List expr} {ts : List type} (hl : al.length = ts.length) (h : ∀ v ∈ args E σ x al ts, v.known) :
    Exec.evalExprlist ge e le m al ts = some ((args E σ x al ts).map (val' E)) ∧ ∀ v ∈ args E σ x al ts, v.ok E := by
  induction al generalizing ts with
  | nil => cases ts with | nil => exact ⟨rfl, nofun⟩ | cons => cases hl
  | cons a al ih =>
    cases ts with
    | nil => cases hl
    | cons t ts =>
      have h1 := h _ (.head _)
      have h2 := ih (Nat.succ.inj hl) fun v hv => h v (.tail _ hv)
      rcases ev_ok F hx hσ a with ha | ⟨ha, ha'⟩
      · rw [ha] at h1; revert h1; unfold cst; split <;> first | exact False.elim | contradiction
      · have hc := (cst_ok (t := typeof a) (t' := t) F.sl hx.str ha').known h1
        exact ⟨by simp only [Exec.evalExprlist, ha, hc.1, h2.1]; rfl, List.forall_mem_cons.2 ⟨hc.2, h2.2⟩⟩

theorem far (F : Fits ge e E) (k : Nat) {o : Nat} (h : o < 2 ^ 32) : (E.at_ k).2 + o < 2 ^ 64 := by have := F.at_ k; omega

theorem lv_ok (F : Fits ge e E) (hσ : Rt E σ le) {a : expr} {k : Key} {t : type} {o : Nat} (h : lv E σ a = some (k, t)) (ho : E.fo k.1 k.2 = some o) :
    Exec.evalLvalue ge e le m a = some ((E.at_ k.1).1, ofs ((E.at_ k.1).2 + o), .Full) ∧ typeof a = t ∧ (E.at_ k.1).2 + o < 2 ^ 64 := by
  unfold lv at h
  split at h
  · split at h
    · rename_i hi; cases h; cases F.fo0 _ _ ho
      exact ⟨by simp only [Exec.evalLvalue, Exec.evalExpr, tmpv hσ hi]; rfl, rfl, far F _ (by decide)⟩
    · cases h
  · split at h
    · rename_i hi; split at h
      · rename_i hs; obtain ⟨rfl, hj⟩ := hs; cases h
        obtain ⟨hF, hlt⟩ := F.fld _ _ _ hj ho
        refine ⟨?_, rfl, far F _ hlt⟩
        exact Homeros.Reader.lval_fld hF rfl (by simp only [Exec.evalExpr, tmpv hσ hi]; rfl)
      · cases h
    · cases h
  · split at h
    · rename_i hi; cases h; cases F.fo0 _ _ ho
      exact ⟨by rw [Exec.evalLvalue]; exact named F hi, rfl, far F _ (by decide)⟩
    · cases h
  · split at h
    · rename_i hi; cases h; cases F.fo0 _ _ ho
      exact ⟨by rw [Exec.evalLvalue]; exact named F hi, rfl, far F _ (by decide)⟩
    · cases h
  · cases h

theorem go_asg {a1 a2 : expr} {loc : block} {o : ptrofs} {bf : bitfield} {v2 v : val} {m' : mem} (hl : Exec.evalLvalue ge e le m a1 = some (loc, o, bf)) (hr : Exec.evalExpr ge e le m a2 = some v2)
    (hc : sem_cast v2 (typeof a2) (typeof a1) m = some v) (ha : Exec.assignLoc ge.genv_cenv (typeof a1) m loc o v bf = some m') (h : N le m') : Go A ge f (.Sassign a1 a2) N B R e le m :=
  wp_assign hl hr hc ha ⟨A.nil, rfl, h⟩

theorem both_get {p : Bool} {σ₁ σ₂ : Tm} {l : List ident} {i : ident} : both σ p σ₁ σ₂ l i = if i ∈ l then if p then σ₁ i else σ₂ i else σ i := by
  induction l with
  | nil => rfl
  | cons j l ih =>
    simp only [both, put, ih, List.mem_cons]
    by_cases h : i = j
    · subst h; simp
    · simp [h]

theorem sets_ok {t : statement} {s : Tm × Xs} {i : ident} (h : i ∉ sets t) : (run C E t s).2.1 i = s.1 i := by
  fun_induction run C E t s with
  | case2 j a s => exact ite_eq_right (by simpa [sets] using h)
  | case3 a b s iha ihb => simp only [sets, List.mem_append, not_or] at h; rw [ihb h.2, iha h.1]
  | case4 a b c s p hc ihb ihc => simp only [sets, List.mem_append] at h; exact both_get.trans (ite_eq_right (by rwa [List.mem_append]))
  | case6 o f' ts t al s =>
    cases o with
    | none => rfl
    | some j => exact ite_eq_right (by simpa [sets] using h)
  | _ => rfl

theorem both_eq {b c : statement} {p : Bool} {s : Tm × Xs} : both s.1 p (run C E b s).2.1 (run C E c s).2.1 (sets b ++ sets c) = if p then (run C E b s).2.1 else (run C E c s).2.1 := by
  funext i; rw [both_get]
  split
  · cases p <;> rfl
  · rename_i h; simp only [List.mem_append, not_or] at h
    cases p
    · exact (sets_ok h.2).symm
    · exact (sets_ok h.1).symm

theorem run_ok (H : Runs A ge e C E I) {t : statement} {s : Tm × Xs} (hp : (run C E t s).1) (hσ : Rt E s.1 le) (hx : I s.2 m)
    (h : ∀ le m, Rt E (run C E t s).2.1 le → I (run C E t s).2.2 m → N le m) : Go A ge f t N B R e le m := by
  fun_induction run C E t s generalizing N le m with
  | case1 s => exact go_skip (h _ _ hσ hx)
  | case2 i a s =>
    have := (ev_ok H.fits (H.rx hx) hσ a).known hp
    exact go_set this.1 (h _ _ (hσ.put (.inr ⟨rfl, this.2⟩)) hx)
  | case3 a b s iha ihb => exact go_seq (iha hp.1 hσ hx fun le m h1 h2 => ihb hp.2 h1 h2 h)
  | case4 a b c s p hc ihb ihc =>
    simp only [both_eq] at h
    have hb : bool_val' ge e le m a p := tr_ok (ev_ok H.fits (H.rx hx) hσ a) hc
    refine go_ifb hb (fun hp' => ?_) fun hp' => ?_
    · subst hp'; exact ihb (hp.1 rfl) hσ hx h
    · subst hp'; exact ihc (hp.2 rfl) hσ hx h
  | case6 o f' ts t al s =>
    obtain ⟨h1, hn, h2, h3⟩ := hp
    obtain ⟨S, hS, hpre, hpost⟩ := H.call h1 h3 (args_ok H.fits (H.rx hx) hσ hn h2).2 hx
    refine go_call hS (H.nov _ _ h1) (args_ok H.fits (H.rx hx) hσ hn h2).1 hpre fun tr v m' hq => ?_
    obtain ⟨hq, hv, hI⟩ := hpost _ _ _ hq
    refine ⟨hq, h _ _ ?_ hI⟩
    cases o with
    | none => exact hσ
    | some i => exact hσ.put hv
  | case7 a b s k t hk =>
    obtain ⟨h1, h2, h3⟩ := hp; obtain ⟨o, ho⟩ := Option.isSome_iff_exists.1 h2
    obtain ⟨hl, rfl, hlt⟩ := lv_ok (m := m) H.fits hσ hk ho
    have hv := ev_ok H.fits (H.rx hx) hσ b
    have h : ∀ le m, Rt E s.1 le → I (put s.2 k (rd (typeof a) (cst (typeof b) (typeof a) (ev E s.1 s.2 b)))) m → N le m := h
    generalize ev E s.1 s.2 b = v at hv h3 h
    have hk' : v.known := by
      cases v <;> first | trivial | (revert h3; unfold cst; split <;> first | contradiction | (unfold rd; split <;> first | contradiction | exact id))
    have hc := cst_ok (t := typeof b) (t' := typeof a) H.fits.sl (H.rx hx).str (hv.known hk').2
    generalize cst (typeof b) (typeof a) v = w at hc h3 h
    generalize hta : typeof a = t at hc h3 h h1
    unfold rd at h3 h
    split at h3
    · obtain ⟨hc, hi⟩ := hc.known trivial
      obtain ⟨m', hs, hI⟩ := H.si h1 ho hx hi
      refine go_asg hl (hv.known hk').1 (by rw [hta]; exact hc) ?_ (h _ _ hσ hI)
      rw [hta]; show Mem.store _ _ _ (Ptrofs.unsigned (ofs _)) _ = _
      rw [unsigned_ofs hlt]; exact hs
    · obtain ⟨hc, hi⟩ := hc.known trivial
      obtain ⟨m', hs, hI⟩ := H.sl h1 ho hx hi
      refine go_asg hl (hv.known hk').1 (by rw [hta]; exact hc) ?_ (h _ _ hσ hI)
      rw [hta]; show Mem.store _ _ _ (Ptrofs.unsigned (ofs _)) _ = _
      rw [unsigned_ofs hlt]; exact hs
    · exact h3.elim
  | case5 | case8 | case9 => exact hp.elim

/-! ## Steps of a proof: straight code, then only what matters is kept -/

theorem Rt.keep {l : List (ident × V)} (h : Rt E σ le) (hl : ∀ p ∈ l, σ p.1 = p.2) : Rt E (lk l) le := by
  induction l with
  | nil => exact fun _ => .u
  | cons p l ih =>
    intro i; show Is E (if i = p.1 then p.2 else lk l i) _
    split
    · subst_vars; rw [← hl p (.head _)]; exact h _
    · exact ih (fun q hq => hl q (.tail _ hq)) i

/-- What is known at a point: of the variables, of memory. -/
structure K (E : Env) (I : Xs → mem → Prop) (l : List (ident × V)) (x : Xs) (le : temp_env) (m : mem) : Prop where
  t : Rt E (lk l) le
  i : I x m

/-- `t` takes `l` to (at least) `l'`, and memory from `x` to `x'`. -/
structure To (C : Fns) (E : Env) (t : statement) (l : List (ident × V)) (x : Xs) (l' : List (ident × V)) (x' : Xs) : Prop where
  ok : (run C E t (lk l, x)).1
  tm : ∀ p ∈ l', (run C E t (lk l, x)).2.1 p.1 = p.2
  xs : (run C E t (lk l, x)).2.2 = x'

variable {l l' : List (ident × V)} {x' : Xs} {t t1 t2 c : statement} {b : expr}

theorem go_to (H : Runs A ge e C E I) (k : K E I l x le m) (r : To C E t l x l' x') (h : ∀ le m, K E I l' x' le m → N le m) : Go A ge f t N B R e le m :=
  run_ok H r.ok k.t k.i fun le m h1 h2 => h le m ⟨h1.keep r.tm, r.xs ▸ h2⟩

/-- `c; if (b) t1 else t2`. -/
theorem go_cnd (H : Runs A ge e C E I) (k : K E I l x le m) (r : To C E c l x l' x') {p : Bool} (hp : tr (typeof b) (ev E (lk l') x' b) = some p)
    (h1 : p = true → ∀ le m, K E I l' x' le m → Go A ge f t1 N B R e le m) (h2 : p = false → ∀ le m, K E I l' x' le m → Go A ge f t2 N B R e le m) :
    Go A ge f (.Ssequence c (.Sifthenelse b t1 t2)) N B R e le m :=
  go_seq <| go_to H k r fun le m k => go_ifb (tr_ok (ev_ok H.fits (H.rx k.i) k.t b) hp) (fun hp => h1 hp le m k) fun hp => h2 hp le m k

/-- `return a;` of a function without variables in memory. -/
theorem go_rv (H : Runs A ge empty_env C E I) (k : K E I l x le m) {a : expr} {v : V} (hv : cst (typeof a) f.fn_return (ev E (lk l) x a) = v) (hk : v.known) (h : R (val' E v) m) :
    Go A ge f (.Sreturn (some a)) N B R empty_env le m := by
  have ha := ev_ok H.fits (H.rx k.i) k.t a
  have hk' : (ev E (lk l) x a).known := by
    revert hk; rw [← hv]; generalize ev E (lk l) x a = w; cases w <;> first | exact fun _ => trivial | (unfold cst; split <;> first | contradiction | exact id)
  have hc := cst_ok (t := typeof a) (t' := f.fn_return) H.fits.sl (H.rx k.i).str (ha.known hk').2
  rw [hv] at hc
  exact go_ret (ha.known hk').1 (hc.known hk).1 (free_empty m) h

/-- A loop that looks at the bytes of the text in turn, and ends at the first from `i` on where `P` does not hold, or at `z`. `M j`: `j` has been looked at. -/
theorem go_scan' (H : Runs A ge e C E I) {P : Int → Bool} {s : List UInt8} {z i : Nat} (hi : i ≤ z) {L M : Nat → List (ident × V)} (k : K E I (L i) x le m)
    (hc : ∀ j, i ≤ j → j ≤ z → To C E c (L j) x (M j) x ∧ tr (typeof b) (ev E (lk (M j)) x b) = some (decide (j < z) && P (ch s j)))
    {O : Nat → List (ident × V)} (ht1 : ∀ j, i ≤ j → j < z → ∀ le m (N B : temp_env → mem → Prop) (R : val → mem → Prop), K E I (M j) x le m → (∀ le m, K E I (O j) x le m → N le m) → Go A ge f t1 N B R e le m)
    (ht2 : ∀ j, i ≤ j → j < z → ∀ le m (N B : temp_env → mem → Prop) (R : val → mem → Prop), K E I (O j) x le m → (∀ le m, K E I (L (j + 1)) x le m → N le m) → Go A ge f t2 N B R e le m) (h : ∀ le m, K E I (M (Homeros.Split.upto P s z i)) x le m → N le m) :
    Go A ge f (.Sloop (.Ssequence (.Ssequence c (.Sifthenelse b .Sskip .Sbreak)) t1) t2) N B R e le m := by
  refine go_loop (I := fun n le m => ∃ j, n = z - j ∧ i ≤ j ∧ j ≤ z ∧ Homeros.Split.upto P s z j = Homeros.Split.upto P s z i ∧ K E I (L j) x le m)
    (J := fun n le m => ∃ j, n = z - j ∧ i ≤ j ∧ j < z ∧ Homeros.Split.upto P s z (j + 1) = Homeros.Split.upto P s z i ∧ K E I (O j) x le m) ?_ ?_ ⟨i, rfl, Nat.le_refl _, hi, rfl, k⟩
  · rintro n le m ⟨j, rfl, h1, h2, hu, k⟩
    obtain ⟨r, hp⟩ := hc j h1 h2
    refine go_seq (go_cnd H k r hp (fun hp le m k => go_skip ?_) fun hp le m k => go_break (h _ _ ?_))
    · simp only [Bool.and_eq_true, decide_eq_true_eq] at hp
      exact ht1 j h1 hp.1 _ _ _ _ _ k fun le m k => ⟨j, rfl, h1, hp.1, by rw [← hu, Homeros.Split.upto.eq_def P s z j, ite_eq_left hp.1, ite_eq_left hp.2], k⟩
    · have : Homeros.Split.upto P s z j = j := by
        rw [Homeros.Split.upto]; by_cases hj : j < z
        · rw [ite_eq_left hj, ite_eq_right (by simpa [hj] using hp)]
        · rw [ite_eq_right hj]
      rw [← hu, this]; exact k
  · rintro n le m ⟨j, rfl, h1, h2, hu, k⟩
    exact ht2 j h1 h2 _ _ _ _ _ k fun le m k => ⟨z - (j + 1), by omega, j + 1, rfl, by omega, h2, hu, k⟩

/-- `for (; b; t) ;` -/
theorem go_scan (H : Runs A ge e C E I) {P : Int → Bool} {s : List UInt8} {z i : Nat} (hi : i ≤ z) {L M : Nat → List (ident × V)} (k : K E I (L i) x le m)
    (hc : ∀ j, i ≤ j → j ≤ z → To C E c (L j) x (M j) x ∧ tr (typeof b) (ev E (lk (M j)) x b) = some (decide (j < z) && P (ch s j)))
    (ht : ∀ j, i ≤ j → j < z → To C E t (M j) x (L (j + 1)) x) (h : ∀ le m, K E I (M (Homeros.Split.upto P s z i)) x le m → N le m) :
    Go A ge f (.Sloop (.Ssequence (.Ssequence c (.Sifthenelse b .Sskip .Sbreak)) .Sskip) t) N B R e le m :=
  go_scan' H hi k hc (fun _ _ _ _ _ _ _ _ k h => go_skip (h _ _ k)) (fun j h1 h2 _ _ _ _ _ k h => go_to H k (ht j h1 h2) h) h
/-- `while (b) t;` -/
theorem go_scanw (H : Runs A ge e C E I) {P : Int → Bool} {s : List UInt8} {z i : Nat} (hi : i ≤ z) {L M : Nat → List (ident × V)} (k : K E I (L i) x le m)
    (hc : ∀ j, i ≤ j → j ≤ z → To C E c (L j) x (M j) x ∧ tr (typeof b) (ev E (lk (M j)) x b) = some (decide (j < z) && P (ch s j)))
    (ht : ∀ j, i ≤ j → j < z → To C E t (M j) x (L (j + 1)) x) (h : ∀ le m, K E I (M (Homeros.Split.upto P s z i)) x le m → N le m) :
    Go A ge f (.Sloop (.Ssequence (.Ssequence c (.Sifthenelse b .Sskip .Sbreak)) t) .Sskip) N B R e le m :=
  go_scan' H hi k hc (fun j h1 h2 _ _ _ _ _ k h => go_to H k (ht j h1 h2) h) (fun _ _ _ _ _ _ _ _ k h => go_skip (h _ _ k)) h

end Homeros.Reader.Sp
