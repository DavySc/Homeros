import Lean.Data.Lsp.Utf16

/-!
# What src/lsp/u16.c computes

A language server counts columns in UTF-16 units, Homeros in bytes.  This is
the whole specification of the two functions between them, written over a list
of bytes and without a word of C.  The theorems at the end tie it to Lean's own
`String`: on any real text it is UTF-16 as Lean's library defines it.
-/

namespace Homeros.U16

/-- A byte that continues a character. -/
def isCont (b : UInt8) : Bool := 0x80 ≤ b && b < 0xC0

/-- The first `k` bytes are there and all continue a character. -/
def conts (k : Nat) (s : List UInt8) : Bool := k ≤ s.length && (s.take k).all isCont

/-- Bytes in the character that starts with `a`, when `r` follows it.  A byte
that starts no whole character is a character of its own (it is shown as
U+FFFD). -/
def len (a : UInt8) (r : List UInt8) : Nat :=
  if 0xF0 ≤ a && a < 0xF8 && conts 3 r then 4
  else if 0xE0 ≤ a && a < 0xF0 && conts 2 r then 3
  else if 0xC0 ≤ a && a < 0xE0 && conts 1 r then 2
  else 1

/-- UTF-16 units of a character of `k` bytes. -/
def width (k : Nat) : Nat := if k = 4 then 2 else 1

/-- `lsp_u16`: the UTF-16 units in `s`. -/
def units : List UInt8 → Nat
  | [] => 0
  | a :: r => width (len a r) + units (r.drop (len a r - 1))
termination_by s => s.length
decreasing_by simp; omega

/-- `lsp_u16_byte`: the byte where unit `c` of `s` starts; a unit inside a
character gives that character's start, one past the end gives the end. -/
def byteOf : List UInt8 → Nat → Nat
  | [], _ => 0
  | a :: r, c =>
    if c < width (len a r) then 0
    else len a r + byteOf (r.drop (len a r - 1)) (c - width (len a r))
termination_by s => s.length
decreasing_by simp; omega

/-! ## The specification is UTF-16 -/

private theorem val_lt (c : Char) : c.val.toNat < 0x110000 := by
  have := c.isValidChar_val; simp only [UInt32.IsValidChar, Nat.IsValidChar] at this; omega

private theorem byte (n : Nat) (h : n < 256) : (UInt8.ofNat n).toNat = n := by
  simp [UInt8.toNat_ofNat']; omega

private def C (b : UInt8) : Prop := 0x80 ≤ b.toNat ∧ b.toNat < 0xC0

private theorem isCont_iff (b : UInt8) : isCont b = true ↔ C b := by
  simp [isCont, C, UInt8.le_iff_toNat_le, UInt8.lt_iff_toNat_lt]

private theorem len1 {a : UInt8} (r : List UInt8) (h : a.toNat < 0xC0) : len a r = 1 := by
  simp only [len, UInt8.le_iff_toNat_le, UInt8.lt_iff_toNat_lt]
  simp [show ¬ 240 ≤ a.toNat by omega, show ¬ 224 ≤ a.toNat by omega, show ¬ 192 ≤ a.toNat by omega]

private theorem len2 {a b : UInt8} (r : List UInt8) (h : 0xC0 ≤ a.toNat ∧ a.toNat < 0xE0) (hb : C b) :
    len a (b :: r) = 2 := by
  simp only [len, UInt8.le_iff_toNat_le, UInt8.lt_iff_toNat_lt]
  simp [show ¬ 240 ≤ a.toNat by omega, show ¬ 224 ≤ a.toNat by omega, h, conts, isCont_iff, hb]

private theorem len3 {a b c : UInt8} (r : List UInt8) (h : 0xE0 ≤ a.toNat ∧ a.toNat < 0xF0)
    (hb : C b) (hc : C c) : len a (b :: c :: r) = 3 := by
  simp only [len, UInt8.le_iff_toNat_le, UInt8.lt_iff_toNat_lt]
  simp [show ¬ 240 ≤ a.toNat by omega, h, conts, isCont_iff, hb, hc]

private theorem len4 {a b c d : UInt8} (r : List UInt8) (h : 0xF0 ≤ a.toNat ∧ a.toNat < 0xF8)
    (hb : C b) (hc : C c) (hd : C d) : len a (b :: c :: d :: r) = 4 := by
  simp only [len, UInt8.le_iff_toNat_le, UInt8.lt_iff_toNat_lt]
  simp [h, conts, isCont_iff, hb, hc, hd]

theorem len_pos (a : UInt8) (r : List UInt8) : 1 ≤ len a r := by
  unfold len; repeat' split
  all_goals omega

theorem len_le (a : UInt8) (r : List UInt8) : len a r ≤ r.length + 1 := by
  unfold len; repeat' split
  all_goals simp_all [conts]
  all_goals omega

/-- One encoded character is one step, of the width Lean's own language server
gives it. -/
theorem step_char (c : Char) :
    ∃ a t, String.utf8EncodeChar c = a :: t ∧
      ∀ r, len a (t ++ r) = t.length + 1 ∧ width (len a (t ++ r)) = (Lean.Char.utf16Size c).toNat := by
  have hv := val_lt c
  have h16 : (Lean.Char.utf16Size c).toNat = if c.val.toNat ≤ 0xFFFF then 1 else 2 := by
    simp only [Lean.Char.utf16Size, UInt32.le_iff_toNat_le]
    split <;> simp_all
  unfold String.utf8EncodeChar
  rw [h16]
  generalize c.val.toNat = v at *
  have b (n : Nat) (h : n < 64) : C (UInt8.ofNat (n + 128)) := by
    unfold C; rw [byte _ (by omega)]; omega
  simp only
  split
  · refine ⟨_, _, rfl, fun r => ?_⟩
    rw [len1 _ (by rw [byte _ (by omega)]; omega)]
    simp [width]; omega
  · split
    · refine ⟨_, _, rfl, fun r => ?_⟩
      simp only [List.cons_append, List.nil_append]
      rw [len2 _ (by rw [byte _ (by omega)]; omega) (b _ (by omega))]
      simp [width]; omega
    · split
      · refine ⟨_, _, rfl, fun r => ?_⟩
        simp only [List.cons_append, List.nil_append]
        rw [len3 _ (by rw [byte _ (by omega)]; omega) (b _ (by omega)) (b _ (by omega))]
        simp [width]
      · refine ⟨_, _, rfl, fun r => ?_⟩
        simp only [List.cons_append, List.nil_append]
        rw [len4 _ (by rw [byte _ (by omega)]; omega) (b _ (by omega)) (b _ (by omega)) (b _ (by omega))]
        simp [width]

/-- One step of `units` over a whole character. -/
theorem units_char (c : Char) (r : List UInt8) :
    units (String.utf8EncodeChar c ++ r) = (Lean.Char.utf16Size c).toNat + units r := by
  obtain ⟨a, t, h, h2⟩ := step_char c
  obtain ⟨hl, hw⟩ := h2 r
  rw [h, List.cons_append, units, hw, hl]
  simp

/-- On the bytes of a string, `units` is the UTF-16 length that Lean's own
language server computes. -/
theorem units_string (s : String) : units s.toByteArray.data.toList = Lean.String.utf16Length s := by
  obtain ⟨l, rfl⟩ : ∃ l, s = String.ofList l := ⟨s.toList, by simp⟩
  have : Lean.String.utf16Length (String.ofList l) = l.foldr (fun c n => (Lean.Char.utf16Size c).toNat + n) 0 := by
    simp [Lean.String.utf16Length, String.foldr_eq_foldr_toList]; rfl
  rw [this, String.toByteArray_ofList]
  simp only [List.utf8Encode]
  induction l with
  | nil => simp [units]
  | cons c l ih => rw [List.flatMap_cons, units_char, ih (by simp [Lean.String.utf16Length, String.foldr_eq_foldr_toList]; rfl)]; rfl

/-- And `byteOf` is its inverse at every character: past the units of `p` it
gives the byte where the rest starts. -/
theorem byteOf_append (p : List Char) (c : Char) (r : List UInt8) (k : Nat)
    (hk : k < (Lean.Char.utf16Size c).toNat) :
    byteOf (p.flatMap String.utf8EncodeChar ++ (String.utf8EncodeChar c ++ r))
      (units (p.flatMap String.utf8EncodeChar) + k) = (p.flatMap String.utf8EncodeChar).length := by
  induction p with
  | nil =>
    obtain ⟨a, t, h, h2⟩ := step_char c
    obtain ⟨hl, hw⟩ := h2 r
    simp [units, h, byteOf, hw, hk]
  | cons d p ih =>
    obtain ⟨a, t, h, h2⟩ := step_char d
    obtain ⟨hl, hw⟩ := h2 (p.flatMap String.utf8EncodeChar ++ (String.utf8EncodeChar c ++ r))
    rw [List.flatMap_cons, units_char, List.append_assoc, h, List.cons_append, byteOf, hw, hl]
    rw [ite_eq_right (by omega), show ∀ x y : Nat, x + y + k - x = y + k from by omega]
    simp only [Nat.add_sub_cancel, List.drop_left, List.length_append, List.length_cons]
    rw [ih]

/-- Past the end, and at it, `byteOf` gives the end. -/
theorem byteOf_end : ∀ (s : List UInt8) (c : Nat), units s ≤ c → byteOf s c = s.length := by
  intro s c
  induction s, c using byteOf.induct with
  | case1 c => simp [byteOf]
  | case2 a r c h => intro hu; rw [units] at hu; omega
  | case3 a r c h ih =>
    intro hu; rw [units] at hu; rw [byteOf, ite_eq_right h, ih (by omega)]
    have := len_le a r; have := len_pos a r
    simp; omega

end Homeros.U16
