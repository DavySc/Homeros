/-!
Window sizes on one axis, for every layout, every size of the screen and
every drag (`src/core/win.c`: `minsize`, `fit`, `core_drag`).

A tree is the layout with the size kept for each frame (`Frame.was`); `fit`
gives the tree with the sizes on screen (`Frame.size`).  A leaf has its
edge (a status line, a separator or nothing) and at least one cell more.
`Good`: the frames along the axis fill their parent, those across it are
all as large as it, and none is below its minimum.

- `fit_good`: `fit` fills the size it gets, the minimum at least.
- `fit_back`: at the size kept, every frame gets back what it had.  `fit`
  reads the sizes kept and never those on screen, so any sizes in between
  leave no trace.
- `drag_good`, `drag_back`: a drag moves cells across the line and loses
  none; back where it was pressed, every frame has what it had.

Not proved: that the C code is this function (tests/test_core_drag.c
checks the same laws on it, on random layouts), and that it calls `keep`
when it should.
-/

mutual
inductive Tree where
  | leaf (size edge : Nat)
  | across (size : Nat) (cs : Trees)
  | along (size : Nat) (cs : Trees)
inductive Trees where
  | nil
  | cons (c : Tree) (cs : Trees)
end

def Tree.size : Tree → Nat
  | .leaf s _ | .across s _ | .along s _ => s

def Trees.sum : Trees → Nat
  | .nil => 0
  | .cons c cs => c.size + cs.sum

mutual
def Tree.min : Tree → Nat
  | .leaf _ e => 1 + e
  | .across _ cs => cs.maxmin
  | .along _ cs => cs.summin
def Trees.maxmin : Trees → Nat
  | .nil => 0
  | .cons c cs => max c.min cs.maxmin
def Trees.summin : Trees → Nat
  | .nil => 0
  | .cons c cs => c.min + cs.summin
end

/-- The far edge of the next frame: its share, rounded, but `need` cells
left for the frames after it, and `m` cells for itself. -/
def edge (size sum cum need at_ m : Nat) : Nat :=
  max (min ((2 * cum * size + sum) / (2 * sum)) (size - need)) (at_ + m)

mutual
def Tree.fit : Tree → Nat → Tree
  | .leaf _ e, n => .leaf (max n (1 + e)) e
  | .across s cs, n => .across (max n cs.maxmin) (cs.fitAcross (max n cs.maxmin))
  | .along s cs, n => .along (max n cs.summin) (cs.fitAlong (max n cs.summin) s 0 0)
def Trees.fitAcross : Trees → Nat → Trees
  | .nil, _ => .nil
  | .cons c cs, n => .cons (c.fit n) (cs.fitAcross n)
def Trees.fitAlong : Trees → (size sum at_ cum : Nat) → Trees
  | .nil, _, _, _, _ => .nil
  | .cons c cs, size, sum, at_, cum =>
    let e := edge size sum (cum + c.size) cs.summin at_ c.min
    .cons (c.fit (e - at_)) (cs.fitAlong size sum e (cum + c.size))
end

mutual
def Tree.Good : Tree → Prop
  | .leaf s e => 1 + e ≤ s
  | .across s cs => cs ≠ .nil ∧ cs.AllSize s ∧ cs.Good
  | .along s cs => cs ≠ .nil ∧ cs.sum = s ∧ cs.Good
def Trees.Good : Trees → Prop
  | .nil => True
  | .cons c cs => c.Good ∧ cs.Good
def Trees.AllSize : Trees → Nat → Prop
  | .nil, _ => True
  | .cons c cs, s => c.size = s ∧ cs.AllSize s
end

mutual
theorem Tree.min_le : (t : Tree) → t.Good → t.min ≤ t.size
  | .leaf s e, h => by simpa [Tree.min, Tree.size, Tree.Good] using h
  | .across s cs, h => by
    simp only [Tree.Good] at h
    exact cs.maxmin_le s h.2.1 h.2.2
  | .along s cs, h => by
    simp only [Tree.Good] at h
    have := cs.summin_le h.2.2
    simp only [Tree.min, Tree.size]; omega
theorem Trees.maxmin_le : (cs : Trees) → (s : Nat) → cs.AllSize s → cs.Good → cs.maxmin ≤ s
  | .nil, _, _, _ => by simp [Trees.maxmin]
  | .cons c cs, s, a, g => by
    simp only [Trees.AllSize, Trees.Good] at a g
    have := c.min_le g.1
    have := cs.maxmin_le s a.2 g.2
    simp only [Trees.maxmin]; omega
theorem Trees.summin_le : (cs : Trees) → cs.Good → cs.summin ≤ cs.sum
  | .nil, _ => by simp [Trees.summin, Trees.sum]
  | .cons c cs, g => by
    simp only [Trees.Good] at g
    have := c.min_le g.1
    have := cs.summin_le g.2
    simp only [Trees.summin, Trees.sum]; omega
end

mutual
theorem Tree.min_pos : (t : Tree) → t.Good → 0 < t.min
  | .leaf _ e, _ => by simp only [Tree.min]; omega
  | .across s .nil, h => by simp [Tree.Good] at h
  | .along s .nil, h => by simp [Tree.Good] at h
  | .across s (.cons c cs), h => by
    simp only [Tree.Good, Trees.Good] at h
    have := c.min_pos h.2.2.1
    simp only [Tree.min, Trees.maxmin]; omega
  | .along s (.cons c cs), h => by
    simp only [Tree.Good, Trees.Good] at h
    have := c.min_pos h.2.2.1
    simp only [Tree.min, Trees.summin]; omega
end

theorem share_full (size sum : Nat) (h : 0 < sum) : (2 * sum * size + sum) / (2 * sum) = size := by
  rw [Nat.mul_add_div (by omega)]
  have : sum / (2 * sum) = 0 := Nat.div_eq_of_lt (by omega)
  omega
theorem share_same (cum sum : Nat) (h : 0 < sum) : (2 * cum * sum + sum) / (2 * sum) = cum := by
  have e : 2 * cum * sum = 2 * sum * cum := by
    rw [Nat.mul_assoc, Nat.mul_comm cum sum, ← Nat.mul_assoc]
  rw [e, share_full cum sum h]

theorem fit_size (t : Tree) (n : Nat) : (t.fit n).size = max n t.min := by
  cases t <;> simp [Tree.fit, Tree.size, Tree.min]

mutual
theorem fit_good : (t : Tree) → (n : Nat) → t.Good → (t.fit n).Good
  | .leaf s e, n, _ => by simp only [Tree.fit, Tree.Good, Tree.min]; omega
  | .across s cs, n, h => by
    simp only [Tree.Good] at h
    simp only [Tree.fit, Tree.Good]
    have := across_good cs (max n cs.maxmin) (by omega) h.2.2
    exact ⟨by cases cs <;> simp_all [Trees.fitAcross], this.1, this.2⟩
  | .along s cs, n, h => by
    simp only [Tree.Good] at h
    simp only [Tree.fit, Tree.Good]
    have := along_good cs (max n cs.summin) s 0 0 (by omega) (by omega) h.1 h.2.2
    exact ⟨by cases cs <;> simp_all [Trees.fitAlong], by omega, this.2⟩
theorem across_good : (cs : Trees) → (n : Nat) → cs.maxmin ≤ n → cs.Good →
    (cs.fitAcross n).AllSize n ∧ (cs.fitAcross n).Good
  | .nil, _, _, _ => by simp [Trees.fitAcross, Trees.AllSize, Trees.Good]
  | .cons c cs, n, m, g => by
    simp only [Trees.maxmin] at m
    simp only [Trees.Good] at g
    have := across_good cs n (by omega) g.2
    simp only [Trees.fitAcross, Trees.AllSize, Trees.Good, fit_size]
    exact ⟨⟨by omega, this.1⟩, fit_good c n g.1, this.2⟩
/-- From `at_`, with room for the minimum of all, the frames end at `size`. -/
theorem along_good : (cs : Trees) → (size sum at_ cum : Nat) → at_ + cs.summin ≤ size →
    cum + cs.sum = sum → cs ≠ .nil → cs.Good →
    at_ + (cs.fitAlong size sum at_ cum).sum = size ∧ (cs.fitAlong size sum at_ cum).Good
  | .nil, _, _, _, _, _, _, n, _ => absurd rfl n
  | .cons c .nil, size, sum, at_, cum, r, s, _, g => by
    simp only [Trees.summin, Trees.sum, Trees.Good] at r s g
    have p := c.min_pos g.1
    have q := c.min_le g.1
    have e : edge size sum (cum + c.size) 0 at_ c.min = size := by
      have : cum + c.size = sum := by omega
      rw [this]; unfold edge; rw [share_full size sum (by omega)]; omega
    simp only [Trees.fitAlong, Trees.summin, e, Trees.sum, Trees.Good, fit_size]
    exact ⟨by omega, fit_good c _ g.1, trivial⟩
  | .cons c (.cons d ds), size, sum, at_, cum, r, s, _, g => by
    rw [Trees.summin] at r
    rw [Trees.sum] at s
    rw [Trees.Good] at g
    have lo : at_ + c.min ≤ edge size sum (cum + c.size) (Trees.cons d ds).summin at_ c.min := by
      unfold edge; omega
    have hi : edge size sum (cum + c.size) (Trees.cons d ds).summin at_ c.min + (Trees.cons d ds).summin ≤ size := by
      unfold edge; omega
    have := along_good (.cons d ds) size sum _ (cum + c.size) hi (by omega) (by simp) g.2
    rw [Trees.fitAlong]
    simp only [Trees.sum.eq_2 (c.fit _), Trees.Good.eq_2 (c.fit _), fit_size]
    exact ⟨by omega, fit_good c _ g.1, this.2⟩
end

mutual
theorem fit_back : (t : Tree) → t.Good → t.fit t.size = t
  | .leaf s e, h => by
    simp only [Tree.Good] at h
    simp only [Tree.fit, Tree.size, Tree.min, Tree.leaf.injEq, and_true]; omega
  | .across s cs, h => by
    have m := (Tree.across s cs).min_le h
    simp only [Tree.Good] at h
    simp only [Tree.min, Tree.size] at m
    simp only [Tree.fit, Tree.size, Nat.max_eq_left m, across_back cs s h.2.1 h.2.2]
  | .along s cs, h => by
    have m := (Tree.along s cs).min_le h
    simp only [Tree.Good] at h
    simp only [Tree.min, Tree.size] at m
    simp only [Tree.fit, Tree.size, Nat.max_eq_left m, along_back cs s 0 (by omega) h.2.2]
theorem across_back : (cs : Trees) → (s : Nat) → cs.AllSize s → cs.Good → cs.fitAcross s = cs
  | .nil, _, _, _ => by simp [Trees.fitAcross]
  | .cons c cs, s, a, g => by
    simp only [Trees.AllSize, Trees.Good] at a g
    have := fit_back c g.1
    rw [a.1] at this
    simp only [Trees.fitAcross, this, across_back cs s a.2 g.2]
theorem along_back : (cs : Trees) → (sum at_ : Nat) → at_ + cs.sum = sum → cs.Good →
    cs.fitAlong sum sum at_ at_ = cs
  | .nil, _, _, _, _ => by simp [Trees.fitAlong]
  | .cons c cs, sum, at_, s, g => by
    simp only [Trees.sum, Trees.Good] at s g
    have p := c.min_pos g.1
    have q := c.min_le g.1
    have r := cs.summin_le g.2
    have e : edge sum sum (at_ + c.size) cs.summin at_ c.min = at_ + c.size := by
      unfold edge; rw [share_same _ _ (by omega)]; omega
    have w : at_ + c.size - at_ = c.size := by omega
    simp only [Trees.fitAlong, e, w, fit_back c g.1, along_back cs sum (at_ + c.size) (by omega) g.2]
end

/-- The side a line is dragged into, nearest frame first: each gives what it
can of `left`; the frames, and what none of them could give. -/
def shrink : Trees → Nat → Trees × Nat
  | .nil, left => (.nil, left)
  | .cons c cs, left =>
    let g := min (c.size - c.min) left
    let r := shrink cs (left - g)
    (.cons (c.fit (c.size - g)) r.1, r.2)

/-- `core_drag`: the frames on both sides of the line, the grown side's
nearest `c` first and the rest of it unchanged. -/
def drag (c : Tree) (cs shrunk : Trees) (by_ : Nat) : Trees × Trees :=
  let r := shrink shrunk by_
  (.cons (c.fit (c.size + (by_ - r.2))) cs, r.1)

theorem shrink_good : (cs : Trees) → (left : Nat) → cs.Good →
    (shrink cs left).1.Good ∧ (shrink cs left).2 ≤ left ∧
    (shrink cs left).1.sum + (left - (shrink cs left).2) = cs.sum
  | .nil, left, _ => by simp [shrink, Trees.Good, Trees.sum]
  | .cons c cs, left, g => by
    simp only [Trees.Good] at g
    have q := c.min_le g.1
    have i := shrink_good cs (left - min (c.size - c.min) left) g.2
    simp only [shrink, Trees.Good, Trees.sum, fit_size]
    exact ⟨⟨fit_good c _ g.1, i.1⟩, by omega, by omega⟩

/-- A drag leaves good frames that fill the same room. -/
theorem drag_good (c : Tree) (cs shrunk : Trees) (n : Nat)
    (hc : c.Good) (hs : cs.Good) (hr : shrunk.Good) :
    (drag c cs shrunk n).1.Good ∧ (drag c cs shrunk n).2.Good ∧
    (drag c cs shrunk n).1.sum + (drag c cs shrunk n).2.sum = c.size + cs.sum + shrunk.sum := by
  have q := c.min_le hc
  have i := shrink_good shrunk n hr
  simp only [drag, Trees.Good, Trees.sum, fit_size]
  exact ⟨⟨fit_good c _ hc, hs⟩, i.1, by omega⟩

theorem shrink_zero : (cs : Trees) → cs.Good → shrink cs 0 = (cs, 0)
  | .nil, _ => by simp [shrink]
  | .cons c cs, g => by
    simp only [Trees.Good] at g
    simp [shrink, shrink_zero cs g.2, fit_back c g.1]

/-- With the pointer back at the press, every frame has what it had. -/
theorem drag_back (c : Tree) (cs shrunk : Trees) (hc : c.Good) (hr : shrunk.Good) :
    drag c cs shrunk 0 = (.cons c cs, shrunk) := by
  simp [drag, shrink_zero shrunk hr, fit_back c hc]
