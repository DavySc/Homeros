import HomerosProof.SaveS

/-! # `file_save`: every moment of what the C does

`Did`: the disk goes on, by the calls of a list and what they were answered, with other programs in between.
`moment`: whatever `save_ok` says the C did, up to any call of it the disk is one that the models reach; so
`safe` holds of it, killed there or after a power cut there. -/

namespace Homeros.Reader.Sv

open Homeros.Disk
open CompCert4Lean CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.Memory CompCert4Lean.Common.ExternalCalls CompCert4Lean.Cfrontend.Clight
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

abbrev World := Disk.W FPath Fid

inductive Did (path : FPath) : World → List Act → World → Prop
  | nil {w} : Did path w [] w
  | other {w w1 w2 l} : Other path w w1 → Did path w1 l w2 → Did path w l w2
  | act {w w1 w2 a l} : Does path w a w1 → Did path w1 l w2 → Did path w (a :: l) w2

variable {path : FPath} {w w' w1 w2 : World} {l l1 l2 : List Act}

theorem Did.split (h : Did path w l w2) : ∀ l1 l2, l = l1 ++ l2 → ∃ w1, Did path w l1 w1 ∧ Did path w1 l2 w2 := by
  induction h with
  | nil => intro l1 l2 e; obtain ⟨rfl, rfl⟩ := List.append_eq_nil_iff.1 e.symm; exact ⟨_, .nil, .nil⟩
  | other d h ih => intro l1 l2 e; obtain ⟨w1, a, b⟩ := ih l1 l2 e; exact ⟨w1, .other d a, b⟩
  | @act w w1 w2 a l d h ih =>
    intro l1 l2 e
    cases l1 with
    | nil => subst e; exact ⟨w, .nil, .act d h⟩
    | cons b l1 =>
      obtain ⟨e1, e2⟩ := List.cons.inj e; subst e1
      obtain ⟨w1, a, b⟩ := ih l1 l2 e2; exact ⟨w1, .act d a, b⟩

theorem Path.split {P : Type} {G : P → Act → P → Prop} {p q : P} (h : Path G p l q) : ∀ l1 l2, l = l1 ++ l2 → ∃ r, Path G p l1 r ∧ Path G r l2 q := by
  induction h with
  | nil => intro l1 l2 e; obtain ⟨rfl, rfl⟩ := List.append_eq_nil_iff.1 e.symm; exact ⟨_, .nil, .nil⟩
  | step g h ih =>
    intro l1 l2 e
    cases l1 with
    | nil => subst e; exact ⟨_, .nil, .step g h⟩
    | cons b l1 => obtain ⟨e1, e2⟩ := List.cons.inj e; subst e1; obtain ⟨r, a, b⟩ := ih l1 l2 e2; exact ⟨r, .step g a, b⟩
  | check g h ih =>
    intro l1 l2 e
    cases l1 with
    | nil => subst e; exact ⟨_, .nil, .check g h⟩
    | cons b l1 => obtain ⟨e1, e2⟩ := List.cons.inj e; subst e1; obtain ⟨r, a, b⟩ := ih l1 l2 e2; exact ⟨r, .check g a, b⟩
  | skip h ih =>
    intro l1 l2 e
    cases l1 with
    | nil => subst e; exact ⟨_, .nil, .skip h⟩
    | cons b l1 => obtain ⟨e1, e2⟩ := List.cons.inj e; subst e1; obtain ⟨r, a, b⟩ := ih l1 l2 e2; exact ⟨r, .skip a, b⟩

/-- `quiet` is the proof's own: the disk does not ask for it. -/
theorem does_any {a : Act} {q : Bool} (d : Does path w a w1) (hq : w.quiet = true → q = true) : ∃ q1, (w1.quiet = true → q1 = true) ∧ Does path { w with quiet := q } a { w1 with quiet := q1 } := by
  have o : ∀ b : Bool, (w.quiet || b) = true → (q || b) = true := fun b h => by
    rcases Bool.or_eq_true_iff.1 h with h | h
    · rw [hq h]; rfl
    · rw [h, Bool.or_true]
  cases d with
  | absent h => exact ⟨_, o _, .absent h⟩
  | look h => exact ⟨_, o _, .look h⟩
  | nolook => exact ⟨_, hq, .nolook⟩
  | fstat => exact ⟨_, hq, .fstat⟩
  | nofstat => exact ⟨_, hq, .nofstat⟩
  | check => exact ⟨_, id, .check⟩
  | nocheck => exact ⟨_, hq, .nocheck⟩
  | make h h1 h2 => exact ⟨_, hq, .make h h1 h2⟩
  | nomake => exact ⟨_, hq, .nomake⟩
  | openf h => exact ⟨_, o _, .openf h⟩
  | noopen => exact ⟨_, hq, .noopen⟩
  | rd h => exact ⟨_, hq, .rd h⟩
  | wr h h1 => exact ⟨_, hq, .wr h h1⟩
  | cut h h1 => exact ⟨_, hq, .cut h h1⟩
  | sync => exact ⟨_, hq, .sync⟩
  | swap h h1 h2 => exact ⟨_, fun _ => rfl, .swap h h1 h2⟩
  | move h h1 h2 => exact ⟨_, fun _ => rfl, .move h h1 h2⟩
  | ren h h1 => exact ⟨_, fun _ => rfl, .ren h h1⟩
  | del h => exact ⟨_, hq, .del h⟩
  | syncdir s h => exact ⟨_, hq, .syncdir s h⟩
  | fail => exact ⟨_, hq, .fail⟩

theorem other_any {q : Bool} (d : Other path w w1) : Other path { w with quiet := q } w1 := by
  cases d with
  | write h h1 h2 => exact .write h h1 h2
  | put h h1 => exact .put h h1
  | remove => exact .remove

/-- A path of a model, and a disk that goes on so, is a run of that model. -/
theorem run {P : Type} {G : P → Act → P → Prop} {R : P → World → Prop} (hg : ∀ {p a p' w w'}, R p w → G p a p' → Does path w a w' → R p' w') (ho : ∀ {p w w'}, R p w → Other path w w' → R p w')
    (hc : ∀ {p i y p' w}, R p w → G p (.check i y) p' → w.quiet = true → w.name path = some i) (h : Did path w l w2) :
    ∀ {p p' q}, (w.quiet = true → q = true) → R p { w with quiet := q } → Path G p l p' → ∃ q', (w2.quiet = true → q' = true) ∧ R p' { w2 with quiet := q' } := by
  induction h with
  | nil => intro p p' q hq r P; cases P; exact ⟨q, hq, r⟩
  | @other w w1 w2 l d h ih =>
    intro p p' q hq r P
    exact ih (q := w1.quiet) id (ho r (other_any d)) P
  | act d h ih =>
    intro p p' q hq r P
    cases P with
    | step g P => obtain ⟨q1, hq1, d1⟩ := does_any d hq; exact ih hq1 (hg r g d1) P
    | skip P => cases d; exact ih hq r P
    | check g P =>
      cases d with
      | fstat => exact ih (q := decide (_ = _)) (fun q => decide_eq_true (hc r g (hq q))) (hg r g .check) P
      | nofstat => exact ih hq (hg r g .nocheck) P

/-- The file in place: until its second look, the name is the open file's while nobody comes. -/
def Open (path : FPath) : Place.Pc FPath Fid → World → Prop
  | .opened i, w | .held i _, w | .copy i _ _ _ _ _, w | .ended i _ _ _, w | .copied i _ _ _, w | .named i _ _ _, w => w.quiet = true → w.name path = some i
  | _, _ => True

variable {new : List UInt8} {seen : Option Fid} {force : Prop}

theorem rd_same {i o : Nat} {s : List UInt8} (d : Does path w (.rd i o s) w') : w' = w := by
  generalize ha : Disk.Act.rd i o s = a at d
  cases d <;> first | rfl | cases ha

theorem Open.of {p : Place.Pc FPath Fid} (h : Place.Runs path new seen force p w) : Open path p w := by
  induction h with
  | start => trivial
  | @other p w w' h d ih => have := d.quiet; cases p <;> first | trivial | exact fun q => by rw [this] at q; cases q
  | go h g d ih =>
    cases g <;> first | trivial | skip
    case openf => cases d with | openf h => exact fun _ => h
    case held => cases d; exact ih
    case make hb => cases d; exact fun q => (upd_ne _ _ (Ne.symm hb)).trans (ih q)
    case ended | read => rw [rd_same d]; exact ih
    all_goals first | (cases d <;> exact ih) | (rename_i k _; cases k <;> trivial) | (rename_i k; cases k <;> trivial)

section
variable {a : Arg} {rl : FPath}

/-- The disk is one that the models of Swap.lean and Place.lean reach. -/
def Reached (rl : FPath) (new : List UInt8) (seen : Option Fid) (force : Prop) (w : World) : Prop :=
  ∃ q, (w.quiet = true → q = true) ∧ ((∃ p, Runs rl new seen force p { w with quiet := q }) ∨ ∃ p, Place.Runs rl new seen force p { w with quiet := q })

theorem runSwap {p : PcS} (hB : Begins rl w) (h : Did rl w l w2) (P : Path (Go rl new seen force) .start l p) : ∃ q, (w2.quiet = true → q = true) ∧ Runs rl new seen force p { w2 with quiet := q } :=
  run (R := Runs rl new seen force) (fun r g d => .go r g d) (fun r d => .other r d) (fun _ g => by cases g) h (q := w.quiet) id (.start hB) P

theorem runPlace {p : Place.Pc FPath Fid} {q : Bool} (hq : w.quiet = true → q = true) (r : Runs rl new seen force .place { w with quiet := q }) (h : Did rl w l w2) (P : Path (Place.Go rl new seen force) .start l p) :
    ∃ q, (w2.quiet = true → q = true) ∧ Place.Runs rl new seen force p { w2 with quiet := q } :=
  run (R := Place.Runs rl new seen force) (fun r g d => .go r g d) (fun r d => .other r d) (fun r g => by have := Open.of r; cases g <;> exact this) h hq (.start r) P

theorem moment {v : val} {m : mem} (hB : Begins rl w) (E : End a rl .start l v m) (hl : l1 <+: l) (h : Did rl w l1 w1) : Reached rl a.new a.seen (a.force = true) w1 := by
  obtain ⟨l2, rfl⟩ := hl
  rcases E with ⟨p, P, -⟩ | ⟨k1, k2, p, e, P1, P2, -⟩
  · obtain ⟨r, P, -⟩ := Path.split P l1 l2 rfl
    obtain ⟨q, hq, R⟩ := runSwap hB h P
    exact ⟨q, hq, .inl ⟨_, R⟩⟩
  · rcases List.append_eq_append_iff.1 e with ⟨s, rfl, rfl⟩ | ⟨s, rfl, rfl⟩
    · obtain ⟨r, P, -⟩ := Path.split P1 l1 s rfl
      obtain ⟨q, hq, R⟩ := runSwap hB h P
      exact ⟨q, hq, .inl ⟨_, R⟩⟩
    · obtain ⟨w0, h1, h2⟩ := h.split k1 s rfl
      obtain ⟨q, hq, R⟩ := runSwap hB h1 P1
      obtain ⟨r, P, -⟩ := Path.split P2 s l2 rfl
      obtain ⟨q, hq, R⟩ := runPlace hq R h2 P
      exact ⟨q, hq, .inr ⟨_, R⟩⟩

/-- What a kill or a power cut finds: the name holds the new text or one that was there whole (after a power cut: but for bytes that another program had not
got to the disk), or a copy beside it holds such a text, or another program came after the save had last looked, or did this one. -/
def Safe (rl : FPath) (new : List UInt8) (w : World) : Prop :=
  (∀ o, (w.killed rl o → o = some new ∨ o ∈ w.vers) ∧ (w.dark rl o → o = some new ∨ o ∈ w.vers ∨ ∃ i, w.may rl (some i) ∧ (w.ino i).cold = false)) ∨
  (∃ (k : Place.Bak FPath) (D : List UInt8), some D ∈ w.vers ∧ w.killed k.b (some D) ∧ ∀ o, w.dark k.b o → o = some D) ∨
  w.quiet = false

/-- A file of our own loses its name: nothing is destroyed. -/
theorem spare_del {w : World} {n : FPath} {i : Nat} (h : Spared seen force w) (hn : w.name n = some i) (hj : ∃ j, w.name n = some j ∧ j ∈ w.ours) : Spared seen force ((w.lose (some i)).point n none) := by
  obtain ⟨j, hj⟩ := hj
  obtain rfl : i = j := Option.some.inj (hn.symm.trans hj.1)
  intro g hg
  refine h g ?_
  simpa [W.point, W.lose, Option.filter, hj.2] using hg

/-- In place too nothing is destroyed: only the copy is removed. -/
theorem Place.spared {p : Place.Pc FPath Fid} (h : Place.Runs rl new seen force p w) : Spared seen force w := by
  induction h with
  | start h => exact h.inv.base.spared
  | other _ d ih => cases d <;> exact ih
  | @go p p' a w w' h g d ih =>
    have I := h.inv
    cases a with
    | del n =>
      cases d with | del hn =>
      refine spare_del ih hn ?_
      cases g with
      | scrap => obtain ⟨-, j, z, h⟩ := I; exact ⟨j, h.at_, h.ours⟩
      | clean => obtain ⟨⟨_, _, h⟩, -⟩ := I; obtain ⟨-, ⟨z, h, -⟩, -⟩ := h.copy _ rfl; exact ⟨_, h.at_, h.ours⟩
      | same => obtain ⟨_, h, -⟩ := I; obtain ⟨-, ⟨z, h, -⟩, -⟩ := h.copy _ rfl; exact ⟨_, h.at_, h.ours⟩
    | ren | swap | move => cases g
    | _ => cases d <;> exact ih

/-- What a plain save destroyed was what the editor had loaded, unless the file system cannot exchange two names. -/
theorem Reached.spared (h : Reached rl new seen force w) (hf : ¬ force) (hb : w.blind = false) : ∀ g ∈ w.gone, seen = some g.id := by
  obtain ⟨q, -, ⟨p, R⟩ | ⟨p, R⟩⟩ := h
  · exact fun g hg => (R.inv.base.spared g hg).elim (absurd · hf) fun h => h.elim (fun h => by rw [show w.blind = true from h] at hb; cases hb) id
  · exact fun g hg => (Place.spared R g hg).elim (absurd · hf) fun h => h.elim (fun h => by rw [show w.blind = true from h] at hb; cases hb) id

theorem Reached.safe (h : Reached rl new seen force w) (hf : ¬ force) : Safe rl new w := by
  obtain ⟨q, hq, ⟨p, R⟩ | ⟨p, R⟩⟩ := h
  · exact .inl fun o => whole R o
  · cases hp : p.hurt with
    | some bk =>
      rcases Place.backed R hp with h | ⟨k, D, -, h⟩
      · exact absurd h.1 hf
      · exact .inr (.inl ⟨k, D, h⟩)
    | none =>
      cases hw : w.quiet with
      | false => exact .inr (.inr hw)
      | true =>
        refine .inl fun o => ?_
        have := Place.unhurt R hp (hq hw) hf o
        exact ⟨this.1, fun h => (this.2 h).imp id (Or.imp id fun ⟨i, h1, h2, _⟩ => ⟨i, h1, h2⟩)⟩

/-- The call gives a name another file. -/
def moves : Act → Bool
  | .swap .. | .move .. | .ren .. => true
  | _ => false

theorem Path.still {P : Type} {G : P → Act → P → Prop} {E : P → Prop} (hg : ∀ {p a q}, G p a q → E q → E p ∧ moves a = false) {p q : P} {l : List Act} (h : Path G p l q) (hq : E q) : E p ∧ ∀ x ∈ l, moves x = false := by
  induction h with
  | nil => exact ⟨hq, nofun⟩
  | step g _ ih => obtain ⟨e, h⟩ := ih hq; obtain ⟨e, h1⟩ := hg g e; exact ⟨e, fun x hx => by cases hx with | head => exact h1 | tail _ hx => exact h x hx⟩
  | check g _ ih => obtain ⟨e, h⟩ := ih hq; exact ⟨(hg g e).1, fun x hx => by cases hx with | head => rfl | tail _ hx => exact h x hx⟩
  | skip _ ih => obtain ⟨e, h⟩ := ih hq; exact ⟨e, fun x hx => by cases hx with | head => rfl | tail _ hx => exact h x hx⟩

/-- Where a save may still go on in place. -/
def Early : PcS → Prop
  | .start | .temp _ | .fill .. | .drop none _ | .place => True
  | _ => False

/-- A save in place gives no name another file. -/
theorem still {k1 k2 : List Act} {p : Place.Pc FPath Fid} (h1 : Path (Go rl new seen force) .start k1 .place) (h2 : Path (Place.Go rl new seen force) .start k2 p) : ∀ x ∈ k1 ++ k2, moves x = false := by
  have a := (Path.still (E := Early) (fun g h => by cases g <;> first | exact ⟨trivial, rfl⟩ | exact h.elim) h1 trivial).2
  have b := (Path.still (E := fun _ => True) (fun g _ => by cases g <;> exact ⟨trivial, rfl⟩) h2 trivial).2
  exact fun x hx => (List.mem_append.1 hx).elim (a x) (b x)

/-- What the editor may believe of an answer, if nobody came since the save last looked.  0, 2: the new text is there, and stays through a power cut; a save in place
gave no name another file, so there what another program's own rename has left unsynced may still come back.  4: it is there, but its directory did not sync. -/
def Tells (rl : FPath) (new : List UInt8) (acts : List Act) (v : val) (w : World) : Prop :=
  ((v = .Vint (ir 0) ∨ v = .Vint (ir 2) ∨ v = .Vint (ir 4)) → w.quiet = true → w.killed rl (some new)) ∧
  ((v = .Vint (ir 0) ∨ v = .Vint (ir 2)) → w.quiet = true → (∀ o, w.dark rl o → o = some new) ∨ w.was rl ≠ [] ∧ ∀ x ∈ acts, moves x = false) ∧
  (v = .Vint (ir 1) → ∀ o, w.killed rl o → o ∈ w.vers)

theorem ir_ne {a b : Int} (h : ir a ≠ ir b) : val.Vint (ir a) ≠ .Vint (ir b) := fun e => h (val.Vint.inj e)

/-- The answer is true. -/
theorem answer {v : val} {m : mem} (hB : Begins rl w) (E : End a rl .start l v m) (h : Did rl w l w1) : Tells rl a.new l v w1 := by
  have n : ∀ {a b : Int}, ir a ≠ ir b → val.Vint (ir a) = .Vint (ir b) → False := fun h e => ir_ne h e
  rcases E with ⟨p, P, F⟩ | ⟨k1, k2, p, rfl, P1, P2, F⟩
  · obtain ⟨q, hq, R⟩ := runSwap hB h P
    rcases F with ⟨r, t, i, x, s, rfl, -, -, -, hr⟩ | ⟨-, ⟨rfl, rfl⟩ | ⟨rfl, rfl⟩⟩
    · refine ⟨fun _ hw => ((written R).1 (hq hw)).1, fun hv hw => ?_, fun h1 => ?_⟩
      · rcases hr with ⟨-, h⟩ | ⟨rfl, -⟩
        · subst h; exact (hv.elim (n (by decide)) (n (by decide))).elim
        · exact .inl (((written R).1 (hq hw)).2.2 rfl)
      · rcases hr with ⟨-, h⟩ | ⟨-, ⟨-, h⟩ | ⟨-, h⟩⟩ <;> subst h <;> exact (n (by decide) h1).elim
    · refine ⟨fun h => ?_, fun h => ?_, fun _ o h => by have u := unwritten (o' := o) R; exact u h⟩
      · rcases h with h | h | h <;> exact (n (by decide) h).elim
      · rcases h with h | h <;> exact (n (by decide) h).elim
    · refine ⟨fun h => ?_, fun h => ?_, fun h => (n (by decide) h).elim⟩
      · rcases h with h | h | h <;> exact (n (by decide) h).elim
      · rcases h with h | h <;> exact (n (by decide) h).elim
  · obtain ⟨w0, h1, h2⟩ := h.split k1 k2 rfl
    obtain ⟨q, hq, R⟩ := runSwap hB h1 P1
    obtain ⟨q, hq, R⟩ := runPlace hq R h2 P2
    rcases F with ⟨i, x, rfl, rfl, -, -⟩ | ⟨-, ⟨rfl, rfl⟩ | ⟨rfl, -⟩⟩
    · have key : w1.quiet = true → w1.name rl = some i ∧ w1.ino i = ⟨a.new, x, true⟩ := fun hw => by have h := Place.written R (hq hw); exact h
      refine ⟨fun _ hw => ?_, fun _ hw => ?_, fun h => (n (by decide) h).elim⟩
      · obtain ⟨a1, a2⟩ := key hw; rw [W.killed, a1]; simp [a2]
      · obtain ⟨a1, a2⟩ := key hw
        by_cases hz : w1.was rl = []
        · refine .inl fun o => ?_
          rintro ⟨e, he, hd⟩
          rcases he with rfl | he
          · rw [a1] at hd; obtain ⟨d, rfl, hd⟩ := hd; rw [hd (by rw [a2]), a2]
          · rw [hz] at he; cases he
        · exact .inr ⟨hz, still P1 P2⟩
    · refine ⟨fun h => ?_, fun h => ?_, fun _ o ho => ?_⟩
      · rcases h with h | h | h <;> exact (n (by decide) h).elim
      · rcases h with h | h <;> exact (n (by decide) h).elim
      subst ho
      have B : Base rl a.new a.seen (a.force = true) False { w1 with quiet := q } := R.inv
      exact (B.holds _ (.inl rfl)).elim id fun h => h.1.elim
    · refine ⟨fun h => ?_, fun h => ?_, fun h => (n (by decide) h).elim⟩
      · rcases h with h | h | h <;> exact (n (by decide) h).elim
      · rcases h with h | h <;> exact (n (by decide) h).elim
end

/-- `file_save`, by the C itself: up to any call of its run (`l1`), whatever other programs do in between, the disk is safe to be killed or cut from power;
and the answer is true. -/
theorem save_safe {xi : ExternalCalls} {ge : genv} (O : Fs xi ge) (T : FText xi ge) (a : Arg) {args m t v m'} (h : (saveSpec O T a).post args m t v m') :
    O.acts t = [] ∧ v = .Vint (ir 3) ∨ ∃ rl, ∀ w, Begins rl w → (∀ l1 w1, l1 <+: O.acts t → Did rl w l1 w1 → a.force = false → Safe rl a.new w1 ∧ (w1.blind = false → ∀ g ∈ w1.gone, a.seen = some g.id)) ∧
      ∀ w1, Did rl w (O.acts t) w1 → Tells rl a.new (O.acts t) v w1 := by
  rcases h with ⟨rl, -, -, -, E⟩ | ⟨-, -, -, h1, h2, -⟩
  · exact .inr ⟨rl, fun w hB => ⟨fun l1 w1 hl h hf => have R := moment hB E hl h; ⟨R.safe (by rw [hf]; simp), R.spared (by rw [hf]; simp)⟩, fun w1 h => answer hB E h⟩⟩
  · exact .inl ⟨h1, h2⟩

#print axioms save_safe

end Homeros.Reader.Sv
