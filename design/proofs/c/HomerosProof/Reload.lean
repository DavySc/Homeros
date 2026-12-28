/-! # A file changed on disk by another program ('autoread')

FileReload.tla for any number of steps, with the bytes and the identities.  One buffer and its file; `step` holds what core.c does
between two turns of the loop.  Another program may also change the file inside a read or a save (`later`).
The C it follows is main's with two repairs: `look` after a load sets the timer too, and a rename keeps the identity it had. -/

namespace Homeros.Reload

abbrev Bytes := List UInt8

set_option linter.unusedSectionVars false
set_option linter.unusedVariables false

variable {Id : Type} [DecidableEq Id]

structure S (Id : Type) where
  file : Option (Id × Bytes)   -- the file: identity (dev, ino, size, time) and bytes; none: there is no file
  used : List Id               -- every identity there has been
  text : Bytes                 -- what the buffer would be saved as
  base : Bytes                 -- the same at the last load or save: what undo comes back to
  id : Option Id               -- the buffer's `id`
  modified : Bool
  changed : Bool
  pending : Bool               -- the watch has an event that the loop has not read
  armed : Bool                 -- `settle`'s timer is set
  failed : Bool                -- the file is there and could not be read (or no memory)

/-- What the file can become by another program: gone, or something with an identity of its own. -/
def New (used : List Id) (f : Option (Id × Bytes)) : Prop := ∀ y d, f = some (y, d) → y ∉ used
def ids (f : Option (Id × Bytes)) (u : List Id) : List Id := match f with | some (y, _) => y :: u | none => u
def S.now (s : S Id) : Option Id := s.file.map (·.1)

/-- Another program changes the file. -/
def S.out (s : S Id) (f : Option (Id × Bytes)) : S Id := { s with file := f, used := ids f s.used, pending := true }

/-- The loop reads the watch's events (`core_watch`), or looks after a load or a rename. -/
def S.look (s : S Id) : S Id :=
  { s with pending := false, changed := s.changed || decide (s.id ≠ s.now), armed := s.armed || decide (s.id ≠ s.now) }

/-- The buffer takes text `c`, read from a file that was `x` when it was opened. -/
def S.take (s : S Id) (x : Option Id) (c : Bytes) : S Id := { s with text := c, base := c, id := x, modified := false, changed := false, failed := false }

/-- What happens by itself: another program, or a turn of the loop. -/
inductive Own (s : S Id) : S Id → Prop
  | outside {f} : New s.used f → Own s (s.out f)
  | wake : Own s s.look
  /- the timer (`settle`) -/
  | idle : (s.changed = true → s.modified = true) → Own s { s with armed := false }
  | read {x d} : s.changed = true → s.modified = false → s.file = some (x, d) → Own s { s.take (some x) d with armed := false }
  | readLate {x d f} (c : Bytes) : s.changed = true → s.modified = false → s.file = some (x, d) → New s.used f → Own s ({ s.take (some x) c with armed := false }.out f)
  | gone : s.changed = true → s.modified = false → s.file = none → Own s { s with id := none, changed := false, armed := false }
  | cannot : s.changed = true → s.modified = false → Own s { s with armed := false, failed := true }

/-- What the user does. -/
inductive User (s : S Id) : S Id → Prop
  | edit (t : Bytes) : User s { s with text := t, modified := true }
  | undo : s.modified = true → User s { s with text := s.base, modified := false, armed := s.armed || s.changed }
  | save {y} : y ∉ s.used → User s ({ s.take (some y) s.text with modified := false }.out (some (y, s.text)))
  | saveLate {y f} : y ∉ s.used → New (y :: s.used) f → User s (({ s.take (some y) s.text with modified := false }.out (some (y, s.text))).out f)
  | again {x d} : s.file = some (x, d) → User s (s.take (some x) d)                -- `:e!`
  | againLate {x d f} (c : Bytes) : s.file = some (x, d) → New s.used f → User s ((s.take (some x) c).out f)
  | againGone : s.file = none → User s (s.take none [])
  | rename : User s { s with pending := true }                                     -- the same file under another name
  | copy {x y d} : s.id = some x → s.file = some (x, d) → y ∉ s.used → User s ({ s with id := some y }.out (some (y, d)))   -- to another file system

def Step (s s' : S Id) : Prop := Own s s' ∨ User s s'

/-- What always holds. -/
structure Inv (s : S Id) : Prop where
  known : ∀ x d, s.file = some (x, d) → x ∈ s.used
  held : ∀ x, s.id = some x → x ∈ s.used
  /-- the identity the buffer holds is that of the text it had from the file -/
  true_ : ∀ x d, s.file = some (x, d) → s.id = some x → s.base = d
  clean : s.modified = false → s.text = s.base
  /-- a change is noticed, or will be when the loop reads the event -/
  noticed : s.id ≠ s.now → s.pending = true ∨ s.changed = true
  /-- and then read, or will be when the timer fires -/
  due : s.changed = true → s.modified = false → s.armed = true ∨ s.failed = true

/-- A file just loaded, its watch set, not yet looked at; it may have changed since the read. -/
def start (x : Option Id) (c : Bytes) (f : Option (Id × Bytes)) (used : List Id) : S Id := ⟨f, used, c, c, x, false, false, true, false, false⟩

inductive Run : S Id → Prop
  | start {x c f used} : (∀ y d, f = some (y, d) → y ∈ used) → (∀ y, x = some y → y ∈ used) → (∀ y d, f = some (y, d) → x = some y → c = d) → Run (start x c f used)
  | step {s s'} : Run s → Step s s' → Run s'

theorem Inv.out {s : S Id} {f} (h : Inv s) (hf : New s.used f) : Inv (s.out f) := by
  refine ⟨?_, ?_, ?_, h.clean, fun _ => .inl rfl, h.due⟩
  · rintro x d (rfl : f = _); exact .head _
  · intro x hx; have := h.held x hx; show x ∈ ids f s.used; unfold ids; split
    · exact .tail _ this
    · exact this
  · rintro x d (rfl : f = _) hi; exact absurd (h.held x hi) (hf x d rfl)

theorem Inv.take {s : S Id} {x d} (h : Inv s) (hf : s.file = some (x, d)) : Inv (s.take (some x) d) :=
  ⟨h.known, fun y e => by cases e; exact h.known _ _ hf, fun y d' e e' => by cases e'; have e : s.file = _ := e; rw [hf] at e; cases e; rfl,
   fun _ => rfl, fun e => absurd (by show some x = s.file.map (·.1); rw [hf]; rfl) e, nofun⟩

theorem Inv.unarm {s : S Id} (h : Inv s) (hc : s.changed = true → s.modified = false → s.failed = true) : Inv { s with armed := false } :=
  ⟨h.known, h.held, h.true_, h.clean, h.noticed, fun a b => .inr (hc a b)⟩

/-- A read that another program came into: it may give anything, but the file's identity is new. -/
theorem Inv.late {s : S Id} {x : Id} {f} (c : Bytes) (b : Bool) (h : Inv s) (hx : x ∈ s.used) (hf : New s.used f) : Inv ({ s.take (some x) c with armed := b }.out f) := by
  refine ⟨?_, ?_, ?_, fun _ => rfl, fun _ => .inl rfl, nofun⟩
  · rintro y d (rfl : f = _); exact .head _
  · intro y e; cases e; show x ∈ ids f s.used; unfold ids; split
    · exact .tail _ hx
    · exact hx
  · rintro y d (rfl : f = _) e; cases e; exact absurd hx (hf _ d rfl)

theorem Inv.save {s : S Id} {y : Id} (h : Inv s) : Inv ({ s.take (some y) s.text with modified := false }.out (some (y, s.text))) :=
  ⟨fun _ _ e => by cases e; exact .head _, fun _ e => by cases e; exact .head _, fun _ _ e _ => by cases e; rfl, fun _ => rfl, fun _ => .inl rfl, nofun⟩

theorem Own.inv {s s' : S Id} (h : Inv s) (d : Own s s') : Inv s' := by
  cases d with
  | outside hf => exact h.out hf
  | wake =>
    refine ⟨h.known, h.held, h.true_, h.clean, fun e => .inr ?_, fun c m => ?_⟩
    · have e : s.id ≠ s.now := e
      simp [S.look, e]
    · by_cases e : s.id = s.now
      · have := h.due (by simpa [S.look, e] using c) m; simpa [S.look, e] using this
      · exact .inl (by simp [S.look, e])
  | idle hc => exact h.unarm fun a b => by rw [hc a] at b; cases b
  | read _ _ hf => exact (h.take hf).unarm nofun
  | readLate c _ _ hf hn => exact h.late c false (h.known _ _ hf) hn
  | gone _ _ hf => exact ⟨h.known, nofun, fun _ _ _ => nofun, h.clean, fun e => absurd (by show none = s.file.map (·.1); rw [hf]; rfl) e, nofun⟩
  | cannot _ _ => exact ⟨h.known, h.held, h.true_, h.clean, h.noticed, fun _ _ => .inr rfl⟩

theorem User.inv {s s' : S Id} (h : Inv s) (d : User s s') : Inv s' := by
  cases d with
  | edit t => exact ⟨h.known, h.held, h.true_, nofun, h.noticed, nofun⟩
  | undo _ => exact ⟨h.known, h.held, h.true_, fun _ => rfl, h.noticed, fun c _ => .inl (by have c : s.changed = true := c; simp [c])⟩
  | save _ => exact h.save
  | saveLate _ hf => exact h.save.out hf
  | again hf => exact h.take hf
  | againLate c hf hn => exact h.late c s.armed (h.known _ _ hf) hn
  | againGone hf => exact ⟨h.known, nofun, fun _ _ _ => nofun, fun _ => rfl, fun e => absurd (by show none = s.file.map (·.1); rw [hf]; rfl) e, nofun⟩
  | rename => exact ⟨h.known, h.held, h.true_, h.clean, fun _ => .inl rfl, h.due⟩
  | copy hi hf hy =>
    refine ⟨fun _ _ e => by cases e; exact .head _, fun _ e => by cases e; exact .head _, fun _ _ e _ => by cases e; exact h.true_ _ _ hf hi, h.clean, fun _ => .inl rfl, h.due⟩

theorem Run.inv {s : S Id} (h : Run s) : Inv s := by
  induction h with
  | start h1 h2 h3 => exact ⟨h1, h2, h3, fun _ => rfl, fun _ => .inl rfl, nofun⟩
  | step _ d ih => exact d.elim (Own.inv ih) (User.inv ih)

/-- **Fresh**: with the events read and the timer fired, a buffer without changes of its own shows the file as it is; when there is none it keeps its text and knows. -/
theorem fresh {s : S Id} (h : Run s) (hp : s.pending = false) (ha : s.armed = false) (hf : s.failed = false) (hm : s.modified = false) :
    s.id = s.now ∧ ∀ x d, s.file = some (x, d) → s.text = d := by
  have i := h.inv
  have hc : s.changed = false := by
    cases c : s.changed with
    | false => rfl
    | true => rcases i.due c hm with e | e
              · rw [ha] at e; cases e
              · rw [hf] at e; cases e
  have hid : s.id = s.now := Decidable.byContradiction fun e => (i.noticed e).elim (by rw [hp]; nofun) (by rw [hc]; nofun)
  exact ⟨hid, fun x d e => (i.clean hm).trans (i.true_ x d e (by rw [hid, S.now, e]; rfl))⟩

/-- **Warned**: a changed file under a changed buffer is marked, once the event is read. -/
theorem warned {s : S Id} (h : Run s) (hp : s.pending = false) (hn : s.id ≠ s.now) : s.changed = true := (h.inv.noticed hn).resolve_left (by rw [hp]; nofun)

/-- **What `:w` replaces**: it goes on only when the file has the identity the buffer holds (`save_asm`), and then the file has the bytes the buffer had from it. -/
theorem replaced {s : S Id} (h : Run s) {x d} (hf : s.file = some (x, d)) (hi : s.id = some x) : s.base = d := h.inv.true_ x d hf hi

/-- **Kept**: nothing that happens by itself touches a text with changes in it, nor the text of a file that is gone. -/
theorem kept {s s' : S Id} (d : Own s s') (h : s.modified = true ∨ s.file = none) : s'.text = s.text ∧ s'.modified = s.modified ∧ s'.base = s.base := by
  cases d <;> simp_all [S.out, S.look]

/-- **Own**: a save leaves no mark, and once its event is read there is still none, unless another program came after it. -/
theorem own {s : S Id} {y : Id} : let t := ({ s.take (some y) s.text with modified := false }.out (some (y, s.text))).look
    t.changed = false ∧ t.pending = false ∧ t.id = t.now := by simp [S.look, S.out, S.take, S.now]

#print axioms fresh
#print axioms warned
#print axioms replaced
#print axioms kept
#print axioms own

end Homeros.Reload
