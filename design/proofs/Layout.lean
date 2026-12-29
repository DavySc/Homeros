/-!
The stored layout (DESIGN.md "Sessions") reads back as it was written, for
every layout: `back`; and the reader takes nothing but what the writer
writes: `only`.  Damage is the journal's sums' to find.  `splice_middle`: the
changed middle, which is all that is appended, put into the old layout gives
the new one.  Left to the C reader (src/core/session.c): a window whose buffer
is not in the list, a size of 0.
A word stands for the eight bytes the C writes a number in; a name is its
length, then its bytes.  The reader's depth is bounded by a fuel, as the C's
recursion must be.  Only Lean's standard axioms.
-/

/-- What is written of a kind of thing, and how it is read. -/
structure Codec (α : Type) where
  put : α → List Nat
  get : List Nat → Option (α × List Nat)
  back : ∀ x r, get (put x ++ r) = some (x, r)
  only : ∀ w x r, get w = some (x, r) → w = put x ++ r

def word : Codec Nat where
  put n := [n]
  get | n :: r => some (n, r) | [] => none
  back _ _ := rfl
  only w x r h := by cases w <;> simp_all

/-- One thing, then another. -/
def pair (a : Codec α) (b : Codec β) : Codec (α × β) where
  put x := a.put x.1 ++ b.put x.2
  get w := (a.get w).bind fun (x, r) => (b.get r).bind fun (y, s) => some ((x, y), s)
  back x r := by simp [List.append_assoc, a.back, b.back]
  only w x r h := by
    simp only [Option.bind_eq_some_iff] at h
    obtain ⟨⟨p, s⟩, h1, ⟨q, t⟩, h2, h3⟩ := h
    simp only [Option.some.injEq, Prod.mk.injEq] at h3
    obtain ⟨rfl, rfl⟩ := h3
    have hs : s = _ := b.only _ _ _ h2
    rw [a.only _ _ _ h1, hs, List.append_assoc]

/-- n things, one after the other. -/
def times (a : Codec α) : Nat → List Nat → Option (List α × List Nat)
  | 0, w => some ([], w)
  | n + 1, w => (a.get w).bind fun (x, r) => (times a n r).bind fun (xs, s) => some (x :: xs, s)

theorem times_back (a : Codec α) (xs : List α) (r : List Nat) :
    times a xs.length (xs.flatMap a.put ++ r) = some (xs, r) := by
  induction xs with
  | nil => rfl
  | cons x xs ih => simp [times, List.append_assoc, a.back, ih]

theorem times_only (a : Codec α) : ∀ n w xs r, times a n w = some (xs, r) →
    xs.length = n ∧ w = xs.flatMap a.put ++ r
  | 0, w, xs, r, h => by simp [times] at h; obtain ⟨rfl, rfl⟩ := h; simp
  | n + 1, w, xs, r, h => by
    simp only [times, Option.bind_eq_some_iff] at h
    obtain ⟨⟨x, s⟩, h1, ⟨ys, t⟩, h2, h3⟩ := h
    simp only [Option.some.injEq, Prod.mk.injEq] at h3
    obtain ⟨rfl, rfl⟩ := h3
    obtain ⟨hl, hs⟩ := times_only a n _ _ _ h2
    refine ⟨by simp [hl], ?_⟩
    have hs : s = _ := hs
    rw [a.only _ _ _ h1, hs]; simp [List.append_assoc]

/-- A count, then that many: the buffers, the tab pages; of words, a name. -/
def list (a : Codec α) : Codec (List α) where
  put xs := xs.length :: xs.flatMap a.put
  get | n :: r => times a n r | [] => none
  back xs r := times_back a xs r
  only w xs r h := by
    cases w with
    | nil => simp at h
    | cons n w => obtain ⟨rfl, rfl⟩ := times_only a n w xs r h; rfl

/-- A window: its buffer's place in the list, and line, column, top line. -/
abbrev Win := Nat × Nat × Nat × Nat
def win : Codec Win := pair word (pair word (pair word word))

/-- The splits of a tab page: a window, or a row (0) or column of `kids`; a
size is along the axis shared with the siblings. -/
inductive Split | leaf (size : Nat) (w : Win) | node (size : Nat) (row : Nat) (kids : List Split)

namespace Split
mutual
def put : Split → List Nat
  | leaf n w => 0 :: n :: win.put w
  | node n d k => 1 :: n :: d :: k.length :: puts k
def puts : List Split → List Nat
  | [] => []
  | x :: xs => put x ++ puts xs
end

mutual
def depth : Split → Nat
  | leaf _ _ => 1
  | node _ _ k => depths k + 1
def depths : List Split → Nat
  | [] => 0
  | x :: xs => max (depth x) (depths xs)
end

mutual
def get : Nat → List Nat → Option (Split × List Nat)
  | _ + 1, 0 :: n :: r => (win.get r).bind fun (w, s) => some (leaf n w, s)
  | f + 1, 1 :: n :: d :: c :: r => (gets f c r).bind fun (k, s) => some (node n d k, s)
  | _, _ => none
termination_by f => (f, 0)
def gets : Nat → Nat → List Nat → Option (List Split × List Nat)
  | _, 0, w => some ([], w)
  | f, c + 1, w => (get f w).bind fun (x, r) => (gets f c r).bind fun (xs, s) => some (x :: xs, s)
termination_by f c => (f, c + 1)
end

mutual
theorem get_put : ∀ (x : Split) (f : Nat) (r : List Nat), depth x ≤ f → get f (put x ++ r) = some (x, r)
  | leaf n w, f, r, h => by
    cases f with
    | zero => simp [depth] at h
    | succ f => simp [put, get, win.back]
  | node n d k, f, r, h => by
    cases f with
    | zero => simp [depth] at h
    | succ f =>
      have := gets_puts k f r (by simpa [depth] using h)
      simp [put, get, this]
theorem gets_puts : ∀ (k : List Split) (f : Nat) (r : List Nat), depths k ≤ f →
    gets f k.length (puts k ++ r) = some (k, r)
  | [], f, r, _ => by simp [puts, gets]
  | x :: xs, f, r, h => by
    have h' : depth x ≤ f ∧ depths xs ≤ f := by simpa [depths, Nat.max_le] using h
    simp [puts, gets, List.append_assoc, get_put x f _ h'.1, gets_puts xs f r h'.2]
end

mutual
theorem put_get : ∀ (f : Nat) (w : List Nat) (x : Split) (r : List Nat), get f w = some (x, r) →
    w = put x ++ r ∧ depth x ≤ f
  | 0, w, x, r, h => by simp [get] at h
  | f + 1, w, x, r, h => by
    unfold get at h
    split at h
    · rename_i heq; cases heq
      simp only [Option.bind_eq_some_iff] at h
      obtain ⟨⟨v, s⟩, h1, h2⟩ := h
      simp only [Option.some.injEq, Prod.mk.injEq] at h2
      obtain ⟨rfl, rfl⟩ := h2
      rw [win.only _ _ _ h1]; simp [put, depth]
    · rename_i heq; cases heq
      simp only [Option.bind_eq_some_iff] at h
      obtain ⟨⟨k, s⟩, h1, h2⟩ := h
      simp only [Option.some.injEq, Prod.mk.injEq] at h2
      obtain ⟨rfl, rfl⟩ := h2
      obtain ⟨rfl, rfl, hd⟩ := puts_gets _ _ _ _ _ h1
      simp [put, depth, hd]
    · simp at h
termination_by f => (f, 0)
theorem puts_gets : ∀ (f c : Nat) (w : List Nat) (k : List Split) (r : List Nat), gets f c w = some (k, r) →
    c = k.length ∧ w = puts k ++ r ∧ depths k ≤ f
  | f, 0, w, k, r, h => by simp [gets] at h; obtain ⟨rfl, rfl⟩ := h; simp [puts, depths]
  | f, c + 1, w, k, r, h => by
    simp only [gets, Option.bind_eq_some_iff] at h
    obtain ⟨⟨x, s⟩, h1, ⟨xs, t⟩, h2, h3⟩ := h
    simp only [Option.some.injEq, Prod.mk.injEq] at h3
    obtain ⟨rfl, rfl⟩ := h3
    obtain ⟨rfl, hx⟩ := put_get _ _ _ _ h1
    obtain ⟨rfl, rfl, hs⟩ := puts_gets _ _ _ _ _ h2
    simp [puts, depths, List.append_assoc, Nat.max_le, hx, hs]
termination_by f c => (f, c + 1)
end
end Split

/-- The splits as deep as the reader goes (`fuel`; the writer writes no
deeper ones: a window of the least size holds none). -/
def split (fuel : Nat) : Codec { x : Split // x.depth ≤ fuel } where
  put x := x.1.put
  get w := match h : Split.get fuel w with
    | some (x, r) => some (⟨x, (Split.put_get _ _ _ _ h).2⟩, r)
    | none => none
  back x r := by
    have := Split.get_put x.1 fuel r x.2
    split
    · rename_i y s hy
      obtain ⟨h1, h2⟩ := Prod.mk.inj (Option.some.inj (hy.symm.trans this))
      subst h2; exact congrArg some (Prod.ext (Subtype.ext h1) rfl)
    · rename_i hy; exact absurd (this.symm.trans hy) (by simp)
  only w x r h := by
    split at h
    · rename_i y s hy
      simp only [Option.some.injEq, Prod.mk.injEq] at h
      obtain ⟨rfl, rfl⟩ := h
      exact (Split.put_get _ _ _ _ hy).1
    · simp at h

/-- A buffer: its file ("" for none, then its number), its connection's name. -/
abbrev Buffer := List Nat × Nat × List Nat
/-- A tab page: its letter, rows, columns, whether sizes were set by hand, current
window and splits. -/
abbrev Tab (fuel : Nat) := Nat × Nat × Nat × Nat × Nat × { x : Split // x.depth ≤ fuel }
/-- The working directory, the buffers, the current tab page, the tab pages. -/
def session (fuel : Nat) : Codec (List Nat × List Buffer × Nat × List (Tab fuel)) :=
  pair (list word) (pair (list (pair (list word) (pair word (list word))))
    (pair word (list (pair word (pair word (pair word (pair word (pair word (split fuel)))))))))

/-- What is written is read back, with nothing left over. -/
theorem session_back (fuel : Nat) (x) : (session fuel).get ((session fuel).put x) = some (x, []) := by
  have := (session fuel).back x []
  simpa using this

/-- Two sessions are never written alike. -/
theorem session_apart (fuel : Nat) (x y) (h : (session fuel).put x = (session fuel).put y) : x = y := by
  have := session_back fuel x
  rw [h, session_back] at this
  simpa using this.symm

/-- What is appended is only the changed middle: how many words are kept in
front and behind, and those between. -/
def splice (old : List α) (e : Nat × Nat × List α) : List α :=
  old.take e.1 ++ e.2.2 ++ old.drop (old.length - e.2.1)

/-- Old and new alike in their first `k` words, and what is left of them in
the last `j`: the middle put into the old gives the new. -/
theorem splice_middle (old new : List α) (k j : Nat)
    (hk : old.take k = new.take k) (hn : k + j ≤ new.length)
    (hj : old.drop (old.length - j) = new.drop (new.length - j)) :
    splice old (k, j, (new.drop k).take (new.length - j - k)) = new := by
  simp only [splice, hk, hj]
  have h : new.length - j = k + (new.length - j - k) := by omega
  conv => lhs; rw [h, ← List.drop_drop, ← h]
  rw [List.append_assoc, List.take_append_drop, List.take_append_drop]

#print axioms session_back
#print axioms session_apart
#print axioms splice_middle
