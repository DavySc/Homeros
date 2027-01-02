import HomerosProof.Spec

/-! # A batch of SQL on its way to SQL Server

What src/sql/tds_send.c must put on the connection for a batch, over lists of bytes and without a word of C; and that a server which reads as
[MS-TDS] says gets that batch and no other: the same characters, in the transaction that is open, and nothing behind it. -/

namespace Homeros.Tds

open Homeros.U16 (len isCont conts)

/-- `n` in `k` bytes, the low one first. -/
def low : Nat → Nat → List UInt8
  | 0, _ => []
  | k + 1, n => UInt8.ofNat n :: low k (n / 256)

/-! ## The characters -/

/-- A code point's UTF-16 units. -/
def units (c : Nat) : List Nat := if c < 0x10000 then [c] else [0xD800 + (c - 0x10000) / 0x400, 0xDC00 + (c - 0x10000) % 0x400]

/-- Text as SQL Server takes it: UTF-16, the low byte first. -/
def wide (s : List Char) : List UInt8 := s.flatMap fun c => (units c.toNat).flatMap (low 2)

/-- The code point of the `k` bytes `a :: r`; U+FFFD for a byte that is no character's. -/
def point (a : UInt8) (r : List UInt8) : Nat :=
  let x := fun i => (r.getD i 0).toNat - 0x80
  match len a r with
  | 2 => (a.toNat - 0xC0) * 64 + x 0
  | 3 => ((a.toNat - 0xE0) * 64 + x 0) * 64 + x 1
  | 4 => (((a.toNat - 0xF0) * 64 + x 0) * 64 + x 1) * 64 + x 2
  | _ => if a.toNat < 0x80 then a.toNat else 0xFFFD

/-- The bytes of a text, character by character (`put_utf16`). -/
def widen : List UInt8 → List UInt8
  | [] => []
  | a :: r => (units (point a r)).flatMap (low 2) ++ widen (r.drop (len a r - 1))
termination_by s => s.length
decreasing_by simp; omega

private theorem val_lt (c : Char) : c.toNat < 0x110000 ∧ ¬ (0xD800 ≤ c.toNat ∧ c.toNat < 0xE000) := by
  have := c.isValidChar_val; simp only [UInt32.IsValidChar, Nat.IsValidChar] at this; unfold Char.toNat; omega

private theorem byte (n : Nat) (h : n < 256) : (UInt8.ofNat n).toNat = n := by simp [UInt8.toNat_ofNat']; omega

/-- One encoded character is one step of `widen`, and its code point is the character's. -/
theorem step_char (c : Char) : ∃ a t, String.utf8EncodeChar c = a :: t ∧ ∀ r, len a (t ++ r) = t.length + 1 ∧ point a (t ++ r) = c.toNat := by
  obtain ⟨a, t, h, hl⟩ := U16.step_char c
  refine ⟨a, t, h, fun r => ⟨(hl r).1, ?_⟩⟩
  have hv := (val_lt c).1
  have hs := (hl r).1
  unfold Char.toNat at *
  unfold String.utf8EncodeChar at h
  unfold point
  rw [hs]
  generalize c.val.toNat = v at *
  simp only at h
  split at h
  · cases h; simp; rw [Nat.mod_eq_of_lt (by omega), ite_eq_left (by omega)]
  · split at h
    · cases h; simp; omega
    · split at h
      · cases h; simp; omega
      · cases h; simp; omega

/-- **On text, `widen` is UTF-16.** -/
theorem widen_text (s : List Char) : widen (s.flatMap String.utf8EncodeChar) = wide s := by
  induction s with
  | nil => simp [widen, wide]
  | cons c s ih =>
    obtain ⟨a, t, h, h2⟩ := step_char c
    obtain ⟨hl, hp⟩ := h2 (s.flatMap String.utf8EncodeChar)
    rw [List.flatMap_cons, h, List.cons_append, widen, hl, hp, Nat.add_sub_cancel, List.drop_left, ih]
    rfl

/-! ## The server's side: reading UTF-16 -/

/-- The characters of UTF-16 text, `none` where it is not (a lone half, an odd byte). -/
def narrow : List UInt8 → Option (List Char)
  | [] => some []
  | a :: b :: r =>
    let u := a.toNat + 256 * b.toNat
    if u < 0xD800 ∨ 0xE000 ≤ u then (narrow r).map (Char.ofNat u :: ·)
    else if u < 0xDC00 then match r with
      | c :: d :: r' =>
        let v := c.toNat + 256 * d.toNat
        if 0xDC00 ≤ v ∧ v < 0xE000 then (narrow r').map (Char.ofNat (0x10000 + (u - 0xD800) * 0x400 + (v - 0xDC00)) :: ·) else none
      | _ => none
    else none
  | [_] => none

private theorem ofNat_toNat (c : Char) : Char.ofNat c.toNat = c := by simp

private theorem low2 {u : Nat} (h : u < 65536) : (UInt8.ofNat u).toNat + 256 * (UInt8.ofNat (u / 256)).toNat = u := by simp only [UInt8.toNat_ofNat']; omega

private theorem narrow_one {u : Nat} (h : u < 65536) (hs : u < 0xD800 ∨ 0xE000 ≤ u) (r : List UInt8) : narrow (low 2 u ++ r) = (narrow r).map (Char.ofNat u :: ·) := by
  show narrow (UInt8.ofNat u :: UInt8.ofNat (u / 256) :: r) = _
  rw [narrow.eq_def]; simp only [low2 h]; rw [ite_eq_left hs]

private theorem narrow_two {u v : Nat} (h : 0xD800 ≤ u ∧ u < 0xDC00) (h' : 0xDC00 ≤ v ∧ v < 0xE000) (r : List UInt8) :
    narrow (low 2 u ++ (low 2 v ++ r)) = (narrow r).map (Char.ofNat (0x10000 + (u - 0xD800) * 0x400 + (v - 0xDC00)) :: ·) := by
  show narrow (UInt8.ofNat u :: UInt8.ofNat (u / 256) :: UInt8.ofNat v :: UInt8.ofNat (v / 256) :: r) = _
  rw [narrow.eq_def]; simp only [low2 (show u < 65536 by omega), low2 (show v < 65536 by omega)]
  rw [ite_eq_right (by omega), ite_eq_left h.2, ite_eq_left h']

theorem narrow_char (c : Char) (r : List UInt8) : narrow ((units c.toNat).flatMap (low 2) ++ r) = (narrow r).map (c :: ·) := by
  have hv := val_lt c
  have hc := ofNat_toNat c
  generalize c.toNat = v at *
  subst hc
  unfold units
  split
  · simp only [List.flatMap_cons, List.flatMap_nil, List.append_nil]
    exact narrow_one (by omega) (by omega) r
  · simp only [List.flatMap_cons, List.flatMap_nil, List.append_nil, List.append_assoc]
    rw [narrow_two (by omega) (by omega), show 0x10000 + (0xD800 + (v - 0x10000) / 0x400 - 0xD800) * 0x400 + (0xDC00 + (v - 0x10000) % 0x400 - 0xDC00) = v by omega]

/-- **Nothing is lost or changed on the way.** -/
theorem narrow_wide (s : List Char) : narrow (wide s) = some s := by
  induction s with
  | nil => rfl
  | cons c s ih => rw [wide, List.flatMap_cons, narrow_char]; exact congrArg (Option.map _) ih

/-! ## The request -/

/-- ALL_HEADERS, 22 bytes: one header, the transaction descriptor (type 2), one request outstanding. -/
def headers (txn : Nat) : List UInt8 := low 4 22 ++ low 4 18 ++ low 2 2 ++ low 8 txn ++ low 4 1

/-- A packet: type, "the last one", its length (the high byte first), no process id, its number, window 0; then its part of the message. -/
def packet (type id : Nat) (last : Bool) (s : List UInt8) : List UInt8 :=
  [UInt8.ofNat type, if last then 1 else 0, UInt8.ofNat ((s.length + 8) / 256), UInt8.ofNat (s.length + 8), 0, 0, UInt8.ofNat id, 0] ++ s

/-- A message as packets with room for `room` bytes each. -/
def packets (room type id : Nat) (s : List UInt8) : List (List UInt8) :=
  if s.length ≤ room ∨ room = 0 then [packet type id true s]
  else packet type id false (s.take room) :: packets room type (id + 1) (s.drop room)
termination_by s.length
decreasing_by simp; omega

/-- **What a batch is on the connection**: packets of at most `size` bytes, in order, each given to TLS whole. -/
def request (size txn : Nat) (sql : List UInt8) : List (List UInt8) := packets (size - 8) 1 1 (headers txn ++ widen sql)

/-! ## The server's side: reading a request -/

/-- One message off the connection: its type, its bytes, and what comes after it; `none` when it is not whole. -/
def message : Nat → List UInt8 → Option (Nat × List UInt8 × List UInt8)
  | 0, _ => none
  | fuel + 1, t :: st :: hi :: lo :: _ :: _ :: _ :: _ :: r =>
    let n := hi.toNat * 256 + lo.toNat - 8
    if r.length < n then none
    else if st.toNat % 2 = 1 then some (t.toNat, r.take n, r.drop n)
    else (message fuel (r.drop n)).map fun x => (t.toNat, r.take n ++ x.2.1, x.2.2)
  | _, _ => none

def value (s : List UInt8) : Nat := s.foldr (fun a n => a.toNat + 256 * n) 0

/-- A SQL batch: the transaction it runs in and its text. -/
def batch (s : List UInt8) : Option (Nat × List Char) :=
  if value (s.take 4) = 22 ∧ value ((s.drop 4).take 4) = 18 ∧ value ((s.drop 8).take 2) = 2 then (narrow (s.drop 22)).map (value ((s.drop 10).take 8), ·) else none

theorem message_packet (type id : Nat) (last : Bool) (s rest : List UInt8) (fuel : Nat) (h : s.length + 8 < 65536) (ht : type < 256) :
    message (fuel + 1) (packet type id last s ++ rest) = if last then some (type, s, rest) else (message fuel rest).map fun x => (type, s ++ x.2.1, x.2.2) := by
  simp only [packet, List.cons_append, List.nil_append, message]
  have e : (UInt8.ofNat ((s.length + 8) / 256)).toNat * 256 + (UInt8.ofNat (s.length + 8)).toNat - 8 = s.length := by simp only [UInt8.toNat_ofNat']; omega
  rw [e, byte _ ht, ite_eq_right (by simp), List.take_left, List.drop_left]
  cases last <;> simp

theorem message_packets (room type id : Nat) (s rest : List UInt8) (hr : 0 < room) (hm : room + 8 < 65536) (ht : type < 256) :
    message (packets room type id s).length ((packets room type id s).flatten ++ rest) = some (type, s, rest) := by
  induction id, s using packets.induct (room := room) with
  | case1 id s h =>
    rw [packets, ite_eq_left h]
    simpa using message_packet type id true s rest 0 (by omega) ht
  | case2 id s h ih =>
    rw [packets, ite_eq_right h, List.length_cons, List.flatten_cons, List.append_assoc, message_packet _ _ _ _ _ _ (by simp; omega) ht]
    rw [ite_eq_right (by decide), ih]
    simp

theorem value_low (k n : Nat) (h : n < 256 ^ k) : value (low k n) = n := by
  induction k generalizing n with
  | zero => simp at h; simp [low, value, h]
  | succ k ih =>
    have h' : n / 256 < 256 ^ k := by rw [Nat.div_lt_iff_lt_mul (by decide)]; rw [Nat.pow_succ] at h; exact h
    show (UInt8.ofNat n).toNat + 256 * value (low k (n / 256)) = n
    rw [ih _ h', UInt8.toNat_ofNat']; omega

/-- **The server gets the batch**: whatever packet size it agreed to and whatever transaction is open, and for any text `s`, it reads from the
connection one SQL batch (type 1) in that transaction, whose text is `s`, and nothing behind it. -/
theorem server_gets (size txn : Nat) (s : List Char) (rest : List UInt8) (h1 : 512 ≤ size) (h2 : size ≤ 32767) (ht : txn < 2 ^ 64) :
    ∃ body, message (request size txn (s.flatMap String.utf8EncodeChar)).length ((request size txn (s.flatMap String.utf8EncodeChar)).flatten ++ rest) = some (1, body, rest) ∧
      batch body = some (txn, s) := by
  refine ⟨_, message_packets (size - 8) 1 1 _ rest (by omega) (by omega) (by omega), ?_⟩
  rw [widen_text]
  have e : value (low 8 txn) = txn := value_low 8 txn (by simpa using ht)
  simp only [low] at e
  simp only [batch, headers, low, List.cons_append, List.nil_append, List.take, List.drop, e, narrow_wide]
  rfl

/-- **Part of a batch is no batch**: of a message whose last packet did not come, the server has nothing to run. -/
theorem part_none (room type id : Nat) (s : List UInt8) (p : List (List UInt8)) (fuel : Nat) (hr : 0 < room) (hm : room + 8 < 65536) (ht : type < 256) (h : p <+: packets room type id s) (hp : p ≠ packets room type id s) :
    message fuel p.flatten = none := by
  have nil : ∀ fuel, message fuel [] = none := fun fuel => by cases fuel <;> rfl
  induction id, s using packets.induct (room := room) generalizing p fuel with
  | case1 id s hs =>
    rw [packets, ite_eq_left hs] at h hp
    rcases List.prefix_cons_iff.1 h with rfl | ⟨t, rfl, ht'⟩
    · exact nil _
    · exact absurd (by rw [List.prefix_nil.1 ht']) hp
  | case2 id s hs ih =>
    rw [packets, ite_eq_right hs] at h hp
    rcases List.prefix_cons_iff.1 h with rfl | ⟨t, rfl, ht'⟩
    · exact nil _
    cases fuel with
    | zero => rfl
    | succ fuel =>
      rw [List.flatten_cons, message_packet _ _ _ _ _ _ (by simp; omega) ht, ite_eq_right (by decide), ih t fuel ht' fun q => hp (by rw [q])]
      rfl

/-- Nor can two batches be mixed up: what is on the connection for one is not what is there for another. -/
theorem request_inj {size txn : Nat} {s s' : List Char} (h1 : 512 ≤ size) (h2 : size ≤ 32767) (ht : txn < 2 ^ 64)
    (h : request size txn (s.flatMap String.utf8EncodeChar) = request size txn (s'.flatMap String.utf8EncodeChar)) : s = s' := by
  obtain ⟨b, hb, e⟩ := server_gets size txn s [] h1 h2 ht
  obtain ⟨b', hb', e'⟩ := server_gets size txn s' [] h1 h2 ht
  rw [h, hb'] at hb
  cases hb
  rw [e] at e'; cases e'; rfl

end Homeros.Tds
