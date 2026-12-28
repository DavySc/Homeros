import HomerosProof.Disk

/-! # Saving by a swap: file_save of src/file/file.c

`Go` is the order of the C's calls, with every answer they can get; other programs come in between any two (`Runs`).
Proved: `whole`, at every moment and after a power cut at every moment the name holds a text that somebody put there
whole, ours or another program's; `written`, a save that says so has written it; `spared`, nothing another
program wrote is destroyed unless we had loaded it, or `:w!` was asked, or the file system has no exchange. -/

namespace Homeros.Disk

set_option linter.unusedSectionVars false

variable {N Id : Type} [DecidableEq N] [Sized Id]

inductive Res | ok | changed | kept | err

inductive Pc (N Id : Type)
  | start
  | temp (now : Option Id)                       -- the check is passed: what it saw
  | fill (now : Option Id) (t : N) (i k : Nat)   -- k bytes are in the temp
  | full (now : Option Id) (t : N) (i : Nat)     -- and durable
  | ready (now : Option Id) (t : N) (i : Nat) (x : Id)
  | plain (now : Option Id) (t : N) (i : Nat) (x : Id)   -- no exchange
  | out (now : Id) (t : N) (i : Nat) (x : Id)    -- swapped
  | same (t : N) (i : Nat) (x : Id)              -- what came out is what the check saw
  | names (r : Res) (t : N) (i : Nat) (x : Id)
  | drop (r : Option Res) (t : N)                -- the temp goes; `none`: on in place
  | place
  | done (r : Res) (t : N) (i : Nat) (x : Id) (synced : Bool)
  | stop (r : Res)                               -- nothing written

section
variable (path : N) (new : Bytes) (seen : Option Id) (force : Prop)

def Fine (now : Option Id) : Prop := now = none ∨ force ∨ now = seen

inductive Go : Pc N Id → Act N Id → Pc N Id → Prop
  | look0 : Go .start (.look path none) (.stop .err)
  | look {now} : Fine seen force now → Go .start (.look path (some now)) (.temp now)
  | links {x} : Fine seen force (some x) → Go .start (.look path (some (some x))) .place
  | other {x} : ¬ Fine seen force (some x) → Go .start (.look path (some (some x))) (.stop .changed)
  | temp {now t i} : t ≠ path → Go (.temp now) (.make t (some i)) (.fill now t i 0)
  | notemp {now t} : Go (.temp now) (.make t none) (.stop .err)
  | nodir {x t} : Go (.temp (some x)) (.make t none) .place
  | fill {now t i k s} : s <+: new.drop k → Go (.fill now t i k) (.wr i k s) (.fill now t i (k + s.length))
  | full {now t i k} : new.length ≤ k → Go (.fill now t i k) (.sync i) (.full now t i)
  | nofill {now t i k} : Go (.fill now t i k) .fail (.drop (some .err) t)
  | owner {x t i} : Go (.fill (some x) t i 0) .fail (.drop none t)
  | ident {now t i x} : Go (.full now t i) (.fstat i (some x)) (.ready now t i x)
  | noident {now t i} : Go (.full now t i) (.fstat i none) (.drop (some .err) t)
  | swap {y t i x} : Go (.ready (some y) t i x) (.swap t path) (.out y t i x)
  | move {t i x} : Go (.ready none t i x) (.move t path) (.names .ok t i x)
  | noswap {now t i x r} : r = .err ∨ r = .changed → Go (.ready now t i x) .fail (.drop (some r) t)
  | plain {now t i x} : Go (.ready now t i x) .fail (.plain now t i x)
  | over {t i x} : force → Go (.ready none t i x) (.ren t path) (.names .ok t i x)
  | free {now t i x} : Go (.plain now t i x) (.look path (some none)) (.plain now t i x)
  | taken {t i x y} : Go (.plain none t i x) (.look path (some y)) (.drop (some .changed) t)
  | unseen {t i x r} : r = .err ∨ r = .changed → Go (.plain none t i x) (.look path none) (.drop (some r) t)
  | ren {now t i x} : Go (.plain now t i x) (.ren t path) (.names .ok t i x)
  | noren {now t i x r} : r = .err ∨ r = .changed → Go (.plain now t i x) .fail (.drop (some r) t)
  | same {y t i x} : Go (.out y t i x) (.look t (some (some y))) (.same t i x)
  | differs {y t i x o} : o ≠ some (some y) → Go (.out y t i x) (.look t o) (.names .kept t i x)
  | del {t i x} : Go (.same t i x) (.del t) (.names .ok t i x)
  | nodel {t i x} : Go (.same t i x) .fail (.names .ok t i x)
  | names {r t i x} : Go (.names r t i x) (.syncdir path) (.done r t i x true)
  | nonames {r t i x} : Go (.names r t i x) .fail (.done r t i x false)
  | drop {t r} : Go (.drop (some r) t) (.del t) (.stop r)
  | nodrop {t r} : Go (.drop (some r) t) .fail (.stop r)
  | dropin {t} : Go (.drop none t) (.del t) .place
  | nodropin {t} : Go (.drop none t) .fail .place

/-- What the save meets: a disk on which nobody has destroyed anything yet, and what `path` may hold is `vers`. -/
structure Begins (w : W N Id) : Prop where
  sane : w.Sane
  vers : ∀ e, w.may path e → e.map (fun i => (w.ino i).data) ∈ w.vers
  gone : w.gone = []
  blind : w.blind = false

/-- A save and other programs, up to some moment. -/
inductive Runs : Pc N Id → W N Id → Prop
  | start {w} : Begins path w → Runs .start w
  | go {p p' a w w'} : Runs p w → Go path new seen force p a p' → Does path w a w' → Runs p' w'
  | other {p w w'} : Runs p w → Other path w w' → Runs p w'
end

/-! ## What stays true -/

section
variable {path : N} {new : Bytes} {w w' : W N Id} {t n : N} {i j : Nat} {x : Ino Id} {b : Prop} {o : Option Nat}

/-- An entry that names a text somebody put there whole; `b`: ours counts. -/
def Whole (new : Bytes) (b : Prop) (w : W N Id) (e : Option Nat) : Prop :=
  e.map (fun i => (w.ino i).data) ∈ w.vers ∨ b ∧ ∃ i, e = some i ∧ (w.ino i).data = new ∧ (w.ino i).cold = true

def Holds (path : N) (new : Bytes) (b : Prop) (w : W N Id) : Prop := ∀ e, w.may path e → Whole new b w e

/-- The file `i` at `t`, where nobody comes. -/
structure Own (path : N) (w : W N Id) (t : N) (i : Nat) (x : Ino Id) : Prop where
  ne : t ≠ path
  at_ : w.name t = some i
  is_ : w.ino i = x
  off : w.name path ≠ some i
  made : i < w.made

/-- `path` never named `i`. -/
def Hid (path : N) (w : W N Id) (i : Nat) : Prop := ¬ w.may path (some i)

theorem Hid.off (h : Hid path w i) : w.name path ≠ some i := fun e => h (.inl e.symm)

theorem Whole.same (h : Whole new b w o) (he : ∀ i, o = some i → w'.ino i = w.ino i) (hv : ∀ v ∈ w.vers, v ∈ w'.vers) : Whole new b w' o := by
  rcases h with h | ⟨hb, i, rfl, h⟩
  · left
    have : o.map (fun i => (w'.ino i).data) = o.map (fun i => (w.ino i).data) := by cases o <;> simp [he]
    rw [this]; exact hv _ h
  · right; exact ⟨hb, i, rfl, by rw [he i rfl]; exact h⟩

theorem Other.own (d : Other path w w') (h : Own path w t j x) : Own path w' t j x := by
  obtain ⟨h1, h2, h3, h4, h5⟩ := h
  cases d
  case write i s y c hi hy _ =>
    have : j ≠ i := fun e => h4 (e ▸ hi)
    exact ⟨h1, h2, (upd_ne _ _ this).trans h3, h4, h5⟩
  case put s y c hy _ =>
    refine ⟨h1, (upd_ne _ _ h1).trans h2, (upd_ne _ _ (Nat.ne_of_lt h5)).trans h3, ?_, Nat.lt_succ_of_lt h5⟩
    show upd _ _ _ _ ≠ _
    rw [upd_same]; intro e; cases e; exact Nat.lt_irrefl _ h5
  case remove =>
    refine ⟨h1, (upd_ne _ _ h1).trans h2, h3, ?_, h5⟩
    show upd _ _ _ _ ≠ _
    rw [upd_same]; exact nofun

theorem Other.hid (d : Other path w w') (h : Hid path w j) (hj : j < w.made) : Hid path w' j := by
  cases d
  case write => exact h
  case put =>
    intro e
    have e := (may_point (w := W.set _ _ _)).1 e
    rw [ite_eq_left rfl] at e
    exact e.elim (fun e => by cases e; exact Nat.lt_irrefl _ hj) h
  case remove =>
    intro e
    have e := may_point.1 e
    rw [ite_eq_left rfl] at e
    exact e.elim nofun h

theorem Other.entry (s : w.Sane) (d : Other path w w') {e : Option Nat} (he : w'.may path e) : Whole new b w' e ∨ w.may path e ∧ (Whole new b w e → Whole new b w' e) := by
  cases d
  case write i s y c hi hy _ =>
    by_cases hc : e = some i
    · subst hc; left; left; show some (upd w.ino _ _ _).data ∈ _; rw [upd_same]; exact .head _
    · exact .inr ⟨he, fun h => h.same (fun k hk => upd_ne _ _ fun q => hc (by rw [hk, q])) fun v hv => .tail _ hv⟩
  case put s' y c hy _ =>
    have he := (may_point (w := W.set _ _ _)).1 he
    rw [ite_eq_left rfl] at he
    rcases he with rfl | he
    · left; left; show some (upd w.ino _ _ _).data ∈ _; rw [upd_same]; exact .head _
    · exact .inr ⟨he, fun h => h.same (fun k hk => upd_ne _ _ (Nat.ne_of_lt (s.named path k (hk ▸ he)))) fun v hv => .tail _ hv⟩
  case remove =>
    have he := may_point.1 he
    rw [ite_eq_left rfl] at he
    rcases he with rfl | he
    · left; left; exact .head _
    · exact .inr ⟨he, fun h => h.same (fun k _ => rfl) fun v hv => .tail _ hv⟩

theorem Other.holds (s : w.Sane) (d : Other path w w') (h : Holds path new b w) : Holds path new b w' :=
  fun e he => (d.entry s he).elim id fun ⟨h1, h2⟩ => h2 (h e h1)

theorem Holds.step {b' : Prop} (h : Holds path new b w) (hb : b → b')
    (he : ∀ e, w'.may path e → (w.may path e ∧ ∀ i, e = some i → w'.ino i = w.ino i) ∨ b' ∧ ∃ i, e = some i ∧ (w'.ino i).data = new ∧ (w'.ino i).cold = true)
    (hv : w'.vers = w.vers) : Holds path new b' w' := by
  intro e hm
  rcases he e hm with ⟨h1, h2⟩ | h1
  · have := (h e h1).same (w' := w') h2 (by rw [hv]; exact fun _ h => h)
    exact this.imp id fun ⟨q, r⟩ => ⟨hb q, r⟩
  · exact .inr h1

variable (seen : Option Id) (force : Prop)

def Spared (w : W N Id) : Prop := ∀ g ∈ w.gone, force ∨ w.blind = true ∨ seen = some g.id

variable (path new)

structure Base (b : Prop) (w : W N Id) : Prop where
  sane : w.Sane
  holds : Holds path new b w
  spared : Spared seen force w

/-- Our temp: nobody else knows it. -/
structure Mine (w : W N Id) (t : N) (i : Nat) (x : Ino Id) : Prop extends Own path w t i x where
  hid : Hid path w i
  ours : i ∈ w.ours

/-- Another program's file, that came out at `t`. -/
def Theirs (w : W N Id) (t : N) : Prop := ∃ j x, Own path w t j x ∧ some x.data ∈ w.vers

def Placed (w : W N Id) (i : Nat) (x : Ino Id) : Prop := w.quiet = true → w.name path = some i ∧ w.ino i = x

def Inv : Pc N Id → W N Id → Prop
  | .start, w | .place, w | .stop _, w => Base path new seen force False w
  | .temp now, w => Base path new seen force False w ∧ Fine seen force now
  | .fill now t i k, w => Base path new seen force False w ∧ Fine seen force now ∧ ∃ x, Mine path w t i x ∧ x.data = new.take k ∧ k ≤ new.length
  | .full now t i, w => Base path new seen force False w ∧ Fine seen force now ∧ ∃ x, Mine path w t i x ∧ x.data = new ∧ x.cold = true
  | .ready now t i y, w | .plain now t i y, w => Base path new seen force False w ∧ Fine seen force now ∧ Mine path w t i ⟨new, y, true⟩
  | .out y t i x, w => Base path new seen force True w ∧ Fine seen force (some y) ∧ Theirs path w t ∧ Placed path w i ⟨new, x, true⟩
  | .same t i x, w => Base path new seen force True w ∧ (∃ j z, Own path w t j z ∧ (force ∨ seen = some z.id)) ∧ Placed path w i ⟨new, x, true⟩
  | .names r t i x, w => Base path new seen force True w ∧ (r = .kept → Theirs path w t) ∧ Placed path w i ⟨new, x, true⟩
  | .drop _ t, w => Base path new seen force False w ∧ ∃ i x, Mine path w t i x
  | .done r t i x s, w => Base path new seen force True w ∧ (r = .kept → Theirs path w t) ∧ Placed path w i ⟨new, x, true⟩ ∧ (s = true → w.quiet = true → w.was path = [])

variable {path new seen force}

theorem Other.quiet (d : Other path w w') : w'.quiet = false := by cases d <;> rfl
theorem Other.placed (d : Other path w w') {x : Ino Id} : Placed path w' i x := fun h => by rw [d.quiet] at h; cases h
theorem Other.base (d : Other path w w') (h : Base path new seen force b w) : Base path new seen force b w' :=
  ⟨d.sane h.sane, d.holds h.sane h.holds, by cases d <;> exact h.spared⟩
theorem Other.mine (d : Other path w w') (h : Mine path w t j x) : Mine path w' t j x :=
  ⟨d.own h.toOwn, d.hid h.hid h.made, by cases d <;> exact h.ours⟩
theorem Other.theirs (d : Other path w w') (h : Theirs path w t) : Theirs path w' t := by
  obtain ⟨j, x, h1, h2⟩ := h
  exact ⟨j, x, d.own h1, by cases d <;> first | exact h2 | exact .tail _ h2⟩

theorem Inv.other {p : Pc N Id} (h : Inv path new seen force p w) (d : Other path w w') : Inv path new seen force p w' := by
  cases p <;> simp only [Inv] at h ⊢
  case start | place | stop => exact d.base h
  case temp => exact ⟨d.base h.1, h.2⟩
  case fill | full => obtain ⟨h1, h2, x, h3, h4⟩ := h; exact ⟨d.base h1, h2, x, d.mine h3, h4⟩
  case ready | plain => exact ⟨d.base h.1, h.2.1, d.mine h.2.2⟩
  case out => exact ⟨d.base h.1, h.2.1, d.theirs h.2.2.1, d.placed⟩
  case same => obtain ⟨h1, ⟨j, z, h2, h3⟩, h4⟩ := h; exact ⟨d.base h1, ⟨j, z, d.own h2, h3⟩, d.placed⟩
  case names => exact ⟨d.base h.1, fun e => d.theirs (h.2.1 e), d.placed⟩
  case drop => obtain ⟨h1, i, x, h2⟩ := h; exact ⟨d.base h1, i, x, d.mine h2⟩
  case done => exact ⟨d.base h.1, fun e => d.theirs (h.2.1 e), d.placed, fun _ q => by rw [d.quiet] at q; cases q⟩

/-! ## Our own calls -/

/-- Only the proof's own `quiet` differs. -/
theorem Base.quiet {q : Bool} (h : Base path new seen force b w) : Base path new seen force b { w with quiet := q } :=
  ⟨h.sane.ghost rfl rfl rfl rfl rfl, h.holds, h.spared⟩
theorem Mine.quiet {q : Bool} (h : Mine path w t i x) : Mine path { w with quiet := q } t i x := ⟨⟨h.ne, h.at_, h.is_, h.off, h.made⟩, h.hid, h.ours⟩

/-- A file that `path` never named changes. -/
theorem Base.set (h : Base path new seen force b w) (hi : Hid path w i) (hx : Sized.size x.id = x.data.length) : Base path new seen force b (w.set i x) :=
  ⟨h.sane.set hx, h.holds.step id (fun e he => .inl ⟨he, fun k hk => upd_ne _ _ fun q => hi (by rw [← q, ← hk]; exact he)⟩) rfl, h.spared⟩
theorem Mine.set {y : Ino Id} (h : Mine path w t i x) : Mine path (w.set i y) t i y := ⟨⟨h.ne, h.at_, upd_same _ _ _, h.off, h.made⟩, h.hid, h.ours⟩

theorem may_other (h : t ≠ path) {e} : (w.point t o).may path e ↔ w.may path e := by rw [may_point, ite_eq_right h.symm]

/-- The temp's name goes. -/
theorem Base.del (h : Base path new seen force b w) (ht : t ≠ path) (_ : w.name t = some j) (hg : j ∈ w.ours ∨ force ∨ seen = some (w.ino j).id) :
    Base path new seen force b ((w.lose (some j)).point t none) := by
  refine ⟨((h.sane.ghost (w' := w.lose _) rfl rfl rfl rfl rfl).point fun _ e => by cases e), h.holds.step id (fun e he => .inl ⟨(may_other (w := w.lose _) ht).1 he, fun _ _ => rfl⟩) rfl, ?_⟩
  intro g hm
  have hm : g ∈ ((((some j).filter fun i => decide (i ∉ w.ours)).map w.ino).toList ++ w.gone) := hm
  rcases List.mem_append.1 hm with hm | hm
  · by_cases hc : j ∈ w.ours
    · simp [Option.filter, hc] at hm
    · simp [Option.filter, hc] at hm
      subst hm
      exact (hg.resolve_left hc).imp id .inr
  · exact h.spared g hm

/-- Our whole durable file gets the name. -/
theorem Base.arrive {b' : Prop} {y : Id} (h : Base path new seen force b w) (hb : b → b') (hb' : b') (hm : w.ino i = ⟨new, y, true⟩) (hs : w'.Sane) (h1 : w'.ino = w.ino) (h2 : w'.vers = w.vers)
    (h3 : ∀ e, w'.may path e → e = some i ∨ w.may path e) (h4 : Spared seen force w') : Base path new seen force b' w' := by
  refine ⟨hs, h.holds.step hb (fun e he => ?_) h2, h4⟩
  rcases h3 e he with rfl | he
  · exact .inr ⟨hb', i, rfl, by rw [h1, hm], by rw [h1, hm]⟩
  · exact .inl ⟨he, fun _ _ => by rw [h1]⟩

theorem over_take {k : Nat} {s : Bytes} (hs : s <+: new.drop k) (hk : k ≤ new.length) : over (new.take k) k s = new.take (k + s.length) := by
  have hl : (new.take k).length = k := List.length_take_of_le hk
  have h := (over_piece (d := new.take k) (by omega) (by rw [List.take_take, Nat.min_self]) hs hk).2
  rwa [List.take_of_length_le] at h
  rw [over, List.length_append, List.length_append, fit_length, List.length_drop]; omega

theorem Inv.go {p p' : Pc N Id} {a : Act N Id} (h : Inv path new seen force p w) (g : Go path new seen force p a p') (d : Does path w a w') : Inv path new seen force p' w' := by
  have hs' := fun hs => d.sane hs
  cases g <;> simp only [Inv] at h ⊢
  case look0 | notemp | nodir | other => cases d <;> first | exact h | exact h.1 | exact h.quiet
  case look f => cases d <;> exact ⟨h.quiet, f⟩
  case links => cases d; exact h.quiet
  case temp now t i ht =>
    obtain ⟨h1, h2⟩ := h
    cases d with | @make _ x hn hx _ =>
    have hid : Hid path w w.made := fun e => Nat.lt_irrefl _ (h1.sane.named path _ e)
    have hid' : ∀ e, W.may (W.point (W.set { w with made := w.made + 1, ours := w.made :: w.ours } w.made ⟨[], x, false⟩) t (some w.made)) path e → w.may path e :=
      fun e he => (may_other (w := W.set { w with made := w.made + 1, ours := w.made :: w.ours } w.made ⟨[], x, false⟩) ht).1 he
    refine ⟨⟨hs' h1.sane, h1.holds.step id (fun e he => .inl ⟨hid' e he, fun k hk => upd_ne _ _ fun q => hid (by rw [← q, ← hk]; exact hid' e he)⟩) rfl, h1.spared⟩, h2,
      ⟨[], x, false⟩, ⟨⟨ht, upd_same _ _ _, upd_same _ _ _, ?_, Nat.lt_succ_self _⟩, fun e => hid (hid' _ e), .head _⟩, rfl, Nat.zero_le _⟩
    exact fun e => hid (.inl ((upd_ne w.name _ ht.symm).symm.trans e).symm)
  case fill now t i k s hs =>
    obtain ⟨h1, h2, x, h3, h4, h5⟩ := h
    cases d with | @wr _ _ _ y hy hz =>
    refine ⟨h1.set h3.hid hz, h2, _, h3.set, ?_, ?_⟩
    · show over (w.ino i).data k s = _
      rw [h3.is_, h4, over_take hs h5]
    · have := hs.length_le; rw [List.length_drop] at this; omega
  case full now t i k hk =>
    obtain ⟨h1, h2, x, h3, h4, h5⟩ := h
    cases d
    have hne : ∀ e, w.may path e → ∀ j, e = some j → upd w.ino i { w.ino i with cold := true } j = w.ino j := fun e he j hj => upd_ne _ _ fun q => h3.hid (by rw [← q, ← hj]; exact he)
    refine ⟨⟨hs' h1.sane, h1.holds.step id (fun e he => .inl ⟨he, hne e he⟩) rfl, h1.spared⟩, h2, { w.ino i with cold := true }, ⟨⟨h3.ne, h3.at_, upd_same _ _ _, h3.off, h3.made⟩, h3.hid, h3.ours⟩, ?_, rfl⟩
    show (w.ino i).data = new
    rw [h3.is_, h4, List.take_of_length_le hk]
  case nofill => obtain ⟨h1, h2, x, h3, h4⟩ := h; cases d; exact ⟨h1, _, x, h3⟩
  case owner => obtain ⟨h1, h2, x, h3, h4⟩ := h; cases d; exact ⟨h1, _, x, h3⟩
  case ident =>
    obtain ⟨h1, h2, x, h3, rfl, h5⟩ := h
    cases d
    refine ⟨h1, h2, ⟨h3.ne, h3.at_, ?_, h3.off, h3.made⟩, h3.hid, h3.ours⟩
    rw [h3.is_, ← h5]
  case noident => obtain ⟨h1, h2, x, h3, h4⟩ := h; cases d; exact ⟨h1, _, x, h3⟩
  case swap y t i x =>
    obtain ⟨h1, h2, h3⟩ := h
    cases d with | @swap _ _ i' j hab ha hb =>
    obtain rfl : i' = i := by have := ha.symm.trans h3.at_; cases this; rfl
    have hij : i' ≠ j := fun e => h3.off (e ▸ hb)
    refine ⟨h1.arrive False.elim trivial h3.is_ (hs' h1.sane) rfl rfl (fun e he => ?_) h1.spared, h2, ⟨j, w.ino j, ⟨h3.ne, ?_, rfl, ?_, h1.sane.named _ _ (.inl hb.symm)⟩, ?_⟩, fun _ => ⟨upd_same _ _ _, h3.is_⟩⟩
    · have he := (may_point (w := w.point t (some j))).1 he
      rw [ite_eq_left rfl, may_other h3.ne] at he; exact he
    · show upd (upd w.name t _) path _ t = _
      rw [upd_ne _ _ h3.ne, upd_same]
    · show upd _ path _ path ≠ _
      rw [upd_same]; exact fun e => hij (by cases e; rfl)
    · exact (h1.holds _ (.inl hb.symm)).elim id fun e => e.1.elim
  case move t i x =>
    obtain ⟨h1, h2, h3⟩ := h
    cases d with | @move _ _ i' hab ha hb =>
    obtain rfl : i' = i := by have := ha.symm.trans h3.at_; cases this; rfl
    refine ⟨h1.arrive False.elim trivial h3.is_ (hs' h1.sane) rfl rfl (fun e he => ?_) h1.spared, nofun, fun _ => ⟨upd_same _ _ _, h3.is_⟩⟩
    have he := (may_point (w := w.point t none)).1 he
    rw [ite_eq_left rfl, may_other h3.ne] at he; exact he
  case ren | over =>
    obtain ⟨h1, h2, h3⟩ := h
    cases d with | @ren _ _ i' hab ha =>
    obtain rfl := Option.some.inj (ha.symm.trans h3.at_)
    refine ⟨h1.arrive False.elim trivial h3.is_ (hs' h1.sane) rfl rfl (fun e he => ?_) ?_, nofun, fun _ => ⟨upd_same _ _ _, h3.is_⟩⟩
    · have he := (may_point (w := (w.lose _).point _ none)).1 he
      rw [ite_eq_left rfl, may_other (w := w.lose _) h3.ne] at he; exact he
    · intro g hm
      cases hp : w.name path with
      | some j => exact .inr (.inl (Bool.or_true _))
      | none =>
        have hm : g ∈ (((w.name path).filter fun i => decide (i ∉ w.ours)).map w.ino).toList ++ w.gone := hm
        rw [hp] at hm
        exact (h1.spared g hm).imp id fun e => e.imp (fun e => by show (w.blind || _) = true; rw [e]; rfl) id
  case noswap | noren => obtain ⟨h1, h2, h3⟩ := h; cases d; exact ⟨h1, _, _, h3⟩
  case plain => cases d; exact h
  case free => cases d; exact ⟨h.1.quiet, h.2.1, h.2.2.quiet⟩
  case taken | unseen => cases d <;> first | exact ⟨h.1.quiet, _, _, h.2.2.quiet⟩ | exact ⟨h.1, _, _, h.2.2⟩
  case same y t i x =>
    obtain ⟨h1, h2, ⟨j, z, h3, h4⟩, h5⟩ := h
    generalize ho : some (some y) = o at d
    cases d with
    | @look _ j' hj =>
      obtain rfl : j' = j := by have := hj.symm.trans h3.at_; cases this; rfl
      rw [show (w.quiet || decide (t = path)) = w.quiet by simp [h3.ne]]
      cases ho
      refine ⟨h1, ⟨_, z, h3, ?_⟩, h5⟩
      rcases h2 with h2 | h2 | h2
      · cases h2
      · exact .inl h2
      · exact .inr (by rw [← h2, h3.is_])
    | absent => cases ho
    | nolook => cases ho
  case differs y t i x o _ =>
    obtain ⟨h1, h2, h3, h5⟩ := h
    have ht := h3.choose_spec.choose_spec.1.ne
    have hq : (w.quiet || decide (t = path)) = w.quiet := by simp [ht]
    cases d <;> first | exact ⟨h1, fun _ => h3, h5⟩ | (rw [hq]; exact ⟨h1, fun _ => h3, h5⟩)
  case del t i x =>
    obtain ⟨h1, ⟨j, z, h2, h3⟩, h4⟩ := h
    cases d with | @del _ j' hj =>
    obtain rfl : j' = j := by have := hj.symm.trans h2.at_; cases this; rfl
    refine ⟨h1.del h2.ne hj (.inr (by rw [h2.is_]; exact h3)), nofun, fun q => ⟨(upd_ne _ _ h2.ne.symm).trans (h4 q).1, (h4 q).2⟩⟩
  case nodel => cases d; exact ⟨h.1, nofun, h.2.2⟩
  case names r t i x =>
    obtain ⟨h1, h2, h3⟩ := h
    cases d with | syncdir s hp =>
    refine ⟨⟨hs' h1.sane, h1.holds.step id (fun e he => .inl ⟨he.imp id fun q => ?_, fun _ _ => rfl⟩) rfl, h1.spared⟩, fun e => ?_, h3, fun _ _ => ?_⟩
    · dsimp only at q; split at q <;> first | exact q | cases q
    · obtain ⟨j, z, h4, h5⟩ := h2 e
      exact ⟨j, z, ⟨h4.ne, h4.at_, h4.is_, h4.off, h4.made⟩, h5⟩
    · show (if s path then [] else _) = _
      rw [hp]; rfl
  case nonames => cases d; exact ⟨h.1, h.2.1, h.2.2, nofun⟩
  case drop | dropin =>
    obtain ⟨h1, i, x, h2⟩ := h
    cases d with | @del _ j hj =>
    obtain rfl : j = i := by have := hj.symm.trans h2.at_; cases this; rfl
    exact h1.del h2.ne hj (.inl h2.ours)
  case nodrop | nodropin => cases d; exact h.1

theorem Runs.inv {p : Pc N Id} (h : Runs path new seen force p w) : Inv path new seen force p w := by
  induction h with
  | start h => exact ⟨h.sane, fun e he => .inl (h.vers e he), by rw [Spared, h.gone]; exact fun _ h => by cases h⟩
  | go _ g d ih => exact ih.go g d
  | other _ d ih => exact ih.other d

theorem Inv.base {p : Pc N Id} (h : Inv path new seen force p w) : Base path new seen force True w := by
  have up : Base path new seen force False w → Base path new seen force True w := fun h => ⟨h.sane, h.holds.step False.elim (fun e he => .inl ⟨he, fun _ _ => rfl⟩) rfl, h.spared⟩
  cases p <;> simp only [Inv] at h
  all_goals first | exact up h | exact up h.1 | exact h.1

/-! ## The promises -/

/-- Killed at any moment, or after a power cut at any moment: the name holds the new text, or what was there before or another program put
there (`none`: no file).  After a power cut that is known of a file only if its bytes had reached the disk; of ours they always have. -/
theorem whole {p : Pc N Id} (h : Runs path new seen force p w) (o : Option Bytes) :
    (w.killed path o → o = some new ∨ o ∈ w.vers) ∧
    (w.dark path o → o = some new ∨ o ∈ w.vers ∨ ∃ i, w.may path (some i) ∧ (w.ino i).cold = false) := by
  have hh := h.inv.base.holds
  constructor
  · rintro rfl
    rcases hh _ (.inl rfl) with h | ⟨-, i, h1, h2, -⟩
    · exact .inr h
    · left; rw [h1]; exact congrArg some h2
  · rintro ⟨e, he, hd⟩
    cases e with
    | none => subst hd; exact .inr (.inl ((hh _ he).elim id fun ⟨_, _, h, _⟩ => by cases h))
    | some i =>
      obtain ⟨d, rfl, hd⟩ := hd
      cases hc : (w.ino i).cold with
      | false => exact .inr (.inr ⟨i, he, hc⟩)
      | true =>
        rw [hd hc]
        rcases hh _ he with h | ⟨-, j, h1, h2, -⟩
        · exact .inr (.inl h)
        · left; cases h1; exact congrArg some h2

/-- A save that did not say it wrote changed nothing at the name, at any moment. -/
theorem unwritten {r : Res} (h : Runs path new seen force (.stop r) w) : w.killed path o' → o' ∈ w.vers := by
  rintro rfl
  exact (h.inv.holds _ (.inl rfl)).elim id fun h => h.1.elim

/-- A save that says it wrote did: while nobody else has written since, the name holds the new text, now and, if the
directory was synced, after a power cut; and what it found instead of what it had checked is still there. -/
theorem written {r : Res} {t : N} {x : Id} {s : Bool} (h : Runs path new seen force (.done r t i x s) w) :
    (w.quiet = true → w.killed path (some new) ∧ (w.ino i).id = x ∧ (s = true → ∀ o, w.dark path o → o = some new)) ∧
    (r = .kept → ∃ o ∈ w.vers, o.isSome ∧ w.killed t o) := by
  obtain ⟨h1, h2, h3, h4⟩ := h.inv
  refine ⟨fun q => ?_, fun e => ?_⟩
  · obtain ⟨a, b⟩ := h3 q
    refine ⟨by rw [W.killed, a]; simp [b], by rw [b], fun hs o => ?_⟩
    rintro ⟨e, he, hd⟩
    rcases he with rfl | he
    · rw [a] at hd
      obtain ⟨d, rfl, hd⟩ := hd
      rw [hd (by rw [b]), b]
    · rw [h4 hs q] at he; cases he
  · obtain ⟨j, x, h5, h6⟩ := h2 e
    exact ⟨_, h6, rfl, by rw [W.killed, h5.at_]; simp [h5.is_]⟩

/-- A plain save destroys nothing but what we had loaded, unless the file system has no exchange. -/
theorem spared {p : Pc N Id} (h : Runs path new seen False p w) (hb : w.blind = false) : ∀ g ∈ w.gone, seen = some g.id :=
  fun g hg => (h.inv.base.spared g hg).elim False.elim fun h => h.elim (fun h => by rw [hb] at h; cases h) id

#print axioms whole
#print axioms written
#print axioms spared
end
end Homeros.Disk
