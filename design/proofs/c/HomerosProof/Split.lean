/-! # Where a SQL Server script is cut into batches

What src/sql/run.c's `sql_split` must do, and why that is right.  The first part is its definition: T-SQL's tokens (src/syntax/tsql_lex.h's `tsql_token`) and the lines with GO on them, as sqlcmd 18
takes them (measured, run.h).  The second part says what the user relies on, in terms that know nothing of tokens:

* `cut_right`: the text is its batches and its GO lines, in order, and nothing else but empty lines, so no byte is lost, moved or sent twice; no GO inside a string, a [name] or a comment cuts
  the text, where "inside" is a reading of the text byte by byte (`scan`); and no GO that should cut is left inside a batch (`NoGo`).

`make follow` runs the first part, up to "What the user relies on", against the real src/sql/sql.c (tests/follow/SqlFollow.lean). -/

namespace Homeros.Split

/-- Byte `i` of the text, -1 past its end. -/
def ch (s : List UInt8) (i : Nat) : Int := if h : i < s.length then (s[i].toNat : Int) else -1

theorem ch_lt {s : List UInt8} {i : Nat} (h : 0 ≤ ch s i) : i < s.length := by
  unfold ch at h; split at h <;> omega
theorem ch_ge {s : List UInt8} {i : Nat} (h : s.length ≤ i) : ch s i = -1 := by
  unfold ch; split <;> omega
theorem ch_nn {s : List UInt8} {i : Nat} (h : i < s.length) : 0 ≤ ch s i := by
  unfold ch; split <;> omega

/-! ## Tokens -/

def isSpace (c : Int) : Bool := c = 32 || c = 9 || c = 10 || c = 13 || c = 12 || c = 11
def isDigit (c : Int) : Bool := 48 ≤ c && c ≤ 57
def isId (c : Int) : Bool := isDigit c || (97 ≤ c && c ≤ 122) || (65 ≤ c && c ≤ 90) || c = 95 || c = 64 || c = 35 || c = 36 || 128 ≤ c
def isHex (c : Int) : Bool := isDigit c || (97 ≤ c && c ≤ 102) || (65 ≤ c && c ≤ 70)
/-- A line comment goes on: not at a line's end. -/
def inLine (c : Int) : Bool := c ≠ 10 && c ≠ 13

/-- The first place from `i` on where `P` does not hold, or `z`. -/
def upto (P : Int → Bool) (s : List UInt8) (z i : Nat) : Nat := if i < z then if P (ch s i) then upto P s z (i + 1) else i else i
termination_by z - i
abbrev past (P : Int → Bool) (s : List UInt8) (i : Nat) : Nat := upto P s s.length i

/-- The end of a block comment at depth `d`, read from `i`: they nest. -/
def block (s : List UInt8) (d i : Nat) : Nat :=
  if d = 0 then i else if h : i < s.length then
    if ch s i = 47 ∧ ch s (i + 1) = 42 then block s (d + 1) (i + 2)
    else if ch s i = 42 ∧ ch s (i + 1) = 47 then block s (d - 1) (i + 2)
    else block s d (i + 1)
  else i
termination_by s.length - i

/-- The end of a string or name closed by `e`, read from `i` after its opener: the closer doubled stands for itself. -/
def quoted (s : List UInt8) (e : Int) (i : Nat) : Nat :=
  if h : i < s.length then if ch s i = e then if ch s (i + 1) = e then quoted s e (i + 2) else i + 1 else quoted s e (i + 1) else i
termination_by s.length - i

def number (s : List UInt8) (p : Nat) : Nat :=
  let p := past isDigit s p
  let p := if ch s p = 46 ∧ ch s (p + 1) ≠ 46 then past isDigit s (p + 1) else p
  if ch s p = 101 ∨ ch s p = 69 then
    let e := if ch s (p + 1) = 43 ∨ ch s (p + 1) = 45 then p + 2 else p + 1
    if isDigit (ch s e) then past isDigit s e else p
  else p

inductive Kind | space | word | ident | var | string | number | op | punct | comment
  deriving DecidableEq, Repr

/-- The operators of two bytes. -/
def two (c d : Int) : Bool :=
  (d = 61 && (c = 60 || c = 62 || c = 33 || c = 43 || c = 45 || c = 42 || c = 47 || c = 37 || c = 38 || c = 124 || c = 94)) || ((c = 60 || c = 62) && d = c) || (c = 60 && d = 62)
    || (c = 33 && (d = 60 || d = 62)) || (c = 58 && d = 58) || (c = 124 && d = 124)

/-- The token at `p`: its kind and its end. -/
def token (s : List UInt8) (p : Nat) : Kind × Nat :=
  let c := ch s p; let d := ch s (p + 1)
  if c < 0 then (.space, p)
  else if isSpace c then (.space, past isSpace s (p + 1))
  else if c = 45 ∧ d = 45 then (.comment, past inLine s (p + 1))
  else if c = 47 ∧ d = 42 then (.comment, block s 1 (p + 2))
  else if (c = 78 ∨ c = 110) ∧ d = 39 then (.string, quoted s 39 (p + 2))
  else if c = 39 then (.string, quoted s 39 (p + 1))
  else if c = 34 then (.ident, quoted s 34 (p + 1))
  else if c = 91 then (.ident, quoted s 93 (p + 1))
  else if isDigit c ∨ (c = 46 ∧ isDigit d) then (.number, if c = 48 ∧ (d = 120 ∨ d = 88) then past isHex s (p + 2) else number s p)
  else if c = 64 ∨ c = 35 then (.var, past isId s (p + 1))
  else if isId c then (.word, past isId s (p + 1))
  else if c = 44 ∨ c = 40 ∨ c = 41 ∨ c = 59 ∨ c = 46 then (.punct, p + 1)
  else (.op, if two c d then p + 2 else p + 1)

/-- The newlines in [i, e). -/
def lines (s : List UInt8) (i e : Nat) : Nat := if i < e then (if ch s i = 10 then 1 else 0) + lines s (i + 1) e else 0
termination_by e - i

/-! ## GO lines -/

def isBlank (c : Int) : Bool := c = 32 || c = 9 || c = 13
def isEol (c : Int) : Bool := c = 10 || c = 13

/-- The number its digits write; one of 9.2 billion billion or more is the largest C `long`. -/
def num (l : List UInt8) : Nat := l.foldl (fun n c => if n > (2 ^ 63 - 10) / 10 then 2 ^ 63 - 1 else n * 10 + (c.toNat - 48)) 0

/-- What the rest of a line after GO, at `p` in a text read to `z`, makes of it. -/
inductive Go
  | sql                       /- no separator: GOX, GO; -/
  | refused                   /- sqlcmd stops there: GO x, GO 2; -/
  | cut (count e : Nat)       /- a separator: the batch before it runs `count` times, the next starts at `e` -/
  deriving DecidableEq

/-- sqlcmd's own syntax: $ ! [ " ' ( : / -/
def own : List Int := [36, 33, 91, 34, 39, 40, 58, 47]

def goLine (s : List UInt8) (p z : Nat) : Go :=
  let c := if p < z then ch s p else 10
  let d := if p + 1 < z then ch s (p + 1) else 10
  if ¬ (c = 45 ∧ d = 45) ∧ c ≠ 10 ∧ c ≠ 45 ∧ ¬ isBlank c then if c ∈ own then .refused else .sql
  else
    let p1 := upto isBlank s z p
    let p2 := upto isDigit s z p1
    let p3 := upto isBlank s z p2
    let p4 := if p3 + 1 < z ∧ ch s p3 = 45 ∧ ch s (p3 + 1) = 45 then upto (fun c => c ≠ 10) s z p3 else p3
    if p4 < z ∧ ch s p4 ≠ 10 then .refused
    else .cut (if p1 = p2 then 1 else num ((s.drop p1).take (min 24 (p2 - p1)))) (if p4 < z then p4 + 1 else z)

/-! ## Batches -/

structure Batch where
  a : Nat
  z : Nat
  count : Nat
  deriving DecidableEq, Repr

/-- The batch [a, z), unless it is of empty lines only. -/
def part (s : List UInt8) (a z n : Nat) : List Batch := if upto isEol s z a = z then [] else [⟨a, z, n⟩]

/-- `p` without the blanks before it, but not before `a`. -/
def back (s : List UInt8) (a : Nat) : Nat → Nat
  | 0 => 0
  | p + 1 => if a < p + 1 ∧ isBlank (ch s p) then back s a p else p + 1

/-- "GO" at `p`, in a token that ends at `e`: the whole token, or GO$. -/
def isGo (s : List UInt8) (p e : Nat) : Prop :=
  p + 2 ≤ e ∧ (ch s p = 103 ∨ ch s p = 71) ∧ (ch s (p + 1) = 111 ∨ ch s (p + 1) = 79) ∧ (e = p + 2 ∨ ch s (p + 2) = 36)
instance (s p e) : Decidable (isGo s p e) := by unfold isGo; infer_instance

/-- From the token at `p` on: the batches, the first from `a`, and the line of a GO that is refused, or 0.  `lead`: only blanks and block comments so far on this line, number `line`. -/
def split (s : List UInt8) (z p a line : Nat) (lead : Bool) : List Batch × Nat :=
  if p < z then
    let k := (token s p).1
    let e := min (token s p).2 z
    let r := if lead ∧ k = .word ∧ isGo s p e then goLine s (p + 2) z else .sql
    match r with
    | .refused => ([], line)
    | .cut n g =>
      if _h : p < g ∧ g ≤ z then let r := split s z g g (line + 1) true; (part s a (back s a p) n ++ r.1, r.2) else ([], 0)
    | .sql =>
      let n := lines s p e
      if _h : p < e then split s z e a (line + n) ((k = .space ∨ k = .comment ∧ ch s p = 47) ∧ (lead ∨ 0 < n)) else ([], 0)
  else (part s a z 1, 0)
termination_by z - p

/-- The batches of the text's [a, z), and the line of a GO that sqlcmd refuses, or 0. -/
def batches (s : List UInt8) (a z : Nat) : List Batch × Nat := split s z a a 1 true

/-! # What the user relies on -/

theorem upto_ge (P : Int → Bool) (s : List UInt8) (z i : Nat) : i ≤ upto P s z i := by
  fun_induction upto P s z i <;> omega
theorem upto_le {P : Int → Bool} {s : List UInt8} {z i : Nat} (h : i ≤ z) : upto P s z i ≤ z := by
  fun_induction upto P s z i <;> omega
theorem upto_all {P : Int → Bool} {s : List UInt8} {z i : Nat} : ∀ j, i ≤ j → j < upto P s z i → P (ch s j) := by
  fun_induction upto P s z i with
  | case1 i h hp ih => intro j h1 h2; rcases Nat.eq_or_lt_of_le h1 with rfl | h1; exact hp; exact ih j h1 h2
  | case2 | case3 => intro j h1 h2; omega
theorem upto_end {P : Int → Bool} {s : List UInt8} {z i : Nat} (h : upto P s z i < z) : P (ch s (upto P s z i)) = false := by
  fun_induction upto P s z i with
  | case1 i h1 hp ih => exact ih h
  | case2 i h1 hp => simpa using hp
  | case3 i h1 => omega

theorem block_ge (s : List UInt8) (d i : Nat) : i ≤ block s d i := by fun_induction block s d i <;> omega
theorem block_le {s : List UInt8} {d i : Nat} (h : i ≤ s.length) : block s d i ≤ s.length := by
  fun_induction block s d i with
  | case1 | case5 => exact h
  | case2 _ _ _ _ hc ih | case3 _ _ _ _ _ hc ih => exact ih (by have := ch_lt (s := s) (by rw [hc.2]; decide); omega)
  | case4 _ _ _ _ _ _ ih => exact ih (by omega)
theorem quoted_ge (s : List UInt8) (e : Int) (i : Nat) : i ≤ quoted s e i := by fun_induction quoted s e i <;> omega
theorem quoted_le {s : List UInt8} {e : Int} {i : Nat} (he : 0 ≤ e) (h : i ≤ s.length) : quoted s e i ≤ s.length := by
  fun_induction quoted s e i with
  | case1 _ _ _ hc ih => exact ih (by have := ch_lt (s := s) (by rw [hc]; exact he); omega)
  | case2 | case4 => omega
  | case3 _ _ _ ih => exact ih (by omega)

theorem number_ge (s : List UInt8) (p : Nat) : p ≤ number s p := by
  have h1 := upto_ge isDigit s s.length p
  have h2 := upto_ge isDigit s s.length (upto isDigit s s.length p + 1)
  simp only [number]
  generalize hq : (if ch s (upto isDigit s s.length p) = 46 ∧ ch s (upto isDigit s s.length p + 1) ≠ 46 then upto isDigit s s.length (upto isDigit s s.length p + 1) else upto isDigit s s.length p) = q
  have hq : p ≤ q := by subst hq; split <;> omega
  have key : ∀ e, q + 1 ≤ e → p ≤ if isDigit (ch s e) then past isDigit s e else q := fun e he => by
    split
    · exact Nat.le_trans (by omega) (upto_ge _ _ _ _)
    · exact hq
  split
  · exact key _ (by split <;> omega)
  · exact hq
theorem number_le {s : List UInt8} {p : Nat} (h : p ≤ s.length) : number s p ≤ s.length := by
  have h1 := upto_le (P := isDigit) (s := s) h
  simp only [number]
  generalize hq : (if ch s (upto isDigit s s.length p) = 46 ∧ ch s (upto isDigit s s.length p + 1) ≠ 46 then upto isDigit s s.length (upto isDigit s s.length p + 1) else upto isDigit s s.length p) = q
  have hq : q ≤ s.length := by
    subst hq; split
    · rename_i hc; exact upto_le (by have := ch_lt (s := s) (by rw [hc.1]; decide); omega)
    · exact h1
  have key : ∀ e, (if isDigit (ch s e) then past isDigit s e else q) ≤ s.length := fun e => by
    split
    · rename_i hd
      exact upto_le (by have := ch_lt (s := s) (i := e) (by simp [isDigit] at hd; omega); omega)
    · exact hq
  split
  · exact key _
  · exact hq

theorem number_gt {s : List UInt8} {p : Nat} (h : isDigit (ch s p) ∨ ch s p = 46 ∧ isDigit (ch s (p + 1))) : p < number s p := by
  have hl : p < s.length := ch_lt (by rcases h with h | h; · simp [isDigit] at h; omega
                                      · rw [h.1]; decide)
  have hq : p < if ch s (upto isDigit s s.length p) = 46 ∧ ch s (upto isDigit s s.length p + 1) ≠ 46 then upto isDigit s s.length (upto isDigit s s.length p + 1) else upto isDigit s s.length p := by
    have h1 := upto_ge isDigit s s.length p
    have h2 := upto_ge isDigit s s.length (upto isDigit s s.length p + 1)
    by_cases hd : isDigit (ch s p)
    · have : p < upto isDigit s s.length p := by
        rw [upto, ite_eq_left hl, ite_eq_left hd]; exact upto_ge _ _ _ _
      split <;> omega
    · have h := h.resolve_left hd
      have e : upto isDigit s s.length p = p := by rw [upto, ite_eq_left hl, ite_eq_right hd]
      rw [e]; rw [e] at h2
      rw [ite_eq_left ⟨h.1, fun h' => by rw [h'] at h; exact absurd h.2 (by decide)⟩]; omega
  simp only [number]
  generalize (if ch s (upto isDigit s s.length p) = 46 ∧ ch s (upto isDigit s s.length p + 1) ≠ 46 then upto isDigit s s.length (upto isDigit s s.length p + 1) else upto isDigit s s.length p) = q at *
  have key : ∀ e, q + 1 ≤ e → p < if isDigit (ch s e) then past isDigit s e else q := fun e he => by
    split
    · exact Nat.lt_of_lt_of_le (by omega) (upto_ge _ _ _ _)
    · exact hq
  split
  · exact key _ (by split <;> omega)
  · exact hq

/-- Each token is at least a byte, and ends in the text. -/
theorem token_gt {s : List UInt8} {p : Nat} (h : p < s.length) : p < (token s p).2 := by
  have h0 := ch_nn h
  have u := fun P => upto_ge P s s.length (p + 1)
  have u2 := fun P => upto_ge P s s.length (p + 2)
  have b := block_ge s 1 (p + 2)
  have q := fun e => quoted_ge s e (p + 1)
  have q2 := quoted_ge s 39 (p + 2)
  simp only [token]
  split; · omega
  split; · exact u _
  split; · exact u _
  split; · show p < block _ _ _; omega
  split; · show p < quoted _ _ _; omega
  split; · exact q _
  split; · exact q _
  split; · exact q _
  split
  · rename_i hd; show p < ite _ _ _
    split; · exact Nat.lt_of_lt_of_le (by omega) (u2 _)
    · exact number_gt hd
  split; · exact u _
  split; · exact u _
  split; · show p < p + 1; omega
  · show p < ite _ _ _; split <;> omega
theorem token_le {s : List UInt8} {p : Nat} (h : p ≤ s.length) : (token s p).2 ≤ s.length := by
  simp only [token]
  split; · exact h
  rename_i hc
  have hl := ch_lt (s := s) (i := p) (by omega)
  have h2 : ∀ c, ch s (p + 1) = c → 0 ≤ c → p + 2 ≤ s.length := fun c hc h0 => ch_lt (by rw [hc]; exact h0)
  split; · exact upto_le hl
  split; · exact upto_le hl
  split; · rename_i hd; exact block_le (h2 _ hd.2 (by decide))
  split; · rename_i hd; exact quoted_le (by decide) (h2 _ hd.2 (by decide))
  split; · exact quoted_le (by decide) hl
  split; · exact quoted_le (by decide) hl
  split; · exact quoted_le (by decide) hl
  split
  · show ite _ _ _ ≤ _
    split
    · rename_i hd; exact upto_le (by rcases hd.2 with hd | hd <;> exact h2 _ hd (by decide))
    · exact number_le h
  split; · exact upto_le hl
  split; · exact upto_le hl
  split; · exact hl
  · show ite _ _ _ ≤ _; split
    · rename_i hd; refine h2 (ch s (p + 1)) rfl ?_
      simp [two] at hd; omega
    · exact hl

/-! ## Strings and comments, byte by byte -/

/-- Where a byte of the text stands: in the code, in a line comment, in a block comment at a depth, or in a string or name that this byte closes. -/
inductive Mode | code | line | block (d : Nat) | quote (e : Int)
  deriving DecidableEq

/-- Reading on from byte `i`, which stands in `m`, to byte `p`: where `p` stands, and whether its line holds only blanks and block comments before it (`b`: so far). -/
def scan (s : List UInt8) (i : Nat) (m : Mode) (b : Bool) (p : Nat) : Mode × Bool :=
  if p ≤ i then (m, b) else
  let c := ch s i; let d := ch s (i + 1); let b' := b || c = 10
  match m with
  | .code =>
    if c = 45 ∧ d = 45 then scan s (i + 2) .line false p
    else if c = 47 ∧ d = 42 then scan s (i + 2) (.block 1) b p
    else if c = 39 ∨ c = 34 then scan s (i + 1) (.quote c) false p
    else if c = 91 then scan s (i + 1) (.quote 93) false p
    else scan s (i + 1) .code (b' && isSpace c) p
  | .line => if c = 10 ∨ c = 13 then scan s (i + 1) .code b' p else scan s (i + 1) .line b' p
  | .block n =>
    if c = 47 ∧ d = 42 then scan s (i + 2) (.block (n + 1)) b p
    else if c = 42 ∧ d = 47 then scan s (i + 2) (if n ≤ 1 then .code else .block (n - 1)) b p
    else scan s (i + 1) (.block n) b' p
  | .quote e => if c = e then if d = e then scan s (i + 2) (.quote e) false p else scan s (i + 1) .code false p else scan s (i + 1) (.quote e) false p
termination_by p - i

theorem scan_stop {s : List UInt8} {i p : Nat} {m : Mode} {b : Bool} (h : p ≤ i) : scan s i m b p = (m, b) := by rw [scan.eq_def, ite_eq_left h]

/-- A byte that opens nothing. -/
def Plain (s : List UInt8) (i : Nat) : Prop := ¬ (ch s i = 45 ∧ ch s (i + 1) = 45) ∧ ¬ (ch s i = 47 ∧ ch s (i + 1) = 42) ∧ ch s i ≠ 39 ∧ ch s i ≠ 34 ∧ ch s i ≠ 91

theorem scan_plain {s : List UInt8} {i p : Nat} {b : Bool} (h : Plain s i) (hp : i < p) :
    scan s i .code b p = scan s (i + 1) .code ((b || ch s i = 10) && isSpace (ch s i)) p := by
  obtain ⟨h1, h2, h3, h4, h5⟩ := h
  rw [scan.eq_def s i, ite_eq_right (show ¬ p ≤ i by omega)]
  simp only [ite_eq_right h1, ite_eq_right h2, ite_eq_right (show ¬ (ch s i = 39 ∨ ch s i = 34) from fun h => h.elim h3 h4), ite_eq_right h5]

/-- A run of bytes that are no blanks and open nothing. -/
theorem scan_run {s : List UInt8} {i j p : Nat} {b : Bool} (h : ∀ k, i ≤ k → k < j → Plain s k ∧ isSpace (ch s k) = false) (hi : i < j) (hp : j ≤ p) :
    scan s i .code b p = scan s j .code false p := by
  generalize hn : j - i = n
  induction n generalizing i b with
  | zero => omega
  | succ n ih =>
    have h0 := h i (Nat.le_refl _) hi
    rw [scan_plain h0.1 (by omega), h0.2, Bool.and_false]
    rcases Nat.eq_or_lt_of_le (show i + 1 ≤ j from hi) with rfl | hi'
    · rfl
    · exact ih (fun k hk => h k (by omega)) hi' (by omega)

theorem plain_of {s : List UInt8} {i : Nat} (h : ch s i ∉ [45, 47, 39, 34, 91]) : Plain s i := by
  simp only [List.mem_cons, List.not_mem_nil, or_false, not_or] at h
  exact ⟨fun h' => h.1 h'.1, fun h' => h.2.1 h'.1, h.2.2.1, h.2.2.2.1, h.2.2.2.2⟩

theorem space_plain {s : List UInt8} {i : Nat} (h : isSpace (ch s i) = true) : Plain s i := plain_of (by
  simp only [isSpace, Bool.or_eq_true, decide_eq_true_eq] at h
  rcases h with ((((h | h) | h) | h) | h) | h <;> (rw [h]; decide))

theorem id_plain {s : List UInt8} {i : Nat} (h : isId (ch s i) = true) : Plain s i ∧ isSpace (ch s i) = false := by
  refine ⟨plain_of fun hm => ?_, ?_⟩
  · simp only [List.mem_cons, List.not_mem_nil, or_false] at hm
    rcases hm with hm | hm | hm | hm | hm <;> (rw [hm] at h; exact absurd h (by decide))
  · revert h; generalize ch s i = c; simp [isId, isDigit, isSpace]; omega
theorem digit_id {c : Int} (h : isDigit c = true) : isId c = true := by simp [isId, h]
theorem hex_id {c : Int} (h : isHex c = true) : isId c = true := by
  revert h; simp [isId, isHex, isDigit]; omega

theorem scan_space {s : List UInt8} {i p : Nat} {b : Bool} (hp : upto isSpace s s.length i ≤ p) :
    scan s i .code b p = scan s (upto isSpace s s.length i) .code (b || 0 < lines s i (upto isSpace s s.length i)) p := by
  generalize hl : s.length = l at *
  fun_induction upto isSpace s l i generalizing b with
  | case1 i h hs ih =>
    have hg := upto_ge isSpace s l (i + 1)
    have h1 : Plain s i := space_plain hs
    rw [scan_plain h1 (by omega), ih hp, hs, Bool.and_true, lines.eq_def s i, ite_eq_left (show i < _ by omega)]
    congr 1
    by_cases h10 : ch s i = 10 <;> simp [h10] <;> omega
  | case2 i h hs | case3 i h => rw [lines, ite_eq_right (by omega)]; simp

theorem scan_line {s : List UInt8} {i p : Nat} {b : Bool} (hp : upto inLine s s.length i < p) (hl : upto inLine s s.length i < s.length) :
    scan s i .line b p = scan s (upto inLine s s.length i) .code b p := by
  generalize hn : s.length = l at *
  fun_induction upto inLine s l i with
  | case1 i h hs ih =>
    have hg := upto_ge inLine s l (i + 1)
    have h1 : ch s i ≠ 10 ∧ ch s i ≠ 13 := by simpa [inLine] using hs
    rw [scan.eq_def s i, ite_eq_right (show ¬ p ≤ i by omega)]
    simp only [ite_eq_right (show ¬ (ch s i = 10 ∨ ch s i = 13) by omega), show (decide (ch s i = 10)) = false by simpa using h1.1, Bool.or_false]
    exact ih hp hl
  | case2 i h hs =>
    have h1 : ch s i = 10 ∨ ch s i = 13 := by simp [inLine] at hs; omega
    rw [scan.eq_def s i, ite_eq_right (show ¬ p ≤ i by omega)]
    simp only [ite_eq_left h1]
    rw [scan_plain (plain_of (by simp; omega)) hp]
    congr 1
    rcases h1 with h1 | h1 <;> simp [h1, isSpace]
  | case3 i h => omega

theorem scan_block {s : List UInt8} {d i p : Nat} {b : Bool} (hd : d ≠ 0) (hp : block s d i ≤ p) (hl : block s d i < s.length) :
    scan s i (.block d) b p = scan s (block s d i) .code (b || 0 < lines s i (block s d i)) p := by
  fun_induction block s d i generalizing b with
  | case1 => exact absurd rfl hd
  | case2 d i h0 h hc ih =>
    have hg := block_ge s (d + 1) (i + 2)
    rw [scan.eq_def s i, ite_eq_right (show ¬ p ≤ i by omega)]
    simp only [ite_eq_left hc]
    rw [ih (by omega) hp hl, lines.eq_def s i, ite_eq_left (show i < _ by omega), lines.eq_def s (i + 1), ite_eq_left (show i + 1 < _ by omega)]
    simp [hc.1, hc.2]
  | case3 d i h0 h hn hc ih =>
    have hg := block_ge s (d - 1) (i + 2)
    have hL : lines s i (block s (d - 1) (i + 2)) = lines s (i + 2) (block s (d - 1) (i + 2)) := by
      rw [lines.eq_def s i, ite_eq_left (show i < _ by omega), lines.eq_def s (i + 1), ite_eq_left (show i + 1 < _ by omega)]; simp [hc.1, hc.2]
    rw [scan.eq_def s i, ite_eq_right (show ¬ p ≤ i by omega)]
    simp only [ite_eq_right hn, ite_eq_left hc]
    rw [hL]
    by_cases h1 : d ≤ 1
    · obtain rfl : d = 1 := by omega
      have e : block s (1 - 1) (i + 2) = i + 2 := by rw [show 1 - 1 = 0 from rfl, block, ite_eq_left rfl]
      rw [e, ite_eq_left (show (1 : Nat) ≤ 1 from Nat.le_refl _), lines.eq_def s (i + 2), ite_eq_right (show ¬ i + 2 < i + 2 by omega)]; simp
    · rw [ite_eq_right h1]; exact ih (by omega) hp hl
  | case4 d i h0 h hn hm ih =>
    have hg := block_ge s d (i + 1)
    rw [scan.eq_def s i, ite_eq_right (show ¬ p ≤ i by omega)]
    simp only [ite_eq_right hn, ite_eq_right hm]
    rw [ih hd hp hl, lines.eq_def s i, ite_eq_left (show i < _ by omega)]
    congr 1
    by_cases h10 : ch s i = 10 <;> simp [h10] <;> omega
  | case5 d i h0 h => omega

theorem scan_quoted {s : List UInt8} {e : Int} {i p : Nat} (hp : quoted s e i ≤ p) (hl : quoted s e i < s.length) :
    scan s i (.quote e) false p = scan s (quoted s e i) .code false p := by
  fun_induction quoted s e i with
  | case1 i h hc hd ih =>
    have hg := quoted_ge s e (i + 2)
    rw [scan.eq_def s i, ite_eq_right (show ¬ p ≤ i by omega)]
    simp only [ite_eq_left hc, ite_eq_left hd]; exact ih hp hl
  | case2 i h hc hd =>
    rw [scan.eq_def s i, ite_eq_right (show ¬ p ≤ i by omega)]
    simp only [ite_eq_left hc, ite_eq_right hd]
  | case3 i h hc ih =>
    have hg := quoted_ge s e (i + 1)
    rw [scan.eq_def s i, ite_eq_right (show ¬ p ≤ i by omega)]
    simp only [ite_eq_right hc]; exact ih hp hl
  | case4 i h => omega

/-- The bytes of a number: none opens anything. -/
theorem number_plain {s : List UInt8} {p k : Nat} (h1 : p ≤ k) (h2 : k < number s p) : Plain s k ∧ isSpace (ch s k) = false := by
  have dig : ∀ i j, i ≤ k → k < upto isDigit s j i → Plain s k ∧ isSpace (ch s k) = false := fun i j h h' => id_plain (digit_id (upto_all k h h'))
  simp only [number] at h2
  have dot : ch s k = 46 → Plain s k ∧ isSpace (ch s k) = false := fun h => ⟨plain_of (by rw [h]; decide), by rw [h]; decide⟩
  have first : k < (if ch s (upto isDigit s s.length p) = 46 ∧ ch s (upto isDigit s s.length p + 1) ≠ 46 then upto isDigit s s.length (upto isDigit s s.length p + 1) else upto isDigit s s.length p) →
      Plain s k ∧ isSpace (ch s k) = false := by
    intro h
    split at h
    · rename_i hc
      by_cases ha : k < upto isDigit s s.length p; · exact dig _ _ h1 ha
      by_cases hb : k = upto isDigit s s.length p; · exact dot (hb ▸ hc.1)
      exact dig _ _ (by omega) h
    · exact dig _ _ h1 h
  generalize (if ch s (upto isDigit s s.length p) = 46 ∧ ch s (upto isDigit s s.length p + 1) ≠ 46 then upto isDigit s s.length (upto isDigit s s.length p + 1) else upto isDigit s s.length p) = q at *
  by_cases hq : k < q; · exact first hq
  split at h2
  · rename_i he
    have exp : ∀ e, isDigit (ch s e) = true → (k = q ∨ (k = q + 1 ∧ (ch s k = 43 ∨ ch s k = 45) ∧ e = k + 1) ∨ e ≤ k) → k < past isDigit s e → Plain s k ∧ isSpace (ch s k) = false := by
      intro e hd hk h
      rcases hk with rfl | ⟨-, hk, rfl⟩ | hk
      · rcases he with he | he <;> exact ⟨plain_of (by rw [he]; decide), by rw [he]; decide⟩
      · have : ch s (k + 1) ≠ 45 ∧ ch s (k + 1) ≠ 42 := by constructor <;> (intro h'; rw [h'] at hd; exact absurd hd (by decide))
        exact ⟨⟨fun h => this.1 h.2, fun h => this.2 h.2, by omega, by omega, by omega⟩, by rcases hk with hk | hk <;> (rw [hk]; decide)⟩
      · exact dig _ _ hk h
    generalize hE : (if ch s (q + 1) = 43 ∨ ch s (q + 1) = 45 then q + 2 else q + 1) = E at h2
    split at h2
    · rename_i hd
      refine exp _ hd ?_ h2
      subst hE
      split
      · rename_i hs
        by_cases h3 : k = q; · exact .inl h3
        by_cases h4 : k = q + 1; · subst h4; exact .inr (.inl ⟨rfl, hs, rfl⟩)
        exact .inr (.inr (by omega))
      · omega
    · exact absurd h2 hq
  · exact absurd h2 hq

/-- Whether only blanks and block comments stay before the next token on its line. -/
def next (s : List UInt8) (p : Nat) (b : Bool) : Bool :=
  decide ((token s p).1 = .space ∨ (token s p).1 = .comment ∧ ch s p = 47) && (b || 0 < lines s p (token s p).2)

/-- **The lexer's tokens begin in the code**: to read a token is to read its bytes, and behind it we are in the code again. -/
theorem scan_token {s : List UInt8} {p q : Nat} {b : Bool} (hp : p < s.length) (hq : (token s p).2 ≤ q) (hl : q < s.length) (hn : (token s p).2 < q ∨ inLine (ch s q) = true) :
    scan s p .code b q = scan s (token s p).2 .code (next s p b) q := by
  have h0 := ch_nn hp
  have run : ∀ e, (∀ k, p ≤ k → k < e → Plain s k ∧ isSpace (ch s k) = false) → p < e → e ≤ q → scan s p .code b q = scan s e .code false q := fun e h h1 h2 => scan_run h h1 h2
  have ids : ∀ P : Int → Bool, (∀ c, P c = true → isId c = true) → ∀ i, p < i → (∀ k, p ≤ k → k < i → Plain s k ∧ isSpace (ch s k) = false) → past P s i ≤ q → scan s p .code b q = scan s (past P s i) .code false q :=
    fun P hP i hi hk h => run _ (fun k h1 h2 => if h3 : k < i then hk k h1 h3 else id_plain (hP _ (upto_all k (by omega) h2))) (Nat.lt_of_lt_of_le hi (upto_ge _ _ _ _)) h
  have one : ∀ k, Plain s p ∧ isSpace (ch s p) = false → p ≤ k → k < p + 1 → Plain s k ∧ isSpace (ch s k) = false := fun k h h1 h2 => by
    obtain rfl : k = p := by omega
    exact h
  have stop : ¬ q ≤ p := by have := token_gt hp; omega
  revert hq hn
  unfold next
  simp only [token]
  split; · omega
  split
  · rename_i hs; intro hq _
    have e : upto isSpace s s.length p = upto isSpace s s.length (p + 1) := by rw [upto, ite_eq_left hp, ite_eq_left hs]
    rw [scan_space (by rw [e]; exact hq), e]; simp
  rename_i hs
  split
  · rename_i hc; intro hq hn
    have hq : past inLine s (p + 1) ≤ q := hq
    have hq : past inLine s (p + 1) < q := hn.elim id fun hn => Nat.lt_of_le_of_ne hq fun h => by
      subst h; rw [upto_end hl] at hn; cases hn
    have e : past inLine s (p + 1) = past inLine s (p + 2) := by rw [past, upto, ite_eq_left (ch_lt (by rw [hc.2]; decide)), ite_eq_left (by rw [hc.2]; decide)]
    rw [scan.eq_def s p, ite_eq_right stop]; simp only [ite_eq_left hc]
    rw [e] at hq ⊢
    rw [scan_line hq (Nat.lt_trans hq hl)]; simp [hc.1]
  rename_i hn1
  split
  · rename_i hc; intro hq _
    have hq : block s 1 (p + 2) ≤ q := hq
    have hg := block_ge s 1 (p + 2)
    rw [scan.eq_def s p, ite_eq_right stop]; simp only [ite_eq_right hn1, ite_eq_left hc]
    rw [scan_block (by decide) hq (Nat.lt_of_le_of_lt hq hl), lines.eq_def s p, ite_eq_left (show p < _ by omega), lines.eq_def s (p + 1), ite_eq_left (show p + 1 < _ by omega)]
    simp [hc.1, hc.2]
  rename_i hn2
  have str : ∀ i, ch s i = 39 ∨ ch s i = 34 → ∀ b, quoted s (ch s i) (i + 1) ≤ q → scan s i .code b q = scan s (quoted s (ch s i) (i + 1)) .code false q := fun i hc b hq => by
    have hg := quoted_ge s (ch s i) (i + 1)
    rw [scan.eq_def s i, ite_eq_right (show ¬ q ≤ i by omega)]
    simp only [ite_eq_right (show ¬ (ch s i = 45 ∧ ch s (i + 1) = 45) by omega), ite_eq_right (show ¬ (ch s i = 47 ∧ ch s (i + 1) = 42) by omega), ite_eq_left hc]
    exact scan_quoted hq (Nat.lt_of_le_of_lt hq hl)
  split
  · rename_i hc; intro hq _
    have hq : quoted s 39 (p + 2) ≤ q := hq
    have hg := quoted_ge s 39 (p + 2)
    rw [scan_plain (plain_of (by rcases hc.1 with h | h <;> (rw [h]; decide))) (by omega)]
    have := str (p + 1) (.inl hc.2) ((b || decide (ch s p = 10)) && isSpace (ch s p)) (by rw [hc.2]; exact hq)
    rw [hc.2] at this; rw [this]; simp
  split
  · rename_i hc; intro hq _
    have := str p (.inl hc) b (by rw [hc]; exact hq)
    rw [hc] at this; rw [this]; simp
  split
  · rename_i hc; intro hq _
    have := str p (.inr hc) b (by rw [hc]; exact hq)
    rw [hc] at this; rw [this]; simp
  split
  · rename_i hc; intro hq _
    have hq : quoted s 93 (p + 1) ≤ q := hq
    rw [scan.eq_def s p, ite_eq_right stop]
    simp only [ite_eq_right hn1, ite_eq_right hn2, ite_eq_right (show ¬ (ch s p = 39 ∨ ch s p = 34) by omega), ite_eq_left hc]
    rw [scan_quoted hq (Nat.lt_of_le_of_lt hq hl)]; simp
  rename_i n39 n34 n91
  have pl : Plain s p ∧ isSpace (ch s p) = false := ⟨⟨hn1, hn2, n39, n34, n91⟩, by simpa using hs⟩
  split
  · rename_i hd
    split
    · rename_i hx; intro hq _
      refine (ids isHex (fun _ => hex_id) (p + 2) (by omega) (fun k h1 h2 => ?_) hq).trans (by simp)
      rcases Nat.eq_or_lt_of_le h1 with rfl | h1; · exact pl
      obtain rfl : k = p + 1 := by omega
      rcases hx.2 with h | h <;> exact ⟨plain_of (by rw [h]; decide), by rw [h]; decide⟩
    · intro hq _
      exact (run _ (fun k h1 h2 => number_plain h1 h2) (number_gt hd) hq).trans (by simp)
  split
  · intro hq _; exact (ids isId (fun _ h => h) (p + 1) (by omega) (fun k => one k pl) hq).trans (by simp)
  split
  · intro hq _; exact (ids isId (fun _ h => h) (p + 1) (by omega) (fun k => one k pl) hq).trans (by simp)
  split
  · intro hq _; exact (run (p + 1) (fun k => one k pl) (by omega) hq).trans (by simp)
  · split
    · rename_i ht; intro hq _
      refine (run (p + 2) (fun k h1 h2 => ?_) (by omega) hq).trans (by simp)
      rcases Nat.eq_or_lt_of_le h1 with rfl | h1; · exact pl
      obtain rfl : k = p + 1 := by omega
      have : ch s (p + 1) ∈ [61, 60, 62, 58, 124] := by simp [two] at ht; simp; omega
      simp only [List.mem_cons, List.not_mem_nil, or_false] at this
      rcases this with h | h | h | h | h <;> exact ⟨plain_of (by rw [h]; decide), by rw [h]; decide⟩
    · intro hq _; exact (run (p + 1) (fun k => one k pl) (by omega) hq).trans (by simp)

/-- Inside a token nothing starts: a later byte of it is a blank or a comment's last, or stands in a string, a name or a comment, or has more than blanks before it. -/
theorem token_in {s : List UInt8} {p q : Nat} {b : Bool} (hp : p < q) (hq : q < (token s p).2) (hl : p < s.length) (h : scan s p .code b q = (.code, true)) : isSpace (ch s q) = true ∨ ch s q = 47 := by
  have h0 := ch_nn hl
  have line : ∀ i b, q ≤ upto inLine s s.length i → scan s i .line b q ≠ (.code, true) := by
    intro i; generalize hn : q - i = n
    induction n generalizing i with
    | zero => intro b _; rw [scan_stop (by omega)]; simp
    | succ n ih =>
      intro b hi
      have hc : i < s.length ∧ inLine (ch s i) = true := by
        rw [upto] at hi; split at hi
        · split at hi
          · exact ⟨by assumption, by assumption⟩
          · omega
        · omega
      rw [upto, ite_eq_left hc.1, ite_eq_left hc.2] at hi
      have h1 : ch s i ≠ 10 ∧ ch s i ≠ 13 := by simpa [inLine] using hc.2
      rw [scan.eq_def s i, ite_eq_right (show ¬ q ≤ i by omega)]
      simp only [ite_eq_right (show ¬ (ch s i = 10 ∨ ch s i = 13) by omega)]
      exact ih (i + 1) (by omega) _ hi
  have blk : ∀ d i b, d ≠ 0 → q < block s d i → scan s i (.block d) b q = (.code, true) → ch s q = 47 := by
    intro d i b hd hi
    by_cases hqi : q ≤ i; · rw [scan_stop hqi]; simp
    fun_induction block s d i generalizing b with
    | case1 => exact absurd rfl hd
    | case2 d i h0 h hc ih =>
      rw [scan.eq_def s i, ite_eq_right hqi]; simp only [ite_eq_left hc]
      by_cases h2 : q ≤ i + 2; · rw [scan_stop h2]; simp
      exact ih b (by omega) hi h2
    | case3 d i h0 h hn hc ih =>
      rw [scan.eq_def s i, ite_eq_right hqi]; simp only [ite_eq_right hn, ite_eq_left hc]
      by_cases h1 : d ≤ 1
      · obtain rfl : d = 1 := by omega
        rw [show 1 - 1 = 0 from rfl, block, ite_eq_left rfl] at hi
        intro _; rw [show q = i + 1 by omega]; exact hc.2
      · rw [ite_eq_right h1]
        by_cases h2 : q ≤ i + 2; · rw [scan_stop h2]; simp
        exact ih b (by omega) hi h2
    | case4 d i h0 h hn hm ih =>
      rw [scan.eq_def s i, ite_eq_right hqi]; simp only [ite_eq_right hn, ite_eq_right hm]
      by_cases h2 : q ≤ i + 1; · rw [scan_stop h2]; simp
      exact ih _ hd hi h2
    | case5 d i h0 h => omega
  have quo : ∀ e i, q < quoted s e i → scan s i (.quote e) false q ≠ (.code, true) := by
    intro e i hi
    by_cases hqi : q ≤ i; · rw [scan_stop hqi]; simp
    fun_induction quoted s e i with
    | case1 i h hc hd ih =>
      rw [scan.eq_def s i, ite_eq_right hqi]; simp only [ite_eq_left hc, ite_eq_left hd]
      by_cases h2 : q ≤ i + 2; · rw [scan_stop h2]; simp
      exact ih hi h2
    | case2 i h hc hd => omega
    | case3 i h hc ih =>
      rw [scan.eq_def s i, ite_eq_right hqi]; simp only [ite_eq_right hc]
      by_cases h2 : q ≤ i + 1; · rw [scan_stop h2]; simp
      exact ih hi h2
    | case4 i h => omega
  have run : (∀ k, p ≤ k → k < q → Plain s k ∧ isSpace (ch s k) = false) → False := fun h1 => by
    rw [scan_run h1 hp (Nat.le_refl _), scan_stop (Nat.le_refl _)] at h; simp at h
  have ids : ∀ P : Int → Bool, (∀ c, P c = true → isId c = true) → ∀ i, (∀ k, p ≤ k → k < i → Plain s k ∧ isSpace (ch s k) = false) → q < past P s i → False := fun P hP i hk h =>
    run fun k h1 h2 => if h3 : k < i then hk k h1 h3 else id_plain (hP _ (upto_all k (by omega) (Nat.lt_trans h2 h)))
  have one : ∀ k, Plain s p ∧ isSpace (ch s p) = false → p ≤ k → k < p + 1 → Plain s k ∧ isSpace (ch s k) = false := fun k h h1 h2 => by
    obtain rfl : k = p := by omega
    exact h
  have stop : ¬ q ≤ p := by omega
  have str : ∀ i b, i < q → ch s i = 39 ∨ ch s i = 34 → q < quoted s (ch s i) (i + 1) → scan s i .code b q ≠ (.code, true) := fun i b hi hc hq => by
    rw [scan.eq_def s i, ite_eq_right (show ¬ q ≤ i by omega)]
    simp only [ite_eq_right (show ¬ (ch s i = 45 ∧ ch s (i + 1) = 45) by omega), ite_eq_right (show ¬ (ch s i = 47 ∧ ch s (i + 1) = 42) by omega), ite_eq_left hc]
    exact quo _ _ hq
  revert hq
  simp only [token]
  split; · omega
  split
  · intro hq; exact .inl (upto_all q hp hq)
  rename_i hs
  split
  · rename_i hc; intro hq
    have e : past inLine s (p + 1) = past inLine s (p + 2) := by rw [past, upto, ite_eq_left (ch_lt (by rw [hc.2]; decide)), ite_eq_left (by rw [hc.2]; decide)]
    have hq : q < past inLine s (p + 1) := hq
    rw [e] at hq
    rw [scan.eq_def s p, ite_eq_right stop] at h; simp only [ite_eq_left hc] at h
    exact (line _ _ (Nat.le_of_lt hq) h).elim
  rename_i hn1
  split
  · rename_i hc; intro hq
    rw [scan.eq_def s p, ite_eq_right stop] at h; simp only [ite_eq_right hn1, ite_eq_left hc] at h
    exact .inr (blk _ _ _ (by decide) hq h)
  rename_i hn2
  split
  · rename_i hc; intro hq
    rw [scan_plain (plain_of (by rcases hc.1 with h | h <;> (rw [h]; decide))) hp] at h
    rcases Nat.eq_or_lt_of_le (show p + 1 ≤ q from hp) with rfl | h2
    · rw [scan_stop (Nat.le_refl _)] at h; rcases hc.1 with h' | h' <;> rw [h'] at h <;> simp [isSpace] at h
    · exact (str (p + 1) _ h2 (.inl hc.2) (by rw [hc.2]; exact hq) h).elim
  split
  · rename_i hc; intro hq; exact (str p _ hp (.inl hc) (by rw [hc]; exact hq) h).elim
  split
  · rename_i hc; intro hq; exact (str p _ hp (.inr hc) (by rw [hc]; exact hq) h).elim
  split
  · rename_i hc; intro hq
    rw [scan.eq_def s p, ite_eq_right stop] at h
    simp only [ite_eq_right hn1, ite_eq_right hn2, ite_eq_right (show ¬ (ch s p = 39 ∨ ch s p = 34) by omega), ite_eq_left hc] at h
    exact (quo _ _ hq h).elim
  rename_i n39 n34 n91
  have pl : Plain s p ∧ isSpace (ch s p) = false := ⟨⟨hn1, hn2, n39, n34, n91⟩, by simpa using hs⟩
  have short : q < p + 1 → False := by omega
  split
  · split
    · rename_i hx; intro hq
      refine (ids isHex (fun _ => hex_id) (p + 2) (fun k h1 h2 => ?_) hq).elim
      rcases Nat.eq_or_lt_of_le h1 with rfl | h1; · exact pl
      obtain rfl : k = p + 1 := by omega
      rcases hx.2 with h | h <;> exact ⟨plain_of (by rw [h]; decide), by rw [h]; decide⟩
    · intro hq; exact (run fun k h1 h2 => number_plain h1 (Nat.lt_trans h2 hq)).elim
  split
  · intro hq; exact (ids isId (fun _ h => h) (p + 1) (fun k => one k pl) hq).elim
  split
  · intro hq; exact (ids isId (fun _ h => h) (p + 1) (fun k => one k pl) hq).elim
  split
  · intro hq; exact (short hq).elim
  · intro hq
    have hq : q < (if two (ch s p) (ch s (p + 1)) then p + 2 else p + 1) := hq
    exact (run fun k h1 h2 => one k pl h1 (by split at hq <;> omega)).elim

/-! ## Nothing is lost -/

/-- The bytes of a GO line from `p`, where its GO is, to `e`: "go", blanks, digits, blanks, a line comment, and the newline unless the text read ends there.  `n` is its count. -/
def GoLine (s : List UInt8) (z p n e : Nat) : Prop :=
  (ch s p = 103 ∨ ch s p = 71) ∧ (ch s (p + 1) = 111 ∨ ch s (p + 1) = 79) ∧ goLine s (p + 2) z = .cut n e

/-- **GO is on a line of its own**: read byte by byte from the batch's start `a`, its first letter stands in the code, not in a string, a name or a comment, with only blanks and block comments before it on its line. -/
def Alone (s : List UInt8) (a p : Nat) : Prop := scan s a .code true p = (.code, true)

/-- "GO" at `p`, and the rest of its line makes it a separator, or one that sqlcmd refuses. -/
def Sep (s : List UInt8) (z p : Nat) : Prop := p + 2 ≤ z ∧ (ch s p = 103 ∨ ch s p = 71) ∧ (ch s (p + 1) = 111 ∨ ch s (p + 1) = 79) ∧ goLine s (p + 2) z ≠ .sql

/-- No such line in the batch [a, p). -/
def NoGo (s : List UInt8) (z a p : Nat) : Prop := ∀ q, a ≤ q → q < p → Alone s a q → ¬ Sep s z q

/-- The text from `a`, line `line`, to `z` is the batches `l` with GO lines between them, in order; what is no batch is newlines.  With `bad` not 0, this holds to the GO line
of that number, which sqlcmd refuses.  Each GO line is the first after the one before: no batch has one left in it. -/
inductive Cut (s : List UInt8) (z : Nat) : (a line : Nat) → List Batch → (bad : Nat) → Prop
  | last {a line} : a ≤ z → NoGo s z a z → Cut s z a line (part s a z 1) 0
  | go {a line b p n e l bad} : NoGo s z a p → a ≤ b → b ≤ p → (∀ i, b ≤ i → i < p → isBlank (ch s i)) → GoLine s z p n e → Alone s a p → p + 2 ≤ e → e ≤ z →
      Cut s z e (line + lines s a p + 1) l bad → Cut s z a line (part s a b n ++ l) bad
  | refused {a line p} : NoGo s z a p → a ≤ p → p < z → Alone s a p → goLine s (p + 2) z = .refused → Cut s z a line [] (line + lines s a p)

theorem lines_add (s : List UInt8) {a b c : Nat} (h1 : a ≤ b) (h2 : b ≤ c) : lines s a c = lines s a b + lines s b c := by
  generalize hn : b - a = n
  induction n generalizing a with
  | zero => obtain rfl : a = b := by omega
            rw [lines.eq_def s a a, ite_eq_right (by omega)]; omega
  | succ n ih => rw [lines, ite_eq_left (show a < c by omega), ih (by omega) (by omega), lines.eq_def s a b, ite_eq_left (show a < b by omega)]; omega

theorem back_spec (s : List UInt8) {a p : Nat} (h : a ≤ p) : a ≤ back s a p ∧ back s a p ≤ p ∧ ∀ i, back s a p ≤ i → i < p → isBlank (ch s i) := by
  induction p with
  | zero => exact ⟨by simpa [back] using h, Nat.le_refl _, fun i _ h => by omega⟩
  | succ p ih =>
    rw [back]; split
    · rename_i hc
      obtain ⟨h1, h2, h3⟩ := ih (by omega)
      exact ⟨h1, by omega, fun i hi hp => by rcases Nat.eq_or_lt_of_le (Nat.le_of_lt_succ hp) with rfl | hp; exact hc.2; exact h3 i hi hp⟩
    · exact ⟨h, Nat.le_refl _, fun i _ h => by omega⟩

theorem goLine_cut {s : List UInt8} {p z n e : Nat} (hp : p ≤ z) (h : goLine s p z = .cut n e) : p ≤ e ∧ e ≤ z := by
  simp only [goLine] at h
  generalize (if p < z then ch s p else 10) = c at h
  generalize (if p + 1 < z then ch s (p + 1) else 10) = d at h
  split at h
  · split at h <;> cases h
  have a1 := upto_ge isBlank s z p; have b1 := upto_le (P := isBlank) (s := s) hp
  generalize upto isBlank s z p = p1 at *
  have a2 := upto_ge isDigit s z p1; have b2 := upto_le (P := isDigit) (s := s) b1
  generalize upto isDigit s z p1 = p2 at *
  have a3 := upto_ge isBlank s z p2; have b3 := upto_le (P := isBlank) (s := s) b2
  generalize upto isBlank s z p2 = p3 at *
  have h4 : p3 ≤ (if p3 + 1 < z ∧ ch s p3 = 45 ∧ ch s (p3 + 1) = 45 then upto (fun c => c ≠ 10) s z p3 else p3) ∧
      (if p3 + 1 < z ∧ ch s p3 = 45 ∧ ch s (p3 + 1) = 45 then upto (fun c => c ≠ 10) s z p3 else p3) ≤ z := by
    split
    · exact ⟨upto_ge _ _ _ _, upto_le b3⟩
    · omega
  generalize (if p3 + 1 < z ∧ ch s p3 = 45 ∧ ch s (p3 + 1) = 45 then upto (fun c => c ≠ 10) s z p3 else p3) = p4 at *
  split at h; · cases h
  injection h with _ h
  subst h; split <;> omega

/-- Such a GO is one for the lexer: its token is a word, and is GO, or GO$. -/
theorem Sep.go {s : List UInt8} {z p : Nat} (hz : z ≤ s.length) (h : Sep s z p) : (token s p).1 = .word ∧ isGo s p (min (token s p).2 z) := by
  obtain ⟨hp, hg, ho, hs⟩ := h
  have ht : token s p = (.word, past isId s (p + 1)) := by
    unfold token; rcases hg with h | h <;> rw [h] <;> simp [isSpace, isDigit, isId] <;> rcases ho with h' | h' <;> simp [h']
  have ho' : isId (ch s (p + 1)) = true := by rcases ho with h | h <;> rw [h] <;> decide
  have e : past isId s (p + 1) = past isId s (p + 2) := by rw [past, upto, ite_eq_left (show p + 1 < s.length by omega), ite_eq_left ho']
  have hge := upto_ge isId s s.length (p + 2)
  rw [ht]; refine ⟨rfl, by show p + 2 ≤ min (past isId s (p + 1)) z; rw [e]; exact Nat.le_min.2 ⟨hge, hp⟩, hg, ho, ?_⟩
  show min (past isId s (p + 1)) z = p + 2 ∨ _
  rw [e]
  by_cases hz2 : p + 2 = z; · exact .inl (by rw [← hz2]; exact Nat.min_eq_right hge)
  by_cases hi : isId (ch s (p + 2)) = true
  · right
    have hc : ¬ (ch s (p + 2) = 45 ∧ (if p + 2 + 1 < z then ch s (p + 2 + 1) else 10) = 45) ∧ ch s (p + 2) ≠ 10 ∧ ch s (p + 2) ≠ 45 ∧ ¬ isBlank (ch s (p + 2)) = true := by
      refine ⟨fun h => ?_, fun h => ?_, fun h => ?_, fun h => ?_⟩
      · rw [h.1] at hi; exact absurd hi (by decide)
      · rw [h] at hi; exact absurd hi (by decide)
      · rw [h] at hi; exact absurd hi (by decide)
      · simp only [isBlank, Bool.or_eq_true, decide_eq_true_eq] at h
        rcases h with (h | h) | h <;> (rw [h] at hi; exact absurd hi (by decide))
    by_cases hm : ch s (p + 2) ∈ own
    · simp only [own, List.mem_cons, List.not_mem_nil, or_false] at hm
      rcases hm with h | h | h | h | h | h | h | h <;> first | exact h | (rw [h] at hi; exact absurd hi (by decide))
    · refine absurd ?_ hs
      unfold goLine; dsimp only
      rw [ite_eq_left (show p + 2 < z by omega), ite_eq_left hc, ite_eq_right hm]
  · exact .inl (by rw [past, upto, ite_eq_left (show p + 2 < s.length by omega), ite_eq_right hi]; omega)

theorem split_cut {s : List UInt8} {z p a line : Nat} {lead : Bool} (hf : NoGo s z a p) (hz : z ≤ s.length) (ha : a ≤ p) (hp : p ≤ z)
    (hs : ∀ q, p < q ∨ p = q ∧ ch s p ≠ 10 ∧ ch s p ≠ 13 → q < z → scan s a .code true q = scan s p .code lead q) :
    Cut s z a line (split s z p a (line + lines s a p) lead).1 (split s z p a (line + lines s a p) lead).2 := by
  generalize hL : line + lines s a p = L
  fun_induction split s z p a L lead generalizing line with
  | case1 p a L lead h k e r hr =>
    subst hL
    have hr : lead = true ∧ isGo s p e ∧ goLine s (p + 2) z = .refused := by
      revert hr; show (if _ then _ else _) = _ → _; split
      · rename_i hc; exact fun h => ⟨hc.1, hc.2.2, h⟩
      · nofun
    exact .refused hf ha h ((hs p (.inr ⟨rfl, by have := hr.2.1.2.1; omega⟩) h).trans (by rw [scan_stop (Nat.le_refl _), hr.1])) hr.2.2
  | case2 p a L lead h k e r n g hr hg r' ih =>
    subst hL
    have hr : lead = true ∧ isGo s p e ∧ goLine s (p + 2) z = .cut n g := by
      revert hr; show (if _ then _ else _) = _ → _; split
      · rename_i hc; exact fun h => ⟨hc.1, hc.2.2, h⟩
      · nofun
    have he : p + 2 ≤ z := Nat.le_trans hr.2.1.1 (Nat.min_le_right _ _)
    obtain ⟨b1, b2, b3⟩ := back_spec s ha
    have hc := goLine_cut he hr.2.2
    have hG : GoLine s z p n g := ⟨hr.2.1.2.1, hr.2.1.2.2.1, hr.2.2⟩
    exact .go hf b1 b2 b3 hG ((hs p (.inr ⟨rfl, by have := hr.2.1.2.1; omega⟩) h).trans (by rw [scan_stop (Nat.le_refl _), hr.1])) hc.1 hg.2
      (ih (fun _ _ _ => by omega) (Nat.le_refl _) hg.2 (fun _ _ _ => rfl) (by rw [lines.eq_def s g g, ite_eq_right (by omega)]))
  | case3 p a L lead h k e r n g hr hg =>
    exfalso
    have hr : isGo s p e ∧ goLine s (p + 2) z = .cut n g := by
      revert hr; show (if _ then _ else _) = _ → _; split
      · rename_i hc; exact fun h => ⟨hc.2.2, h⟩
      · nofun
    have he : p + 2 ≤ z := Nat.le_trans hr.1.1 (Nat.min_le_right _ _)
    have := goLine_cut he hr.2; omega
  | case4 p a L lead h k e r hr n he ih =>
    subst hL
    have hf' : NoGo s z a e := fun q hq he' hA hS => by
      have hg : ch s q = 103 ∨ ch s q = 71 := hS.2.1
      have hzq : q < z := by have := hS.1; omega
      by_cases h1 : q < p; · exact hf q hq h1 hA hS
      unfold Alone at hA
      rw [hs q (by rcases Nat.eq_or_lt_of_le (Nat.le_of_not_lt h1) with rfl | h2
                   · exact .inr ⟨rfl, by omega, by omega⟩
                   · exact .inl h2) hzq] at hA
      by_cases h2 : p = q
      · subst h2
        rw [scan_stop (Nat.le_refl _)] at hA
        have hl : lead = true := congrArg Prod.snd hA
        obtain ⟨hw, hi⟩ := hS.go hz
        refine hS.2.2.2 ?_
        have hr : (if lead = true ∧ (token s p).1 = .word ∧ isGo s p (min (token s p).2 z) then goLine s (p + 2) z else .sql) = .sql := hr
        rwa [ite_eq_left ⟨hl, hw, hi⟩] at hr
      · rcases token_in (by omega) (show q < (token s p).2 from Nat.lt_of_lt_of_le he' (Nat.min_le_left _ _)) (by omega) hA with h | h
        · rcases hg with h' | h' <;> (rw [h'] at h; exact absurd h (by decide))
        · omega
    refine ih hf' (by omega) (Nat.min_le_right _ _) (fun q hq hz' => ?_) (by rw [lines_add s ha (Nat.le_of_lt he)]; omega)
    have hez : e = (token s p).2 := Nat.min_eq_left (by omega)
    refine (hs q (.inl (by omega)) hz').trans ?_
    rw [scan_token (Nat.lt_of_lt_of_le h hz) (by omega) (by omega) (hq.imp (by omega) fun h => by obtain ⟨rfl, h⟩ := h; simpa [inLine] using h), ← hez]
    congr 1
    simp [next, k, n, hez]
  | case5 p a L lead h k e r hr he =>
    exact absurd (Nat.lt_min.2 ⟨token_gt (Nat.lt_of_lt_of_le h hz), h⟩) he
  | case6 p a L lead h => subst hL; obtain rfl : p = z := by omega
                          exact .last ha hf

/-- **The cut is right.**  The text asked for is its batches, in order, and the GO lines between them, each alone on its line and outside strings and comments, and nothing else but empty lines:
no batch has a GO line left in it, no byte is lost, and none goes twice. -/
theorem cut_right {s : List UInt8} {a z : Nat} (hz : z ≤ s.length) (ha : a ≤ z) : Cut s z a 1 (batches s a z).1 (batches s a z).2 := by
  have h := split_cut (line := 1) (lead := true) (fun _ _ _ => by omega) hz (Nat.le_refl a) ha fun _ _ _ => rfl
  rwa [lines.eq_def s a a, ite_eq_right (by omega)] at h

#print axioms cut_right

end Homeros.Split
