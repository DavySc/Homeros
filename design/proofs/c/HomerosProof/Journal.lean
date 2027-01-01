/-!
# What a crash journal gives back (src/file/journal.c)

`replay` is the C's `replay`, over a list of bytes: it reads records from the
front, stops at the first that is not whole, and says where the whole ones
end.  `replay_torn`: a file holding whole records and then a piece of one more,
however long the piece, gives exactly the text those records make, and the
length to cut the piece at.  So a kill between any two bytes of a write
loses at most the record being written.

The sums are functions the theorem says nothing about: a piece is known by its
length, not by its sum.  The sum is for a power loss, where a page inside
the file can be missing; that needs an assumption about the sum and is not here.
-/

namespace Homeros.Journal

abbrev Bytes := List UInt8

/-- A number as `k` bytes, the low one first (x86-64). -/
def le : Nat → Nat → Bytes
  | 0, _ => []
  | k + 1, n => UInt8.ofNat n :: le k (n / 256)

def num : Bytes → Nat
  | [] => 0
  | a :: r => a.toNat + 256 * num r

@[simp] theorem le_length (k n : Nat) : (le k n).length = k := by
  induction k generalizing n with
  | zero => rfl
  | succ k ih => simp [le, ih]

theorem num_le (k n : Nat) (h : n < 256 ^ k) : num (le k n) = n := by
  induction k generalizing n with
  | zero => simp [le, num]; simp at h; omega
  | succ k ih =>
    have : n / 256 < 256 ^ k := by rw [Nat.div_lt_iff_lt_mul (by decide)]; rw [Nat.pow_succ] at h; exact h
    simp only [le, num, ih _ this, UInt8.toNat_ofNat']
    omega

/-- "homeros" and the format's number. -/
def name : Bytes := [104, 111, 109, 101, 114, 111, 115]
def magic : Bytes := name ++ [2]

/-- What the journal gives back: the file it is of, its text, the undo state
and the file's identity (dev, ino, size, time: 40 bytes) at the base. -/
structure Got where
  file : Bytes
  text : Bytes
  state : Nat
  id : Bytes
deriving DecidableEq

inductive Rec
  | base (g : Got)
  | edit (pos ndel : Nat) (ins : Bytes) (state : Nat)

/-- `text_delete`, then `text_insert`. -/
def splice (t : Bytes) (pos ndel : Nat) (ins : Bytes) : Bytes := t.take pos ++ ins ++ t.drop (pos + ndel)

variable (sumBase : Bytes → Bytes → Nat) (sumEdit : Bytes → Nat)

def head (g : Got) : Bytes :=
  magic ++ (le 8 g.file.length ++ (g.file ++ (g.id ++ (le 4 g.state ++ le 8 g.text.length))))
def body (pos ndel : Nat) (ins : Bytes) (st : Nat) : Bytes :=
  le 8 pos ++ (le 8 ndel ++ (le 8 ins.length ++ (le 4 st ++ ins)))

/-- `journal_base`, `journal_edit`: the bytes of a record. -/
def Rec.enc : Rec → Bytes
  | .base g => head g ++ (g.text ++ le 4 (sumBase (head g) g.text))
  | .edit p d i s => body p d i s ++ le 4 (sumEdit (body p d i s))

/-- `take`. -/
def take (k : Nat) (r : Bytes) : Option (Bytes × Bytes) := if r.length < k then none else some (r.take k, r.drop k)

inductive Step
  | stop
  | refused                       -- another file's journal, or a newer build's
  | ok (g : Got) (rest : Bytes)

/-- `replay_base`; `file` empty: whichever the base names, if it can be a file's name.  A newer format's number is a
signed char's in the C, so 3 to 127.  An older build's base has number 1 and another sum, which `sumBase` tells by the
head it is given. -/
def readBase (file : Bytes) (r₀ : Bytes) : Step :=
  match take 8 r₀ with
  | none => .stop
  | some (m, r) => match take 8 r with
    | none => .stop
    | some (pl, r) =>
      if m.take 7 = name ∧ 2 < num (m.drop 7) ∧ num (m.drop 7) < 128 then .refused
      else if m ≠ magic ∧ m ≠ name ++ [1] then .stop else match take (num pl) r with
      | none => .stop
      | some (p, r) => match take 40 r with
        | none => .stop
        | some (id, r) => match take 4 r with
          | none => .stop
          | some (st, r) => match take 8 r with
            | none => .stop
            | some (n, r) => match take (num n) r with
              | none => .stop
              | some (t, r) => match take 4 r with
                | none => .stop
                | some (s, r) =>
                  if num s ≠ sumBase (m ++ (pl ++ (p ++ (id ++ (st ++ n))))) t then .stop
                  else if p ≠ file ∧ ¬(file = [] ∧ p.length < 4096 ∧ 0 ∉ p) then .refused
                  else .ok ⟨p, t, num st, id⟩ r

def readEdit (g : Got) (r₀ : Bytes) : Step :=
  match take 8 r₀ with
  | none => .stop
  | some (p, r) => match take 8 r with
    | none => .stop
    | some (d, r) => match take 8 r with
      | none => .stop
      | some (n, r) => match take 4 r with
        | none => .stop
        | some (st, r) => match take (num n) r with
          | none => .stop
          | some (i, r) => match take 4 r with
            | none => .stop
            | some (s, r) =>
              if num s ≠ sumEdit (p ++ (d ++ (n ++ (st ++ i)))) then .stop
              else if num p > g.text.length ∨ num d > g.text.length - num p then .stop
              else .ok { g with text := splice g.text (num p) (num d) i, state := num st } r

/-- One turn of `replay`'s loop. -/
def read (file : Bytes) (g : Option Got) (r : Bytes) : Step :=
  match g with
  | none => readBase sumBase file r
  | some g => if 8 ≤ r.length ∧ r.take 7 = name then readBase sumBase g.file r else readEdit sumEdit g r

/-- `replay`: what is there, and the bytes not used; `none` when refused.
The first argument only bounds the turns. -/
def replay : Nat → Bytes → Option Got → Bytes → Option (Option Got × Bytes)
  | 0, _, g, r => some (g, r)
  | n + 1, file, g, r => match read sumBase sumEdit file g r with
    | .stop => some (g, r)
    | .refused => none
    | .ok g' r' => replay n file (some g') r'

/-! ## The theorem -/

/-- What a record makes of what was there. -/
def Rec.apply : Option Got → Rec → Option Got
  | _, .base g => some g
  | none, .edit .. => none
  | some g, .edit p d i s => some { g with text := splice g.text p d i, state := s }

structure Fits (file : Bytes) (g : Got) : Prop where
  same : g.file = file
  named : file ≠ []
  short : file.length < 4096
  str : 0 ∉ file
  id : g.id.length = 40
  state : g.state < 2 ^ 32
  text : g.text.length < 2 ^ 54

/-- A record the C can write: its numbers fit, a base is of this file, an edit
lies in the text.  A text has fewer than 2^54 bytes, so that no edit's place
looks like "homeros". -/
def Rec.Good (file : Bytes) : Option Got → Rec → Prop
  | _, .base g => Fits file g
  | none, .edit .. => False
  | some g, .edit p d i s => p + d ≤ g.text.length ∧ g.text.length < 2 ^ 54 ∧ i.length < 2 ^ 54 ∧ s < 2 ^ 32 ∧ g.file = file

theorem Rec.Good.base {o : Option Got} {file : Bytes} {g : Got} (h : (Rec.base g).Good file o) : Fits file g := by
  cases o <;> exact h

def AllGood (file : Bytes) : Option Got → List Rec → Prop
  | _, [] => True
  | g, r :: rs => r.Good file g ∧ AllGood file (r.apply g) rs

def bytes (rs : List Rec) : Bytes := (rs.map (Rec.enc sumBase sumEdit)).flatten

variable {sumBase sumEdit}

theorem take_append (a b : Bytes) (k : Nat) (h : a.length = k) : take k (a ++ b) = some (a, b) := by
  subst h; simp [take]

/-- `take` from a piece of `a ++ b` gives nothing, or `a` with a piece of `b` left. -/
theorem take_piece {p a b : Bytes} (k : Nat) (h : a.length = k) (hp : p <+: a ++ b) :
    take k p = none ∨ ∃ q, take k p = some (a, q) ∧ q <+: b ∧ p.length = k + q.length := by
  unfold take
  split
  · exact .inl rfl
  · right
    obtain ⟨t, ht⟩ := hp
    have hl : a.length ≤ p.length := by omega
    have e : p.take k = a := by
      have := congrArg (List.take k) ht
      rw [List.take_append_of_le_length (by omega)] at this
      rw [this, ← h, List.take_left]
    refine ⟨p.drop k, by rw [e], ⟨t, ?_⟩, by simp; omega⟩
    have := congrArg (List.drop k) ht
    rw [List.drop_append_of_le_length (by omega)] at this
    rw [this, ← h, List.drop_left]

theorem num8 {n : Nat} (h : n < 2 ^ 64) : num (le 8 n) = n := num_le 8 n (by simpa using h)
theorem num4 {n : Nat} (h : n < 2 ^ 32) : num (le 4 n) = n := num_le 4 n (by simpa using h)

theorem readBase_ok (hB : ∀ a b, sumBase a b < 2 ^ 32) (g : Got) (file rest : Bytes) (hg : Fits file g) (hf : f = [] ∨ f = file) :
    readBase sumBase f ((Rec.base g).enc sumBase sumEdit ++ rest) = .ok g rest := by
  obtain ⟨rfl, hne, hl, h0, hid, hs, ht⟩ := hg
  have hm : ¬(magic.take 7 = name ∧ 2 < num (magic.drop 7) ∧ num (magic.drop 7) < 128) := by decide
  simp only [Rec.enc, head, List.append_assoc, readBase]
  rw [take_append magic _ 8 rfl]; dsimp only
  rw [take_append _ _ 8 (le_length ..)]; dsimp only
  rw [ite_eq_right hm, ite_eq_right (by simp), num8 (by omega), take_append _ _ _ rfl]; dsimp only
  rw [take_append _ _ 40 hid]; dsimp only
  rw [take_append _ _ 4 (le_length ..)]; dsimp only
  rw [take_append _ _ 8 (le_length ..)]; dsimp only
  rw [num8 (by omega), take_append _ _ _ rfl]; dsimp only
  rw [take_append _ _ 4 (le_length ..)]; dsimp only
  rw [num4 (hB _ _), num4 hs, ite_eq_right (by simp)]
  rw [ite_eq_right]
  rcases hf with rfl | rfl <;> simp [hl, h0]

theorem readEdit_ok (hE : ∀ a, sumEdit a < 2 ^ 32) (g : Got) (rest : Bytes) (hg : Rec.Good file (some g) (.edit p d i s)) :
    readEdit sumEdit g ((Rec.edit p d i s).enc sumBase sumEdit ++ rest)
      = .ok { g with text := splice g.text p d i, state := s } rest := by
  obtain ⟨h1, h2, h3, h4, -⟩ := hg
  simp only [Rec.enc, body, List.append_assoc, readEdit]
  rw [take_append _ _ 8 (le_length ..)]; dsimp only
  rw [take_append _ _ 8 (le_length ..)]; dsimp only
  rw [take_append _ _ 8 (le_length ..)]; dsimp only
  rw [take_append _ _ 4 (le_length ..)]; dsimp only
  rw [num8 (n := i.length) (by omega), take_append _ _ _ rfl]; dsimp only
  rw [take_append _ _ 4 (le_length ..)]; dsimp only
  rw [num4 (hE _), num4 h4, num8 (n := p) (by omega), num8 (n := d) (by omega), ite_eq_right (by simp), ite_eq_right (by omega)]

/-- No place in a text of fewer than 2^54 bytes starts with "homeros". -/
theorem not_name {n : Nat} (h : n < 2 ^ 54) (r : Bytes) : (le 8 n ++ r).take 7 ≠ name := by
  intro e
  have e7 : (le 8 n).take 7 = name := by rwa [List.take_append_of_le_length (by simp)] at e
  have : (le 8 n).take 7 = le 7 n := by simp [le]
  rw [this] at e7
  have := congrArg num e7
  rw [num_le 7 n (by omega)] at this
  have : num name = 32492159440351080 := by decide
  omega

theorem name_base (g : Got) (r : Bytes) : ((Rec.base g).enc sumBase sumEdit ++ r).take 7 = name := by
  simp [Rec.enc, head, magic, name]

theorem base_len (b : Got) (r : Bytes) : 8 ≤ ((Rec.base b).enc sumBase sumEdit ++ r).length := by
  simp only [Rec.enc, head, List.length_append, le_length, show magic.length = 8 from rfl]; omega

theorem read_magic (g : Got) {r : Bytes} (h8 : 8 ≤ r.length) (h : r.take 7 = name) :
    read sumBase sumEdit f (some g) r = readBase sumBase g.file r := by
  simp only [read, h8, h, and_self, ite_true]

theorem read_ok (hB : ∀ a b, sumBase a b < 2 ^ 32) (hE : ∀ a, sumEdit a < 2 ^ 32) (r : Rec) (rest : Bytes)
    (hg : r.Good file g) (hf : f = [] ∨ f = file) (hgf : ∀ x, g = some x → x.file = file) :
    ∃ g', r.apply g = some g' ∧ g'.file = file ∧
      read sumBase sumEdit f g (r.enc sumBase sumEdit ++ rest) = .ok g' rest := by
  cases r with
  | base b =>
    refine ⟨b, by cases g <;> rfl, hg.base.same, ?_⟩
    cases g with
    | none => simp only [read]; exact readBase_ok hB b file rest hg.base hf
    | some g =>
      rw [read_magic g (base_len b rest) (name_base ..)]
      exact readBase_ok hB b file rest hg.base (.inr (hgf g rfl))
  | edit p d i s => cases g with
    | none => exact hg.elim
    | some g =>
      refine ⟨_, rfl, hgf g rfl, ?_⟩
      simp only [read]
      rw [ite_eq_right, readEdit_ok hE g rest hg]
      rintro ⟨-, h⟩
      simp only [Rec.enc, body, List.append_assoc] at h
      exact not_name (by have := hg.1; have := hg.2.1; omega) _ h

theorem readBase_piece (b : Got) (p : Bytes) (hl64 : b.file.length < 2 ^ 64) (hid : b.id.length = 40)
    (ht : b.text.length < 2 ^ 54) (hp : p <+: (Rec.base b).enc sumBase sumEdit)
    (hl : p.length < ((Rec.base b).enc sumBase sumEdit).length) : readBase sumBase f p = .stop := by
  have hm : ¬(magic.take 7 = name ∧ 2 < num (magic.drop 7) ∧ num (magic.drop 7) < 128) := by decide
  simp only [Rec.enc, head, List.append_assoc, List.length_append, le_length] at hp hl
  unfold readBase
  rcases take_piece 8 rfl hp with h | ⟨q, h, hp, l1⟩ <;> rw [h]
  dsimp only
  rcases take_piece 8 (le_length ..) hp with h | ⟨q, h, hp, l2⟩ <;> rw [h]
  dsimp only
  rw [ite_eq_right hm, ite_eq_right (by simp), num8 hl64]
  rcases take_piece _ rfl hp with h | ⟨q, h, hp, l3⟩ <;> rw [h]
  dsimp only
  rcases take_piece 40 hid hp with h | ⟨q, h, hp, l4⟩ <;> rw [h]
  dsimp only
  rcases take_piece 4 (le_length ..) hp with h | ⟨q, h, hp, l5⟩ <;> rw [h]
  dsimp only
  rcases take_piece 8 (le_length ..) hp with h | ⟨q, h, hp, l6⟩ <;> rw [h]
  dsimp only
  rw [num8 (by omega)]
  rcases take_piece _ rfl hp with h | ⟨q, h, hp, l7⟩ <;> rw [h]
  dsimp only
  have : take 4 q = none := by
    unfold take; rw [ite_eq_left]; rw [show magic.length = 8 from rfl] at hl; omega
  rw [this]

theorem readEdit_piece (g : Got) (q : Bytes) (hi : i.length < 2 ^ 54)
    (hp : q <+: (Rec.edit p d i s).enc sumBase sumEdit)
    (hl : q.length < ((Rec.edit p d i s).enc sumBase sumEdit).length) : readEdit sumEdit g q = .stop := by
  simp only [Rec.enc, body, List.append_assoc, List.length_append, le_length] at hp hl
  unfold readEdit
  rcases take_piece 8 (le_length ..) hp with h | ⟨q, h, hp, l1⟩ <;> rw [h]
  dsimp only
  rcases take_piece 8 (le_length ..) hp with h | ⟨q, h, hp, l2⟩ <;> rw [h]
  dsimp only
  rcases take_piece 8 (le_length ..) hp with h | ⟨q, h, hp, l3⟩ <;> rw [h]
  dsimp only
  rcases take_piece 4 (le_length ..) hp with h | ⟨q, h, hp, l4⟩ <;> rw [h]
  dsimp only
  rw [num8 (by omega)]
  rcases take_piece _ rfl hp with h | ⟨q, h, hp, l5⟩ <;> rw [h]
  dsimp only
  have : take 4 q = none := by unfold take; rw [ite_eq_left]; omega
  rw [this]

theorem readEdit_short (g : Got) (q : Bytes) (h : q.length < 8) : readEdit sumEdit g q = .stop := by
  simp [readEdit, take, h]

/-- A strict piece of a record is read as nothing. -/
theorem read_piece (r : Rec) (p : Bytes) (hg : r.Good file g) (hp : p <+: r.enc sumBase sumEdit)
    (hl : p.length < (r.enc sumBase sumEdit).length) : read sumBase sumEdit f g p = .stop := by
  cases r with
  | base b =>
    have hb : b.file.length < 2 ^ 64 ∧ b.id.length = 40 ∧ b.text.length < 2 ^ 54 := by
      have h := hg.base; exact ⟨by have := h.same ▸ h.short; omega, h.id, h.text⟩
    cases g with
    | none => exact readBase_piece b p hb.1 hb.2.1 hb.2.2 hp hl
    | some g =>
      simp only [read]
      split
      · exact readBase_piece b p hb.1 hb.2.1 hb.2.2 hp hl
      · rename_i h
        refine readEdit_short g p (Nat.lt_of_not_le fun h8 => h ⟨h8, ?_⟩)
        obtain ⟨t, ht⟩ := hp
        have e := name_base (sumBase := sumBase) (sumEdit := sumEdit) b []
        rwa [List.append_nil, ← ht, List.take_append_of_le_length (by omega)] at e
  | edit a d i s => cases g with
    | none => exact hg.elim
    | some g =>
      simp only [read]
      rw [ite_eq_right, readEdit_piece g p hg.2.2.1 hp hl]
      rintro ⟨h8, h⟩
      obtain ⟨t, ht⟩ := hp
      have e : (p ++ t).take 7 = name := by rw [List.take_append_of_le_length (by omega), h]
      rw [ht] at e
      simp only [Rec.enc, body, List.append_assoc] at e
      exact not_name (by have := hg.1; have := hg.2.1; omega) _ e

theorem replay_records (hB : ∀ a b, sumBase a b < 2 ^ 32) (hE : ∀ a, sumEdit a < 2 ^ 32) (rs : List Rec) :
    ∀ (g : Option Got) (f tail : Bytes) (n : Nat), AllGood file g rs → (f = [] ∨ f = file) →
      (∀ x, g = some x → x.file = file) → rs.length < n →
      (∀ g', read sumBase sumEdit f g' tail = .stop ∨ g' ≠ rs.foldl Rec.apply g) →
      replay sumBase sumEdit n f g (bytes sumBase sumEdit rs ++ tail) = some (rs.foldl Rec.apply g, tail) := by
  induction rs with
  | nil =>
    intro g f tail n _ _ _ hn ht
    obtain ⟨m, rfl⟩ : ∃ m, n = m + 1 := ⟨n - 1, by simp at hn; omega⟩
    have := (ht g).resolve_right (by simp)
    simp [replay, bytes, this]
  | cons r rs ih =>
    intro g f tail n hg hf hgf hn ht
    obtain ⟨m, rfl⟩ : ∃ m, n = m + 1 := ⟨n - 1, by simp at hn; omega⟩
    obtain ⟨g', ha, hfile, hr⟩ := read_ok hB hE r (bytes sumBase sumEdit rs ++ tail) hg.1 hf hgf
    have e : bytes sumBase sumEdit (r :: rs) ++ tail = r.enc sumBase sumEdit ++ (bytes sumBase sumEdit rs ++ tail) := by
      simp [bytes]
    rw [e]
    simp only [replay, hr, List.foldl_cons, ha]
    exact ih _ _ _ _ (ha ▸ hg.2) hf (by rintro x ⟨⟩; exact hfile) (by simp at hn; omega)
      (by simpa only [List.foldl_cons, ha] using ht)

/-- Whole records, then a strict piece of one more (none of it is a piece too): what comes back is
what the whole ones make, and the piece is what is left to cut off. -/
theorem replay_torn (hB : ∀ a b, sumBase a b < 2 ^ 32) (hE : ∀ a, sumEdit a < 2 ^ 32)
    (rs : List Rec) (r : Rec) (p : Bytes) (n : Nat) (hf : f = [] ∨ f = file)
    (hg : AllGood file none rs) (hr : r.Good file (rs.foldl Rec.apply none))
    (hp : p <+: r.enc sumBase sumEdit) (hl : p.length < (r.enc sumBase sumEdit).length) (hn : rs.length < n) :
    replay sumBase sumEdit n f none (bytes sumBase sumEdit rs ++ p) = some (rs.foldl Rec.apply none, p) := by
  refine replay_records hB hE rs none f p n hg hf (by simp) hn fun g' => ?_
  by_cases h : g' = rs.foldl Rec.apply none
  · exact .inl (h ▸ read_piece r p hr hp hl)
  · exact .inr h

/-- Enough turns: every record is 32 bytes or more, so a file's length is. -/
theorem turns (rs : List Rec) : rs.length ≤ (bytes sumBase sumEdit rs).length := by
  induction rs with
  | nil => simp
  | cons r rs ih =>
    have : 1 ≤ (r.enc sumBase sumEdit).length := by cases r <;> simp [Rec.enc, head, body] <;> omega
    simp [bytes] at ih ⊢; omega

/-! ## The editor and a kill

What `journal.c` does to its file, write by write.  Any write may stop halfway or fail, and so may the
truncation before a base.  Not here: a failed fdatasync and a power loss (Journal.tla's Power). -/

structure S where
  disk : Bytes          -- the journal, as the kernel has it
  recs : List Rec       -- the whole records the C counts: `len` is their length
  based : Bool
  now : Got             -- the text in the editor
  file : Bytes          -- the text in the file
  last : Bytes          -- the text of the last change that is in the journal, or saved

variable (sumBase sumEdit) in
/-- `p` is what a write of `r` left: a piece, not all of it. -/
def Torn (r : Rec) (p : Bytes) : Prop :=
  p <+: r.enc sumBase sumEdit ∧ p.length < (r.enc sumBase sumEdit).length

/-- The text after an edit. -/
def Got.after (g : Got) (p d : Nat) (i : Bytes) (st : Nat) : Got := { g with text := splice g.text p d i, state := st }

variable (sumBase sumEdit) in
inductive Do (file : Bytes) : S → S → Prop
  /-- `journal_edit`: the record is in, and the text changed -/
  | edit (s : S) (p d i st) : s.based = true → (Rec.edit p d i st).Good file (some s.now) → Fits file (s.now.after p d i st) →
      Do file s { s with disk := s.disk ++ (Rec.edit p d i st).enc sumBase sumEdit, recs := s.recs ++ [.edit p d i st]
                         now := s.now.after p d i st, last := (s.now.after p d i st).text }
  /-- its write failed or stopped: the text changes all the same -/
  | editTorn (s : S) (p d i st q) : s.based = true → (Rec.edit p d i st).Good file (some s.now) → Fits file (s.now.after p d i st) →
      Torn sumBase sumEdit (.edit p d i st) q →
      Do file s { s with disk := s.disk ++ q, based := false, now := s.now.after p d i st }
  /-- a change without a base does not reach the journal -/
  | editLost (s : S) (t : Got) : s.based = false → Fits file t → Do file s { s with now := t }
  /-- `journal_base`: what the C does not count is cut off, then the base goes behind the rest -/
  | base (s : S) : s.based = false → Do file s { s with
      disk := s.disk.take (bytes sumBase sumEdit s.recs).length ++ (Rec.base s.now).enc sumBase sumEdit
      recs := s.recs ++ [.base s.now], based := true, last := s.now.text }
  /-- the same, stopped anywhere (at none: the cut alone) -/
  | baseTorn (s : S) (q) : s.based = false → Torn sumBase sumEdit (.base s.now) q →
      Do file s { s with disk := s.disk.take (bytes sumBase sumEdit s.recs).length ++ q }
  /-- `journal_saved`, once the file has the text -/
  | saved (s : S) : Do file s { s with
      disk := [], recs := [], based := false, file := s.now.text, last := s.now.text }
  /-- its truncation fails: nothing is lost if the journal had the last change -/
  | savedUncut (s : S) : s.last = s.now.text → Do file s { s with
      recs := [], based := false, file := s.now.text, last := s.now.text }

variable (sumBase sumEdit) in
/-- What a kill leaves: the journal's text, or the file's when it holds none. -/
def found (s : S) : Option Bytes :=
  (replay sumBase sumEdit (s.disk.length + 1) [] none s.disk).map fun (g, _) => (g.map (·.text)).getD s.file

def Same (rs : List Rec) (file last : Bytes) : Prop := ((rs.foldl Rec.apply none).map (·.text)).getD file = last

variable (sumBase sumEdit) in
structure Inv (file : Bytes) (s : S) : Prop where
  fits : Fits file s.now
  good : AllGood file none s.recs
  /-- whole records and a piece; more than the C counts only when `journal_saved` could not cut -/
  disk : ∃ rs p, s.disk = bytes sumBase sumEdit rs ++ p ∧ AllGood file none rs
    ∧ (∃ r : Rec, r.Good file (rs.foldl Rec.apply none) ∧ Torn sumBase sumEdit r p)
    ∧ (rs = s.recs ∨ s.recs = []) ∧ Same rs s.file s.last
  /-- cutting there loses nothing -/
  safe : Same s.recs s.file s.last
  based : s.based = true → s.disk = bytes sumBase sumEdit s.recs ∧ s.recs.foldl Rec.apply none = some s.now

theorem AllGood.snoc {file : Bytes} {r : Rec} : ∀ {rs : List Rec} {g : Option Got}, AllGood file g rs →
    r.Good file (rs.foldl Rec.apply g) → AllGood file g (rs ++ [r])
  | [], _, _, h => ⟨h, trivial⟩
  | _ :: _, _, h, h' => ⟨h.1, AllGood.snoc h.2 h'⟩

theorem bytes_snoc (rs : List Rec) (r : Rec) :
    bytes sumBase sumEdit (rs ++ [r]) = bytes sumBase sumEdit rs ++ r.enc sumBase sumEdit := by simp [bytes]

theorem Fits.good {file : Bytes} {g : Got} (h : Fits file g) (o : Option Got) : (Rec.base g).Good file o := by
  cases o <;> exact h

theorem apply_base (o : Option Got) (g : Got) : Rec.apply o (.base g) = some g := by cases o <;> rfl

theorem torn_nil (g : Got) : Torn sumBase sumEdit (.base g) [] :=
  ⟨List.nil_prefix, by have := base_len (sumBase := sumBase) (sumEdit := sumEdit) g []; simp at this ⊢; omega⟩

/-- Cut at what the C counts, the file is the whole records. -/
theorem Inv.cut {s : S} (h : Inv sumBase sumEdit file s) :
    s.disk.take (bytes sumBase sumEdit s.recs).length = bytes sumBase sumEdit s.recs := by
  obtain ⟨rs, p, hd, -, -, h | h, -⟩ := h.disk
  · rw [hd, h, List.take_left]
  · simp [h, bytes]

/-- The file is nothing but `rs`. -/
theorem whole {rs : List Rec} {g : Got} (hg : AllGood file none rs) (hf : Fits file g) (hs : Same rs f l) :
    ∃ rs' p, bytes sumBase sumEdit rs = bytes sumBase sumEdit rs' ++ p ∧ AllGood file none rs'
      ∧ (∃ r : Rec, r.Good file (rs'.foldl Rec.apply none) ∧ Torn sumBase sumEdit r p)
      ∧ (rs' = rs ∨ rs = []) ∧ Same rs' f l :=
  ⟨rs, [], by simp, hg, ⟨.base g, hf.good _, torn_nil g⟩, .inl rfl, hs⟩

theorem step (h : Inv sumBase sumEdit file s) (d : Do sumBase sumEdit file s s') : Inv sumBase sumEdit file s' := by
  cases d with
  | edit p d i st hb hr hf =>
    obtain ⟨hd, hn⟩ := h.based hb
    have hg := h.good.snoc (hn ▸ hr)
    have hn' : (s.recs ++ [Rec.edit p d i st]).foldl Rec.apply none = some (s.now.after p d i st) := by
      rw [List.foldl_append, hn]; rfl
    have hs : Same (s.recs ++ [.edit p d i st]) s.file (s.now.after p d i st).text := by simp only [Same, hn']; rfl
    have hd' := hd ▸ (bytes_snoc (sumBase := sumBase) (sumEdit := sumEdit) s.recs (.edit p d i st)).symm
    exact ⟨hf, hg, hd' ▸ whole hg hf hs, hs, fun _ => ⟨hd', hn'⟩⟩
  | editTorn p d i st q hb hr hf hq =>
    obtain ⟨hd, hn⟩ := h.based hb
    exact ⟨hf, h.good, ⟨s.recs, q, by simp only [hd], h.good, ⟨_, hn ▸ hr, hq⟩, .inl rfl, h.safe⟩, h.safe, nofun⟩
  | editLost t hb hf => exact ⟨hf, h.good, h.disk, h.safe, fun e => by simp [hb] at e⟩
  | base hb =>
    have hg := h.good.snoc (h.fits.good _)
    have hn : (s.recs ++ [Rec.base s.now]).foldl Rec.apply none = some s.now := by
      rw [List.foldl_append]; exact apply_base (s.recs.foldl Rec.apply none) _
    have hs : Same (s.recs ++ [.base s.now]) s.file s.now.text := by simp only [Same, hn]; rfl
    have hd := h.cut ▸ (bytes_snoc (sumBase := sumBase) (sumEdit := sumEdit) s.recs (.base s.now)).symm
    exact ⟨h.fits, hg, hd ▸ whole hg h.fits hs, hs, fun _ => ⟨hd, hn⟩⟩
  | baseTorn q hb hq =>
    exact ⟨h.fits, h.good, ⟨s.recs, q, by simp only [h.cut], h.good, ⟨_, h.fits.good _, hq⟩, .inl rfl, h.safe⟩, h.safe,
      fun e => by simp [hb] at e⟩
  | saved =>
    exact ⟨h.fits, trivial, whole (rs := []) trivial h.fits rfl, rfl, nofun⟩
  | savedUncut hl =>
    obtain ⟨rs, p, hd, hg, ht, -, hs⟩ := h.disk
    refine ⟨h.fits, trivial, ⟨rs, p, hd, hg, ht, .inr rfl, ?_⟩, rfl, nofun⟩
    simp only [Same] at hs ⊢
    cases e : rs.foldl Rec.apply none with
    | none => rfl
    | some g => rw [e] at hs; simpa [hl] using hs

variable (sumBase sumEdit) in
/-- An editor at work: an empty journal, then any steps in any order. -/
inductive Run (file : Bytes) : S → Prop
  | start (g : Got) : Fits file g → Run file ⟨[], [], false, g, g.text, g.text⟩
  | step : Run file s → Do sumBase sumEdit file s s' → Run file s'

/-- **Kill**: whenever the editor is killed, between any two bytes it writes, the journal or the file
gives back the text of the last change whose record was written, or of a later save. -/
theorem kill (hB : ∀ a b, sumBase a b < 2 ^ 32) (hE : ∀ a, sumEdit a < 2 ^ 32)
    (h : Run sumBase sumEdit file s) : found sumBase sumEdit s = some s.last := by
  have hi : Inv sumBase sumEdit file s := by
    induction h with
    | start g hf => exact ⟨hf, trivial, whole (rs := []) trivial hf rfl, rfl, nofun⟩
    | step _ d ih => exact step ih d
  obtain ⟨rs, p, hd, hg, ⟨r, hr, hp, hl⟩, -, hs⟩ := hi.disk
  have hn : rs.length < s.disk.length + 1 := by
    have := turns (sumBase := sumBase) (sumEdit := sumEdit) rs
    rw [hd, List.length_append]; omega
  unfold found
  rw [hd] at hn ⊢
  rw [replay_torn hB hE rs r p _ (.inl rfl) hg hr hp hl hn]
  exact congrArg some hs

/-! ## Syncs and a power loss

`since` holds the texts the editor has had since the last moment that made one durable: a good
`journal_sync` or a save.  The claim, for a kill and for a power loss: the file or the journal gives back one
of them.  "Or the file": the truncation after a save is not synced, so a power loss can bring the journal of
before the save back.  Its base names the file as it was, so the editor says the file changed since and
refuses `:w`. -/

structure P where
  s : S
  syn : List Rec               -- the records the last good sync covered: `durable` is their length
  conts : List (List Rec)      -- all that has stood behind them since
  since : List Bytes
  dirty : Bool                 -- the C's: something to sync
  loose : Bool                 -- a sync failed and what it left unwritten is still counted or still there: the next
                               -- may be called good all the same (fsync(2))

/-- A cut at what the C counts takes the unwritten pages away only when that is no more than was synced. -/
def P.cutLoose (x : P) : Bool := x.loose && decide (x.syn.length < x.s.recs.length)

def Stood (conts : List (List Rec)) (m : List Rec) : Prop := m = [] ∨ ∃ c ∈ conts, m <+: c

variable (sumBase sumEdit) in
inductive PDo (file : Bytes) : P → P → Prop
  /-- a record went in whole: an edit's -/
  | edit (x : P) (p d i st) : x.s.based = true → (Rec.edit p d i st).Good file (some x.s.now) → Fits file (x.s.now.after p d i st) →
      (hm : x.s.recs = x.syn ++ m) →
      PDo file x { x with
        s := { x.s with disk := x.s.disk ++ (Rec.edit p d i st).enc sumBase sumEdit, recs := x.s.recs ++ [.edit p d i st]
                        now := x.s.now.after p d i st, last := (x.s.now.after p d i st).text }
        conts := (m ++ [.edit p d i st]) :: x.conts, since := (x.s.now.after p d i st).text :: x.since, dirty := true }
  /-- a base's, the journal cut first -/
  | base (x : P) : x.s.based = false → (hm : x.s.recs = x.syn ++ m) →
      PDo file x { x with
        s := { x.s with disk := x.s.disk.take (bytes sumBase sumEdit x.s.recs).length ++ (Rec.base x.s.now).enc sumBase sumEdit
                        recs := x.s.recs ++ [.base x.s.now], based := true, last := x.s.now.text }
        conts := (m ++ [.base x.s.now]) :: x.conts, since := x.s.now.text :: x.since, dirty := true, loose := x.cutLoose }
  | editTorn (x : P) (p d i st q) : x.s.based = true → (Rec.edit p d i st).Good file (some x.s.now) → Fits file (x.s.now.after p d i st) →
      Torn sumBase sumEdit (.edit p d i st) q →
      PDo file x { x with s := { x.s with disk := x.s.disk ++ q, based := false, now := x.s.now.after p d i st } }
  | editLost (x : P) (t : Got) : x.s.based = false → Fits file t → PDo file x { x with s := { x.s with now := t } }
  | baseTorn (x : P) (q) (b : Bool) : x.s.based = false → Torn sumBase sumEdit (.base x.s.now) q →
      PDo file x { x with s := { x.s with disk := x.s.disk.take (bytes sumBase sumEdit x.s.recs).length ++ q }, dirty := x.dirty || b, loose := x.cutLoose }
  /-- a save: the file is durable, the journal cut or not -/
  | saved (x : P) (cut : Bool) : PDo file x
      { s := { x.s with disk := if cut then [] else x.s.disk, recs := [], based := false, file := x.s.now.text, last := x.s.now.text }
        syn := [], conts := [], since := [x.s.now.text], dirty := x.dirty, loose := !cut && x.loose }
  /-- a good sync; the promise is new when the records it covers hold the last recorded text -/
  | sync (x : P) (new : Bool) : x.dirty = true → (new = true → Same x.s.recs x.s.file x.s.last) →
      PDo file x { x with syn := x.s.recs, conts := [], since := if new then [x.s.last] else x.since, dirty := false }
  /-- a failed one: what came after the last good one counts no more -/
  | syncFail (x : P) : PDo file x { x with s := { x.s with recs := x.syn, based := false }, dirty := false, loose := true }

variable (sumBase sumEdit) in
structure PInv (file : Bytes) (x : P) : Prop where
  fits : Fits file x.s.now
  behind : ∃ m, x.s.recs = x.syn ++ m ∧ Stood x.conts m
  good : ∀ m, Stood x.conts m → AllGood file none (x.syn ++ m)
  disk : ∃ y p, x.s.disk = bytes sumBase sumEdit (if x.s.recs = [] then y else x.s.recs ++ y) ++ p
    ∧ AllGood file none (x.s.recs ++ y)
    ∧ (∃ r : Rec, r.Good file ((x.s.recs ++ y).foldl Rec.apply none) ∧ Torn sumBase sumEdit r p)
    ∧ (x.loose = false → x.s.recs = [] ∨ y = [])
    ∧ (x.s.file ∈ x.since ∨ ∃ g, (x.s.recs ++ y).foldl Rec.apply none = some g ∧ g.text ∈ x.since)
  based : x.s.based = true → x.s.disk = bytes sumBase sumEdit x.s.recs ∧ x.s.recs.foldl Rec.apply none = some x.s.now
  /-- what is synced was never touched by a failed sync -/
  tight : x.dirty = true ∨ x.s.based = true → x.loose = false
  counted : x.loose = true → x.s.recs = x.syn
  /-- the file is one of them, or all that can be behind the synced records is -/
  kept : x.s.file ∈ x.since ∨ ∀ m, Stood x.conts m → ∃ g, (x.syn ++ m).foldl Rec.apply none = some g ∧ g.text ∈ x.since

theorem PInv.cut {x : P} (h : PInv sumBase sumEdit file x) :
    x.s.disk.take (bytes sumBase sumEdit x.s.recs).length = bytes sumBase sumEdit x.s.recs := by
  obtain ⟨y, p, hd, -⟩ := h.disk
  by_cases e : x.s.recs = []
  · simp [e, bytes]
  · rw [hd, ite_eq_right e]
    have : bytes sumBase sumEdit (x.s.recs ++ y) ++ p = bytes sumBase sumEdit x.s.recs ++ (bytes sumBase sumEdit y ++ p) := by
      simp [bytes]
    rw [this, List.take_left]

theorem Stood.cons {cs : List (List Rec)} {c m : List Rec} (h : Stood cs m) : Stood (c :: cs) m :=
  h.imp_right fun ⟨d, hd, hp⟩ => ⟨d, .tail _ hd, hp⟩

/-- What stood once a record is added: what did before, or all of it with the record. -/
theorem Stood.of_snoc {cs : List (List Rec)} {m n : List Rec} {r : Rec} (hm : Stood cs m) (h : Stood ((m ++ [r]) :: cs) n) :
    Stood cs n ∨ n = m ++ [r] := by
  rcases h with rfl | ⟨c, hc, hp⟩
  · exact .inl (.inl rfl)
  · cases hc with
    | tail _ hc => exact .inl (.inr ⟨c, hc, hp⟩)
    | head =>
      rcases List.prefix_concat_iff.1 hp with e | hp
      · exact .inr e
      · rcases hm with rfl | ⟨c, hc, hq⟩
        · exact .inl (.inl (List.prefix_nil.1 hp))
        · exact .inl (.inr ⟨c, hc, hp.trans hq⟩)

theorem fold_snoc (rs : List Rec) (r : Rec) (g : Option Got) :
    (rs ++ [r]).foldl Rec.apply g = Rec.apply (rs.foldl Rec.apply g) r := by simp

/-- A whole record more: the invariant for an edit and for a base. -/
theorem PInv.write {x : P} {r : Rec} {t : Got} {m : List Rec} (h : PInv sumBase sumEdit file x) (hm : x.s.recs = x.syn ++ m)
    (hr : r.Good file (x.s.recs.foldl Rec.apply none)) (ht : Rec.apply (x.s.recs.foldl Rec.apply none) r = some t)
    (hf : Fits file t) :
    PInv sumBase sumEdit file { x with
        s := { x.s with disk := bytes sumBase sumEdit x.s.recs ++ r.enc sumBase sumEdit, recs := x.s.recs ++ [r]
                        now := t, based := true, last := t.text }
        conts := (m ++ [r]) :: x.conts, since := t.text :: x.since, dirty := true, loose := false } := by
  obtain ⟨m', hm', hs⟩ := h.behind
  obtain rfl : m' = m := List.append_cancel_left (hm'.symm.trans hm)
  have hg : AllGood file none (x.s.recs ++ [r]) := (hm ▸ h.good _ hs : AllGood file none x.s.recs).snoc hr
  have hn : (x.s.recs ++ [r]).foldl Rec.apply none = some t := by rw [fold_snoc]; exact ht
  refine ⟨hf, ⟨m' ++ [r], by simp [hm], .inr ⟨_, .head _, List.prefix_rfl⟩⟩, ?_, ?_, fun _ => ⟨(bytes_snoc ..).symm, hn⟩, fun _ => rfl, nofun, ?_⟩
  · intro n hn'
    rcases hs.of_snoc hn' with h' | rfl
    · exact h.good n h'
    · rw [← List.append_assoc, ← hm]; exact hg
  · refine ⟨[], [], ?_, by simpa using hg, ⟨.base t, hf.good _, torn_nil t⟩, fun _ => .inr rfl, .inr ⟨t, by simpa using hn, .head _⟩⟩
    simp [bytes_snoc]
  · rcases h.kept with h' | h'
    · exact .inl (.tail _ h')
    · refine .inr fun n hn' => ?_
      rcases hs.of_snoc hn' with h'' | rfl
      · obtain ⟨g, e, i⟩ := h' n h''; exact ⟨g, e, .tail _ i⟩
      · exact ⟨t, by rw [← List.append_assoc, ← hm]; exact hn, .head _⟩

theorem PInv.goodRecs {x : P} (h : PInv sumBase sumEdit file x) : AllGood file none x.s.recs := by
  obtain ⟨m, hm, hs⟩ := h.behind; exact hm ▸ h.good _ hs

theorem PInv.tightCut {x : P} (h : PInv sumBase sumEdit file x) : x.cutLoose = false := by
  unfold P.cutLoose
  cases e : x.loose with
  | false => rfl
  | true => simp [h.counted e]

/-- The records the C counts, and a piece. -/
theorem PInv.piece {x : P} (h : PInv sumBase sumEdit file x) (hr : r.Good file (x.s.recs.foldl Rec.apply none))
    (hq : Torn sumBase sumEdit r q) : ∃ y p, bytes sumBase sumEdit x.s.recs ++ q
      = bytes sumBase sumEdit (if x.s.recs = [] then y else x.s.recs ++ y) ++ p ∧ AllGood file none (x.s.recs ++ y)
    ∧ (∃ r : Rec, r.Good file ((x.s.recs ++ y).foldl Rec.apply none) ∧ Torn sumBase sumEdit r p)
    ∧ (x.s.recs = [] ∨ y = [])
    ∧ (x.s.file ∈ x.since ∨ ∃ g, (x.s.recs ++ y).foldl Rec.apply none = some g ∧ g.text ∈ x.since) := by
  refine ⟨[], q, ?_, by simpa using h.goodRecs, ⟨r, by simpa using hr, hq⟩, .inr rfl, ?_⟩
  · split
    · rename_i e; rw [e]
    · simp
  · obtain ⟨m, hm, hs⟩ := h.behind
    simpa [hm] using h.kept.imp_right fun k => k m hs

theorem pstep (h : PInv sumBase sumEdit file x) (d : PDo sumBase sumEdit file x x') : PInv sumBase sumEdit file x' := by
  obtain ⟨m₀, hm₀, hs₀⟩ := h.behind
  cases d with
  | edit _ p d i st hb hr hf hm =>
    obtain ⟨hd, hn⟩ := h.based hb
    have := h.write (r := .edit p d i st) (t := x.s.now.after p d i st) hm (hn ▸ hr) (by rw [hn]; rfl) hf
    rw [← hd] at this
    simpa only [hb, h.tight (.inr hb)] using this
  | base _ hb hm =>
    have := h.write (r := .base x.s.now) (t := x.s.now) hm (h.fits.good _) (apply_base _ _) h.fits
    simpa only [h.cut, h.tightCut] using this
  | editTorn _ p d i st q hb hr hf hq =>
    obtain ⟨hd, hn⟩ := h.based hb
    obtain ⟨y, p', a, b, c, d', e⟩ := h.piece (hn ▸ hr) hq
    exact ⟨hf, h.behind, h.good, ⟨y, p', by simp only [hd]; exact a, b, c, fun _ => d', e⟩, nofun, fun _ => h.tight (.inr hb), h.counted, h.kept⟩
  | editLost _ t hb hf => exact ⟨hf, h.behind, h.good, h.disk, fun e => by simp [hb] at e, h.tight, h.counted, h.kept⟩
  | baseTorn _ q b hb hq =>
    obtain ⟨y, p', a, b', c, d', e⟩ := h.piece (h.fits.good _) hq
    exact ⟨h.fits, h.behind, h.good, ⟨y, p', by simp only [h.cut]; exact a, b', c, fun _ => d', e⟩, fun e => by simp [hb] at e, fun _ => h.tightCut,
      fun e => by simp [h.tightCut] at e, h.kept⟩
  | saved _ cut =>
    obtain ⟨y, p, hd, hg, ht, -⟩ := h.disk
    refine ⟨h.fits, ⟨[], rfl, .inl rfl⟩, ?_, ?_, nofun, ?_, fun _ => rfl, .inl (.head _)⟩
    · rintro m (rfl | ⟨c, hc, -⟩)
      · trivial
      · cases hc
    rotate_left
    · rintro (e | e)
      · simp [h.tight (.inl e)]
      · cases e
    · cases cut with
      | true => exact ⟨[], [], by simp [bytes], trivial, ⟨.base x.s.now, h.fits.good _, torn_nil _⟩, fun _ => .inl rfl, .inl (.head _)⟩
      | false =>
        refine ⟨x.s.recs ++ y, p, ?_, by simpa using hg, by simpa using ht, fun _ => .inl rfl, .inl (.head _)⟩
        by_cases e : x.s.recs = [] <;> simp [hd, e]
  | sync _ new hl hw =>
    have none' : ∀ m, Stood [] m → m = [] := by rintro m (rfl | ⟨c, hc, -⟩); rfl; cases hc
    have key : x.s.file ∈ (if new then [x.s.last] else x.since)
        ∨ ∃ g, x.s.recs.foldl Rec.apply none = some g ∧ g.text ∈ (if new then [x.s.last] else x.since) := by
      cases new with
      | false => simpa [hm₀] using h.kept.imp_right fun k => k m₀ hs₀
      | true =>
        have := hw rfl
        simp only [Same] at this
        cases e : x.s.recs.foldl Rec.apply none with
        | none => rw [e] at this; exact .inl (by simpa using this)
        | some g => rw [e] at this; exact .inr ⟨g, rfl, by simpa using this⟩
    obtain ⟨y, p, hd, hg, ht, hy, -⟩ := h.disk
    refine ⟨h.fits, ⟨[], by simp, .inl rfl⟩, fun m hm => ?_, ⟨y, p, hd, hg, ht, hy, ?_⟩, h.based, fun _ => h.tight (.inl hl), fun _ => rfl, key.imp_right fun k m hm => ?_⟩
    · rw [none' m hm, List.append_nil]; exact h.goodRecs
    · rcases hy (h.tight (.inl hl)) with e | e
      · rw [e] at key; exact .inl (key.resolve_right (by rintro ⟨g, hg, -⟩; cases hg))
      · simpa [e] using key
    · rw [none' m hm, List.append_nil]; exact k
  | syncFail _ =>
    obtain ⟨y, p, hd, hg, ht, -, hk⟩ := h.disk
    refine ⟨h.fits, ⟨[], by simp, .inl rfl⟩, h.good, ?_, nofun, (by rintro (e | e) <;> cases e), fun _ => rfl, h.kept⟩
    by_cases e : x.s.recs = []
    · have : x.syn = [] := by rw [hm₀] at e; exact (List.append_eq_nil_iff.1 e).1
      refine ⟨y, p, ?_, ?_, ?_, nofun, ?_⟩ <;> simp only [this, e] at hd hg ht hk ⊢ <;> assumption
    · refine ⟨m₀ ++ y, p, ?_, ?_, ?_, nofun, ?_⟩
      · rw [ite_eq_right e, hm₀] at hd
        by_cases e' : x.syn = [] <;> simp [hd, e']
      all_goals simp only [← List.append_assoc, ← hm₀]; assumption

variable (sumBase sumEdit) in
inductive PRun (file : Bytes) : P → Prop
  | start (g : Got) : Fits file g → PRun file ⟨⟨[], [], false, g, g.text, g.text⟩, [], [], [g.text], false, false⟩
  | step : PRun file x → PDo sumBase sumEdit file x x' → PRun file x'

theorem PRun.inv (h : PRun sumBase sumEdit file x) : PInv sumBase sumEdit file x := by
  induction h with
  | start g hf =>
    refine ⟨hf, ⟨[], rfl, .inl rfl⟩, ?_, ⟨[], [], by simp [bytes], trivial, ⟨.base g, hf.good _, torn_nil g⟩, fun _ => .inl rfl,
      .inl (.head _)⟩, nofun, fun _ => rfl, nofun, .inl (.head _)⟩
    rintro m (rfl | ⟨c, hc, -⟩)
    · trivial
    · cases hc
  | step _ d ih => exact pstep ih d

variable (sumBase sumEdit) in
/-- What a journal of bytes `d` gives back. -/
def given (d : Bytes) : Option (Option Got) := (replay sumBase sumEdit (d.length + 1) [] none d).map (·.1)

variable (sumBase sumEdit) in
/-- What a power loss can leave of the journal.  Assumed of the disk: the bytes a good fdatasync covered are
there (no sync before it had failed on them: `PInv.tight`); and of the sum: behind them, what does not stand as it was written once is not read as a record.
Nothing is assumed when no sync came after the last save, so `d` can be anything then. -/
def Left (x : P) (d : Bytes) : Prop :=
  x.syn ≠ [] → ∃ m t, Stood x.conts m ∧ d = bytes sumBase sumEdit (x.syn ++ m) ++ t
    ∧ read sumBase sumEdit [] ((x.syn ++ m).foldl Rec.apply none) t = .stop

theorem given_records (hB : ∀ a b, sumBase a b < 2 ^ 32) (hE : ∀ a, sumEdit a < 2 ^ 32) (hg : AllGood file none rs)
    (ht : read sumBase sumEdit [] (rs.foldl Rec.apply none) t = .stop) :
    given sumBase sumEdit (bytes sumBase sumEdit rs ++ t) = some (rs.foldl Rec.apply none) := by
  have hn := turns (sumBase := sumBase) (sumEdit := sumEdit) rs
  unfold given
  rw [replay_records hB hE rs none [] t _ hg (.inl rfl) (by simp) (by rw [List.length_append]; omega) fun g' => ?_]
  · rfl
  · by_cases e : g' = rs.foldl Rec.apply none
    · exact .inl (e ▸ ht)
    · exact .inr e

/-- **Power**: after a power loss the file or the journal gives back a text no older than the last good
sync or save. -/
theorem power (hB : ∀ a b, sumBase a b < 2 ^ 32) (hE : ∀ a, sumEdit a < 2 ^ 32)
    (h : PRun sumBase sumEdit file x) (hd : Left sumBase sumEdit x d) :
    x.s.file ∈ x.since ∨ ∃ g, given sumBase sumEdit d = some (some g) ∧ g.text ∈ x.since := by
  refine h.inv.kept.imp_right fun k => ?_
  have hne : x.syn ≠ [] := by
    intro e; obtain ⟨g, hg, -⟩ := k [] (.inl rfl); rw [e] at hg; cases hg
  obtain ⟨m, t, hm, rfl, ht⟩ := hd hne
  obtain ⟨g, hg, hi⟩ := k m hm
  exact ⟨g, by rw [given_records hB hE (h.inv.good m hm) ht, hg], hi⟩

/-- A kill after failed syncs too: `kill`'s promise falls back to the last good sync, no further. -/
theorem kill_sync (hB : ∀ a b, sumBase a b < 2 ^ 32) (hE : ∀ a, sumEdit a < 2 ^ 32)
    (h : PRun sumBase sumEdit file x) :
    x.s.file ∈ x.since ∨ ∃ g, given sumBase sumEdit x.s.disk = some (some g) ∧ g.text ∈ x.since := by
  obtain ⟨y, p, hd, hg, ⟨r, hr, hp, hl⟩, -, hk⟩ := h.inv.disk
  refine hk.imp_right fun ⟨g, e, hi⟩ => ⟨g, ?_, hi⟩
  have : (if x.s.recs = [] then y else x.s.recs ++ y) = x.s.recs ++ y := by split <;> simp [*]
  rw [hd, this, given_records hB hE hg (read_piece r p hr hp hl), e]

end Homeros.Journal

#print axioms Homeros.Journal.kill
#print axioms Homeros.Journal.power
#print axioms Homeros.Journal.kill_sync
