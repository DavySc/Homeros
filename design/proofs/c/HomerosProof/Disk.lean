/-! # A file system with other programs in it, for src/file/file.c

What a system call does to the files, and what may be left of them when the power goes.  A name's entry
is durable once its directory is synced: until then the disk may hold any entry the name had since
(`was`).  A file's bytes are durable once it is synced (`cold`): until then the disk may hold anything. -/

namespace Homeros.Disk

set_option linter.unusedSectionVars false

abbrev Bytes := List UInt8

/-- `id` stands for what stat tells: device, inode, size and time. -/
structure Ino (Id : Type) where
  data : Bytes
  id : Id
  cold : Bool

/-- The size is part of the identity. -/
class Sized (Id : Type) where
  size : Id → Nat

/-- `made`: inodes from here on are free.  `used`: every identity a file has had.  The last five are for the proof: `vers`,
what other programs had at `path`; `gone`, what our calls destroyed, but for the files we made, `ours`; `quiet`, nobody else came since our last look at
`path` or change to it; `blind`, a rename went over a file that was not looked at. -/
structure W (N Id : Type) where
  ino : Nat → Ino Id
  made : Nat
  name : N → Option Nat
  was : N → List (Option Nat)
  used : List Id
  vers : List (Option Bytes)
  gone : List (Ino Id)
  ours : List Nat
  quiet : Bool
  blind : Bool

section
variable {N Id : Type} [DecidableEq N] [Sized Id]

def upd {α β : Type} [DecidableEq α] (f : α → β) (a : α) (b : β) : α → β := fun x => if x = a then b else f x

@[simp] theorem upd_same {α β : Type} [DecidableEq α] (f : α → β) (a : α) (b : β) : upd f a b a = b := by simp [upd]
theorem upd_ne {α β : Type} [DecidableEq α] (f : α → β) {a x : α} (b : β) (h : x ≠ a) : upd f a b x = f x := by simp [upd, h]

/-- The file changes, and its identity with it. -/
def W.set (w : W N Id) (i : Nat) (x : Ino Id) : W N Id := { w with ino := upd w.ino i x, used := x.id :: w.used }
/-- The name's entry changes. -/
def W.point (w : W N Id) (n : N) (o : Option Nat) : W N Id := { w with name := upd w.name n o, was := upd w.was n (w.name n :: w.was n) }
/-- Files that lose their name. -/
def W.lose (w : W N Id) (o : Option Nat) : W N Id := { w with gone := ((o.filter fun i => decide (i ∉ w.ours)).map w.ino).toList ++ w.gone }

/-- Cut, or filled with zeros, to `k` bytes. -/
def fit (d : Bytes) (k : Nat) : Bytes := d.take k ++ List.replicate (k - d.length) 0
/-- The bytes with `s` written over them from `off`. -/
def over (d : Bytes) (off : Nat) (s : Bytes) : Bytes := fit d off ++ s ++ d.drop (off + s.length)

theorem fit_take {d : Bytes} {k : Nat} (h : k ≤ d.length) : fit d k = d.take k := by simp [fit, Nat.sub_eq_zero_of_le h]
theorem fit_length (d : Bytes) (k : Nat) : (fit d k).length = k := by simp [fit]; omega

/-- A piece of `n` written where `d` is `n` so far. -/
theorem over_piece {d n s : Bytes} {k : Nat} (hd : k ≤ d.length) (he : d.take k = n.take k) (hs : s <+: n.drop k) (hk : k ≤ n.length) :
    k + s.length ≤ (over d k s).length ∧ (over d k s).take (k + s.length) = n.take (k + s.length) := by
  have hl : (n.take k).length = k := List.length_take_of_le hk
  have e : over d k s = (n.take k ++ s) ++ d.drop (k + s.length) := by rw [over, fit_take hd, he]
  have hl2 : (n.take k ++ s).length = k + s.length := by rw [List.length_append, hl]
  refine ⟨by rw [e, List.length_append, hl2]; omega, ?_⟩
  obtain ⟨r, hr⟩ := hs
  have h1 : n = (n.take k ++ s) ++ r := by rw [List.append_assoc, hr, List.take_append_drop]
  rw [e, List.take_left' hl2]
  conv => rhs; rw [h1, List.take_left' hl2]

/-- A system call and its answer; `none` and `false`: it failed. -/
inductive Act (N Id : Type)
  | look (n : N) (r : Option (Option Id))   -- stat, lstat; `some none`: no such file
  | fstat (i : Nat) (r : Option Id)
  | check (i : Nat) (r : Option Id)         -- fstat too, where the save decides to go on
  | make (n : N) (r : Option Nat)           -- mkstemp, or open with O_CREAT and O_EXCL
  | openf (n : N) (r : Option Nat)
  | rd (i off : Nat) (s : Bytes)
  | wr (i off : Nat) (s : Bytes)
  | cut (i k : Nat)
  | sync (i : Nat)
  | swap (a b : N)                          -- renameat2, RENAME_EXCHANGE
  | move (a b : N)                          -- renameat2, RENAME_NOREPLACE
  | ren (a b : N)
  | del (n : N)
  | syncdir (n : N)                         -- the directory that holds n
  | fail                                    -- a call that failed and changed nothing

/-- What a call that is answered so does. -/
inductive Does (path : N) (w : W N Id) : Act N Id → W N Id → Prop
  | absent {n} : w.name n = none → Does path w (.look n (some none)) { w with quiet := w.quiet || decide (n = path) }
  | look {n i} : w.name n = some i → Does path w (.look n (some (some (w.ino i).id))) { w with quiet := w.quiet || decide (n = path) }
  | nolook {n} : Does path w (.look n none) w
  | fstat {i} : Does path w (.fstat i (some (w.ino i).id)) w
  | nofstat {i} : Does path w (.fstat i none) w
  | check {i} : Does path w (.check i (some (w.ino i).id)) { w with quiet := decide (w.name path = some i) }
  | nocheck {i} : Does path w (.check i none) w
  | make {n x} : w.name n = none → x ∉ w.used → Sized.size x = 0 → Does path w (.make n (some w.made)) (({ w with made := w.made + 1, ours := w.made :: w.ours }.set w.made ⟨[], x, false⟩).point n (some w.made))
  | nomake {n} : Does path w (.make n none) w
  | openf {n i} : w.name n = some i → Does path w (.openf n (some i)) { w with quiet := w.quiet || decide (n = path) }
  | noopen {n} : Does path w (.openf n none) w
  | rd {i off k} : 0 < k → Does path w (.rd i off (((w.ino i).data.drop off).take k)) w
  | wr {i off s x} : x ∉ w.used → Sized.size x = (over (w.ino i).data off s).length → Does path w (.wr i off s) (w.set i ⟨over (w.ino i).data off s, x, false⟩)
  | cut {i k x} : x ∉ w.used → Sized.size x = k → Does path w (.cut i k) (w.set i ⟨fit (w.ino i).data k, x, false⟩)
  | sync {i} : Does path w (.sync i) { w with ino := upd w.ino i { w.ino i with cold := true } }
  | swap {a b i j} : a ≠ b → w.name a = some i → w.name b = some j → Does path w (.swap a b) { (w.point a (some j)).point b (some i) with quiet := true }
  | move {a b i} : a ≠ b → w.name a = some i → w.name b = none → Does path w (.move a b) { (w.point a none).point b (some i) with quiet := true }
  | ren {a b i} : a ≠ b → w.name a = some i → Does path w (.ren a b) { ((w.lose (w.name b)).point a none).point b (some i) with quiet := true, blind := w.blind || (w.name b).isSome }
  | del {n i} : w.name n = some i → Does path w (.del n) ((w.lose (some i)).point n none)
  | syncdir {n} (s : N → Bool) : s n = true → Does path w (.syncdir n) { w with was := fun m => if s m then [] else w.was m }
  | fail : Does path w .fail w

/-- What another program does: it writes the file at `path`, puts a new one there, or removes it. -/
inductive Other (path : N) (w : W N Id) : W N Id → Prop
  | write {i s x c} : w.name path = some i → x ∉ w.used → Sized.size x = s.length → Other path w { w.set i ⟨s, x, c⟩ with vers := some s :: w.vers, quiet := false }
  | put {s x c} : x ∉ w.used → Sized.size x = s.length → Other path w { ({ w with made := w.made + 1 }.set w.made ⟨s, x, c⟩).point path (some w.made) with vers := some s :: w.vers, quiet := false }
  | remove : Other path w { w.point path none with vers := none :: w.vers, quiet := false }

/-- The name's entry, now or after a power cut. -/
def W.may (w : W N Id) (n : N) (e : Option Nat) : Prop := e = w.name n ∨ e ∈ w.was n

/-- What `path` holds after a kill now. -/
def W.killed (w : W N Id) (n : N) (o : Option Bytes) : Prop := o = (w.name n).map fun i => (w.ino i).data
/-- What `path` may hold after a power cut now. -/
def W.dark (w : W N Id) (n : N) (o : Option Bytes) : Prop :=
  ∃ e, w.may n e ∧ match e with | none => o = none | some i => ∃ d, o = some d ∧ ((w.ino i).cold = true → d = (w.ino i).data)

/-- What always holds of the disk. -/
structure W.Sane (w : W N Id) : Prop where
  named : ∀ n i, w.may n (some i) → i < w.made
  ids : ∀ i, i < w.made → (w.ino i).id ∈ w.used
  size : ∀ i, i < w.made → Sized.size (w.ino i).id = (w.ino i).data.length


section
variable {w : W N Id} {i j k : Nat} {n m : N} {x : Ino Id} {o : Option Nat}

theorem may_point {e : Option Nat} : (w.point m o).may n e ↔ (if n = m then e = o ∨ w.may n e else w.may n e) := by
  unfold W.may W.point
  by_cases h : n = m
  · subst h; simp only [upd_same, ite_true, List.mem_cons]
  · simp [upd_ne _ _ h, h]

theorem W.Sane.point (h : w.Sane) (ho : ∀ i, o = some i → i < w.made) : (w.point m o).Sane := by
  refine ⟨fun n i hm => ?_, h.ids, h.size⟩
  rw [may_point] at hm
  split at hm
  · exact hm.elim (fun e => ho i e.symm) (h.named n i)
  · exact h.named n i hm

theorem W.Sane.set (h : w.Sane) (hx : Sized.size x.id = x.data.length) : (w.set j x).Sane := by
  refine ⟨h.named, fun i hi => ?_, fun i hi => ?_⟩
  · show (upd w.ino j x i).id ∈ x.id :: w.used
    by_cases e : i = j
    · subst e; simp
    · rw [upd_ne _ _ e]; exact .tail _ (h.ids i hi)
  · show Sized.size (upd w.ino j x i).id = (upd w.ino j x i).data.length
    by_cases e : i = j
    · subst e; simpa using hx
    · rw [upd_ne _ _ e]; exact h.size i hi

theorem W.Sane.new {l : List Nat} (h : w.Sane) (hx : Sized.size x.id = x.data.length) : ({ w with made := w.made + 1, ours := l }.set w.made x).Sane := by
  refine ⟨fun n i hm => Nat.lt_succ_of_lt (h.named n i hm), fun i hi => ?_, fun i hi => ?_⟩ <;> have hi : i < w.made + 1 := hi
  · show (upd w.ino w.made x i).id ∈ x.id :: w.used
    by_cases e : i = w.made
    · subst e; simp
    · rw [upd_ne _ _ e]; exact .tail _ (h.ids i (by omega))
  · show Sized.size (upd w.ino w.made x i).id = (upd w.ino w.made x i).data.length
    by_cases e : i = w.made
    · subst e; simpa using hx
    · rw [upd_ne _ _ e]; exact h.size i (by omega)

/-- Only the proof's own fields differ. -/
theorem W.Sane.ghost {w' : W N Id} (h : w.Sane) (h1 : w'.ino = w.ino) (h2 : w'.made = w.made) (h3 : w'.name = w.name) (h4 : w'.was = w.was) (h5 : w'.used = w.used) : w'.Sane := by
  cases w; cases w'; cases h1; cases h2; cases h3; cases h4; cases h5; exact ⟨h.named, h.ids, h.size⟩
end

variable {path : N} {w w' : W N Id}

theorem Does.sane {a : Act N Id} (h : w.Sane) (d : Does path w a w') : w'.Sane := by
  have hn {n : N} {i} (e : w.name n = some i) : i < w.made := h.named n i (.inl e.symm)
  have nn (j : Nat) : ∀ i, (none : Option Nat) = some i → i < j := fun _ e => by cases e
  cases d
  case make hz => exact (h.new hz).point fun i e => by cases e; exact Nat.lt_succ_self _
  case wr hz => exact h.set hz
  case cut hz => exact h.set (hz.trans (fit_length _ _).symm)
  case sync i =>
    have hu (j : Nat) : (upd w.ino i { w.ino i with cold := true } j).id = (w.ino j).id ∧ (upd w.ino i { w.ino i with cold := true } j).data = (w.ino j).data := by
      by_cases e : j = i
      · subst e; rw [upd_same]; exact ⟨rfl, rfl⟩
      · rw [upd_ne _ _ e]; exact ⟨rfl, rfl⟩
    refine ⟨h.named, fun j hj => ?_, fun j hj => ?_⟩
    · show (upd w.ino i _ j).id ∈ _
      rw [(hu j).1]; exact h.ids j hj
    · show Sized.size (upd w.ino i _ j).id = (upd w.ino i _ j).data.length
      rw [(hu j).1, (hu j).2]; exact h.size j hj
  case swap ha hb => exact ((h.point fun i e => by cases e; exact hn hb).point fun i e => by cases e; exact hn ha).ghost rfl rfl rfl rfl rfl
  case move ha _ => exact ((h.point (nn _)).point fun i e => by cases e; exact hn ha).ghost rfl rfl rfl rfl rfl
  case ren ha => exact (((h.ghost (w' := w.lose _) rfl rfl rfl rfl rfl).point (nn _)).point fun i e => by cases e; exact hn ha).ghost rfl rfl rfl rfl rfl
  case del => exact (h.ghost (w' := w.lose _) rfl rfl rfl rfl rfl).point (nn _)
  case syncdir s _ => exact ⟨fun n i hm => h.named n i (hm.imp id fun e => by dsimp only at e; split at e <;> first | exact e | cases e), h.ids, h.size⟩
  all_goals first | exact h | exact h.ghost rfl rfl rfl rfl rfl

theorem Other.sane (h : w.Sane) (d : Other path w w') : w'.Sane := by
  cases d
  case write hz => exact (h.set hz).ghost rfl rfl rfl rfl rfl
  case put hz => exact ((h.new hz).point fun i e => by cases e; exact Nat.lt_succ_self _).ghost rfl rfl rfl rfl rfl
  case remove => exact (h.point fun _ e => by cases e).ghost rfl rfl rfl rfl rfl
end
end Homeros.Disk
