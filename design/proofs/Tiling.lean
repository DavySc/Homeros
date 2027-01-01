/-!
Window sizes on one axis, for every layout, every size of the screen and
every drag (`src/core/win.c`: `minsize`, `fit`, `core_drag`).

A tree is the layout with the size kept for each frame (`Frame.was`); `fit`
gives the tree with the sizes on screen (`Frame.size`).  A leaf has its
edge (a status line, a separator or nothing) and at least one cell more.
Among frames along the axis some are tool panes (the flag, `k` in `fit`),
not all of them; they and the others each share a room of their own.
`Good`: the frames along the axis fill their parent, those across it are
all as large as it, and none is below its minimum.

- `fit_good`: `fit` fills the size it gets, the minimum at least.
- `fit_back`: at the size kept, every frame gets back what it had.  `fit`
  reads the sizes kept and never those on screen, so any sizes in between
  leave no trace.
- `panes_keep`: while the others have their `least` beside them, the tool
  panes together have the room they had.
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
  | cons (pane : Bool) (c : Tree) (cs : Trees)
end

def Tree.size : Tree → Nat
  | .leaf s _ | .across s _ | .along s _ => s

def Trees.sum : Trees → Nat
  | .nil => 0
  | .cons _ c cs => c.size + cs.sum

/-- The sizes kept of the panes (`true`) or of the others. -/
def Trees.sumOf (k : Bool) : Trees → Nat
  | .nil => 0
  | .cons p c cs => (if p = k then c.size else 0) + cs.sumOf k

mutual
def Tree.min : Tree → Nat
  | .leaf _ e => 1 + e
  | .across _ cs => cs.maxmin
  | .along _ cs => cs.minOf false + cs.minOf true
def Trees.maxmin : Trees → Nat
  | .nil => 0
  | .cons _ c cs => max c.min cs.maxmin
def Trees.minOf (k : Bool) : Trees → Nat
  | .nil => 0
  | .cons p c cs => (if p = k then c.min else 0) + cs.minOf k
end

/-- What the others keep beside the panes: `ROOM` each, or what they had. -/
def Trees.least (room : Nat) : Trees → Nat
  | .nil => 0
  | .cons p c cs => (if p then 0 else max (Nat.min c.size room) c.min) + cs.least room

/-- The room of the panes and of the others in `n` cells. -/
def Trees.rooms (cs : Trees) (room n : Nat) : Bool → Nat :=
  let p := max (min (n - cs.least room) (cs.sumOf true)) (cs.minOf true)
  fun k => if k then p else n - p

/-- The far edge of the next frame: its share, rounded, but `need` cells
left for the frames after it, and `m` cells for itself. -/
def edge (size sum cum need at_ m : Nat) : Nat :=
  max (min ((2 * cum * size + sum) / (2 * sum)) (size - need)) (at_ + m)

def upd (f : Bool → Nat) (p : Bool) (v : Nat) : Bool → Nat := fun k => if k = p then v else f k

variable (room : Nat)

mutual
def Tree.fit : Tree → Nat → Tree
  | .leaf _ e, n => .leaf (max n (1 + e)) e
  | .across _ cs, n => .across (max n cs.maxmin) (cs.fitAcross (max n cs.maxmin))
  | .along _ cs, n =>
    let n := max n (cs.minOf false + cs.minOf true)
    .along n (cs.fitAlong (cs.rooms room n) (fun k => cs.sumOf k) (fun _ => 0) (fun _ => 0))
def Trees.fitAcross : Trees → Nat → Trees
  | .nil, _ => .nil
  | .cons p c cs, n => .cons p (c.fit n) (cs.fitAcross n)
def Trees.fitAlong : Trees → (size sum at_ cum : Bool → Nat) → Trees
  | .nil, _, _, _, _ => .nil
  | .cons p c cs, size, sum, at_, cum =>
    let e := edge (size p) (sum p) (cum p + c.size) (cs.minOf p) (at_ p) c.min
    .cons p (c.fit (e - at_ p)) (cs.fitAlong size sum (upd at_ p e) (upd cum p (cum p + c.size)))
end

mutual
def Tree.Good : Tree → Prop
  | .leaf s e => 1 + e ≤ s
  | .across s cs => cs ≠ .nil ∧ cs.AllSize s ∧ cs.Good
  | .along s cs => cs.sumOf false ≠ 0 ∧ cs.sum = s ∧ cs.Good
def Trees.Good : Trees → Prop
  | .nil => True
  | .cons _ c cs => c.Good ∧ cs.Good
def Trees.AllSize : Trees → Nat → Prop
  | .nil, _ => True
  | .cons _ c cs, s => c.size = s ∧ cs.AllSize s
end

theorem sum_split : (cs : Trees) → cs.sum = cs.sumOf false + cs.sumOf true
  | .nil => rfl
  | .cons p c cs => by
    have := sum_split cs
    cases p <;> simp [Trees.sum, Trees.sumOf] <;> omega

mutual
theorem Tree.min_le : (t : Tree) → t.Good → t.min ≤ t.size
  | .leaf s e, h => by simpa [Tree.min, Tree.size, Tree.Good] using h
  | .across s cs, h => by
    simp only [Tree.Good] at h
    exact cs.maxmin_le s h.2.1 h.2.2
  | .along s cs, h => by
    simp only [Tree.Good] at h
    have := cs.minOf_le false h.2.2
    have := cs.minOf_le true h.2.2
    have := sum_split cs
    simp only [Tree.min, Tree.size]; omega
theorem Trees.maxmin_le : (cs : Trees) → (s : Nat) → cs.AllSize s → cs.Good → cs.maxmin ≤ s
  | .nil, _, _, _ => by simp [Trees.maxmin]
  | .cons _ c cs, s, a, g => by
    simp only [Trees.AllSize, Trees.Good] at a g
    have := c.min_le g.1
    have := cs.maxmin_le s a.2 g.2
    simp only [Trees.maxmin]; omega
theorem Trees.minOf_le : (cs : Trees) → (k : Bool) → cs.Good → cs.minOf k ≤ cs.sumOf k
  | .nil, _, _ => by simp [Trees.minOf, Trees.sumOf]
  | .cons p c cs, k, g => by
    simp only [Trees.Good] at g
    have := c.min_le g.1
    have := cs.minOf_le k g.2
    simp only [Trees.minOf, Trees.sumOf]; split <;> omega
end

mutual
theorem Tree.min_pos : (t : Tree) → t.Good → 0 < t.min
  | .leaf _ e, _ => by simp only [Tree.min]; omega
  | .across s .nil, h => by simp [Tree.Good] at h
  | .across s (.cons _ c cs), h => by
    simp only [Tree.Good, Trees.Good] at h
    have := c.min_pos h.2.2.1
    simp only [Tree.min, Trees.maxmin]; omega
  | .along s cs, h => by
    simp only [Tree.Good] at h
    have := cs.minOf_pos false h.2.2 h.1
    simp only [Tree.min]; omega
theorem Trees.minOf_pos : (cs : Trees) → (k : Bool) → cs.Good → cs.sumOf k ≠ 0 → 0 < cs.minOf k
  | .nil, _, _, n => by simp [Trees.sumOf] at n
  | .cons p c cs, k, g, n => by
    simp only [Trees.Good] at g
    have := c.min_pos g.1
    have := cs.minOf_pos k g.2
    simp only [Trees.minOf, Trees.sumOf] at n ⊢
    split at n <;> simp_all <;> omega
end

theorem least_bounds : (cs : Trees) → cs.Good → cs.minOf false ≤ cs.least room ∧ cs.least room ≤ cs.sumOf false
  | .nil, _ => by simp [Trees.minOf, Trees.least, Trees.sumOf]
  | .cons p c cs, g => by
    simp only [Trees.Good] at g
    have := c.min_le g.1
    have := least_bounds cs g.2
    have : Nat.min c.size room ≤ c.size := Nat.min_le_left ..
    cases p <;> simp [Trees.minOf, Trees.least, Trees.sumOf] <;> omega

/-- Both rooms hold the minimum of their frames, together they are the
whole, and a room without frames is empty. -/
theorem rooms_good (cs : Trees) (n : Nat) (g : cs.Good) (h : cs.minOf false + cs.minOf true ≤ n) :
    (∀ k, cs.minOf k ≤ cs.rooms room n k) ∧ cs.rooms room n false + cs.rooms room n true = n ∧
    (cs.sumOf true = 0 → cs.rooms room n true = 0) := by
  have := least_bounds room cs g
  have := cs.minOf_le true g
  refine ⟨fun k => ?_, ?_, ?_⟩
  · cases k <;> simp [Trees.rooms] <;> omega
  · simp [Trees.rooms]; omega
  · simp [Trees.rooms]; omega

/-- While the others have their `least`, the panes have what they had. -/
theorem panes_keep (cs : Trees) (n : Nat) (g : cs.Good) (h : cs.least room + cs.sumOf true ≤ n) :
    cs.rooms room n true = cs.sumOf true := by
  have := cs.minOf_le true g
  simp [Trees.rooms]; omega

theorem rooms_back (cs : Trees) (g : cs.Good) : cs.rooms room cs.sum = fun k => cs.sumOf k := by
  have := least_bounds room cs g
  have s := sum_split cs
  have p := panes_keep room cs cs.sum g (by omega)
  funext k
  cases k
  · simp only [Trees.rooms, Bool.false_eq_true, ite_false] at p ⊢
    simp only [ite_true] at p
    omega
  · exact p

theorem share_full (size sum : Nat) (h : 0 < sum) : (2 * sum * size + sum) / (2 * sum) = size := by
  rw [Nat.mul_add_div (by omega)]
  have : sum / (2 * sum) = 0 := Nat.div_eq_of_lt (by omega)
  omega
theorem share_same (cum sum : Nat) (h : 0 < sum) : (2 * cum * sum + sum) / (2 * sum) = cum := by
  have e : 2 * cum * sum = 2 * sum * cum := by
    rw [Nat.mul_assoc, Nat.mul_comm cum sum, ← Nat.mul_assoc]
  rw [e, share_full cum sum h]

theorem fit_size (t : Tree) (n : Nat) : (t.fit room n).size = max n t.min := by
  cases t <;> simp [Tree.fit, Tree.size, Tree.min]

theorem fitAlong_sumOf : (cs : Trees) → (size sum at_ cum : Bool → Nat) → cs.Good →
    (∀ k, at_ k + cs.minOf k ≤ size k) → (∀ k, cum k + cs.sumOf k = sum k) →
    (∀ k, cs.sumOf k = 0 → at_ k = size k) →
    ∀ k, at_ k + (cs.fitAlong room size sum at_ cum).sumOf k = size k
  | .nil, _, _, _, _, _, _, _, z, k => by simpa [Trees.fitAlong, Trees.sumOf] using z k rfl
  | .cons p c cs, size, sum, at_, cum, g, r, s, z, k => by
    simp only [Trees.Good] at g
    have cp := c.min_pos g.1
    have cl := c.min_le g.1
    have ml := cs.minOf_le p g.2
    have rp := r p
    have sp := s p
    simp only [Trees.minOf, Trees.sumOf, ite_true] at rp sp
    have lo : at_ p + c.min ≤ edge (size p) (sum p) (cum p + c.size) (cs.minOf p) (at_ p) c.min := by
      unfold edge; omega
    have hi : edge (size p) (sum p) (cum p + c.size) (cs.minOf p) (at_ p) c.min + cs.minOf p ≤ size p := by
      unfold edge; omega
    have full : cs.sumOf p = 0 → edge (size p) (sum p) (cum p + c.size) (cs.minOf p) (at_ p) c.min = size p := by
      intro h
      have : cum p + c.size = sum p := by omega
      rw [this]; unfold edge; rw [share_full _ _ (by omega)]; omega
    have i := fitAlong_sumOf cs size sum (upd at_ p (edge (size p) (sum p) (cum p + c.size) (cs.minOf p) (at_ p) c.min))
      (upd cum p (cum p + c.size)) g.2
      (fun q => by
        have := r q
        simp only [upd]; split
        · subst q; exact hi
        · simp only [Trees.minOf] at this; omega)
      (fun q => by
        have := s q
        simp only [upd]; split
        · subst q; omega
        · rename_i h; simp only [Trees.sumOf, ite_eq_right (Ne.symm h)] at this; omega)
      (fun q h => by
        have := z q
        simp only [upd]; split
        · subst q; exact full h
        · rename_i n; simp only [Trees.sumOf, ite_eq_right (Ne.symm n)] at this; exact this (by omega))
      k
    simp only [Trees.fitAlong, Trees.sumOf, fit_size]
    simp only [upd] at i
    by_cases h : k = p
    · subst k; simp only [ite_true] at i ⊢; omega
    · simp only [ite_eq_right h, ite_eq_right (Ne.symm h)] at i ⊢; omega

mutual
theorem fit_good : (t : Tree) → (n : Nat) → t.Good → (t.fit room n).Good
  | .leaf _ e, n, _ => by simp only [Tree.fit, Tree.Good]; omega
  | .across s cs, n, h => by
    simp only [Tree.Good] at h
    simp only [Tree.fit, Tree.Good]
    have := across_good cs (max n cs.maxmin) (by omega) h.2.2
    exact ⟨by cases cs <;> simp_all [Trees.fitAcross], this.1, this.2⟩
  | .along s cs, n, h => by
    simp only [Tree.Good] at h
    simp only [Tree.fit, Tree.Good]
    have r := rooms_good room cs (max n (cs.minOf false + cs.minOf true)) h.2.2 (by omega)
    have f := fitAlong_sumOf room cs _ (fun k => cs.sumOf k) (fun _ => 0) (fun _ => 0) h.2.2
      (fun k => by have := r.1 k; omega) (fun k => by omega)
      (fun k z => match k, z with | false, z => absurd z h.1 | true, z => (r.2.2 z).symm)
    have a := f false
    have b := f true
    have := cs.minOf_pos false h.2.2 h.1
    have := r.1 false
    exact ⟨by omega, by rw [sum_split]; omega, along_good cs _ _ _ _ h.2.2⟩
theorem across_good : (cs : Trees) → (n : Nat) → cs.maxmin ≤ n → cs.Good →
    (cs.fitAcross room n).AllSize n ∧ (cs.fitAcross room n).Good
  | .nil, _, _, _ => by simp [Trees.fitAcross, Trees.AllSize, Trees.Good]
  | .cons _ c cs, n, m, g => by
    simp only [Trees.maxmin] at m
    simp only [Trees.Good] at g
    have := across_good cs n (by omega) g.2
    simp only [Trees.fitAcross, Trees.AllSize, Trees.Good, fit_size]
    exact ⟨⟨by omega, this.1⟩, fit_good c n g.1, this.2⟩
theorem along_good : (cs : Trees) → (size sum at_ cum : Bool → Nat) → cs.Good →
    (cs.fitAlong room size sum at_ cum).Good
  | .nil, _, _, _, _, _ => by simp [Trees.fitAlong, Trees.Good]
  | .cons _ c cs, _, _, _, _, g => by
    simp only [Trees.Good] at g
    simp only [Trees.fitAlong, Trees.Good]
    exact ⟨fit_good c _ g.1, along_good cs _ _ _ _ g.2⟩
end

mutual
theorem fit_back : (t : Tree) → t.Good → t.fit room t.size = t
  | .leaf s e, h => by
    simp only [Tree.Good] at h
    simp only [Tree.fit, Tree.size, Tree.leaf.injEq, and_true]; omega
  | .across s cs, h => by
    have m := (Tree.across s cs).min_le h
    simp only [Tree.Good] at h
    simp only [Tree.min, Tree.size] at m
    simp only [Tree.fit, Tree.size, Nat.max_eq_left m, across_back cs s h.2.1 h.2.2]
  | .along s cs, h => by
    have m := (Tree.along s cs).min_le h
    simp only [Tree.Good] at h
    simp only [Tree.min, Tree.size] at m
    simp only [Tree.fit, Tree.size, Nat.max_eq_left m]
    rw [← h.2.1, rooms_back room cs h.2.2, along_back cs _ (fun _ => 0) (fun k => by omega) h.2.2]
theorem across_back : (cs : Trees) → (s : Nat) → cs.AllSize s → cs.Good → cs.fitAcross room s = cs
  | .nil, _, _, _ => by simp [Trees.fitAcross]
  | .cons _ c cs, s, a, g => by
    simp only [Trees.AllSize, Trees.Good] at a g
    have := fit_back c g.1
    rw [a.1] at this
    simp only [Trees.fitAcross, this, across_back cs s a.2 g.2]
theorem along_back : (cs : Trees) → (sum at_ : Bool → Nat) → (∀ k, at_ k + cs.sumOf k = sum k) → cs.Good →
    cs.fitAlong room sum sum at_ at_ = cs
  | .nil, _, _, _, _ => by simp [Trees.fitAlong]
  | .cons p c cs, sum, at_, s, g => by
    simp only [Trees.Good] at g
    have cp := c.min_pos g.1
    have cl := c.min_le g.1
    have ml := cs.minOf_le p g.2
    have sp := s p
    simp only [Trees.sumOf, ite_true] at sp
    have e : edge (sum p) (sum p) (at_ p + c.size) (cs.minOf p) (at_ p) c.min = at_ p + c.size := by
      unfold edge; rw [share_same _ _ (by omega)]; omega
    have w : at_ p + c.size - at_ p = c.size := by omega
    simp only [Trees.fitAlong, e, w, fit_back c g.1]
    rw [along_back cs sum _ (fun q => by
      have := s q
      simp only [upd]; split
      · subst q; omega
      · rename_i h; simp only [Trees.sumOf, ite_eq_right (Ne.symm h)] at this; omega) g.2]
end

/-- The side a line is dragged into, nearest frame first: each gives what it
can of `left`; the frames, and what none of them could give. -/
def shrink : Trees → Nat → Trees × Nat
  | .nil, left => (.nil, left)
  | .cons p c cs, left =>
    let g := min (c.size - c.min) left
    let r := shrink cs (left - g)
    (.cons p (c.fit room (c.size - g)) r.1, r.2)

/-- `core_drag`: the frames on both sides of the line, the grown side's
nearest `c` first and the rest of it unchanged. -/
def drag (p : Bool) (c : Tree) (cs shrunk : Trees) (by_ : Nat) : Trees × Trees :=
  let r := shrink room shrunk by_
  (.cons p (c.fit room (c.size + (by_ - r.2))) cs, r.1)

theorem shrink_good : (cs : Trees) → (left : Nat) → cs.Good →
    (shrink room cs left).1.Good ∧ (shrink room cs left).2 ≤ left ∧
    (shrink room cs left).1.sum + (left - (shrink room cs left).2) = cs.sum
  | .nil, left, _ => by simp [shrink, Trees.Good, Trees.sum]
  | .cons p c cs, left, g => by
    simp only [Trees.Good] at g
    have q := c.min_le g.1
    have i := shrink_good cs (left - min (c.size - c.min) left) g.2
    simp only [shrink, Trees.Good, Trees.sum, fit_size]
    exact ⟨⟨fit_good room c _ g.1, i.1⟩, by omega, by omega⟩

/-- A drag leaves good frames that fill the same room. -/
theorem drag_good (p : Bool) (c : Tree) (cs shrunk : Trees) (n : Nat)
    (hc : c.Good) (hs : cs.Good) (hr : shrunk.Good) :
    (drag room p c cs shrunk n).1.Good ∧ (drag room p c cs shrunk n).2.Good ∧
    (drag room p c cs shrunk n).1.sum + (drag room p c cs shrunk n).2.sum = c.size + cs.sum + shrunk.sum := by
  have q := c.min_le hc
  have i := shrink_good room shrunk n hr
  simp only [drag, Trees.Good, Trees.sum, fit_size]
  exact ⟨⟨fit_good room c _ hc, hs⟩, i.1, by omega⟩

theorem shrink_zero : (cs : Trees) → cs.Good → shrink room cs 0 = (cs, 0)
  | .nil, _ => by simp [shrink]
  | .cons _ c cs, g => by
    simp only [Trees.Good] at g
    simp [shrink, shrink_zero cs g.2, fit_back room c g.1]

/-- With the pointer back at the press, every frame has what it had. -/
theorem drag_back (p : Bool) (c : Tree) (cs shrunk : Trees) (hc : c.Good) (hr : shrunk.Good) :
    drag room p c cs shrunk 0 = (.cons p c cs, shrunk) := by
  simp [drag, shrink_zero room shrunk hr, fit_back room c hc]
