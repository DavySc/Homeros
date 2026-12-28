import HomerosProof.Load
import HomerosProof.Join

/-! # What `file_load` read, on a disk that other programs write to

`load_fresh`: while the file keeps the identity that `file_load` gives, the text it gave is that file, whole; so a file that
changed under the read has another identity, which the next look at it sees (Reload.lean's steps `read`, `readLate`, `gone`, `cannot`). -/

namespace Homeros.Reader.Sv

open Homeros.Disk
open CompCert4Lean CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.Memory CompCert4Lean.Common.ExternalCalls CompCert4Lean.Cfrontend.Clight
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {p : FPath} {w w1 w2 w3 : World} {l : List Act} {i : Nat}

/-- No two files have one identity: it has their number. -/
def Uniq (w : World) : Prop := ∀ i j, i < w.made → j < w.made → (w.ino i).id = (w.ino j).id → i = j

/-- What stays true of the disk. -/
structure Fine (w : World) : Prop where
  sane : w.Sane
  uniq : Uniq w

theorem Fine.set {k : Nat} {x : Ino Fid} {n : Nat} (h : Fine w) (hx : x.id ∉ w.used) (hn : n = w.made ∨ n = w.made + 1 ∧ k = w.made) :
    ∀ i j, i < n → j < n → (upd w.ino k x i).id = (upd w.ino k x j).id → i = j := by
  have old : ∀ j, j < n → j ≠ k → j < w.made := fun j hj hk => by omega
  intro i j hi hj he
  by_cases ei : i = k <;> by_cases ej : j = k
  · rw [ei, ej]
  · subst ei; rw [upd_same, upd_ne _ _ ej] at he; exact absurd (he ▸ h.sane.ids j (old j hj ej)) hx
  · subst ej; rw [upd_same, upd_ne _ _ ei] at he; exact absurd (he ▸ h.sane.ids i (old i hi ei)) hx
  · rw [upd_ne _ _ ei, upd_ne _ _ ej] at he; exact h.uniq i j (old i hi ei) (old j hj ej) he

theorem Fine.does {a : Act} (h : Fine w) (d : Does p w a w1) : Fine w1 ∧ w.made ≤ w1.made := by
  refine ⟨⟨d.sane h.sane, ?_⟩, ?_⟩
  · cases d with
    | make _ hx _ => exact h.set hx (.inr ⟨rfl, rfl⟩)
    | wr hx _ => exact h.set hx (.inl rfl)
    | cut hx _ => exact h.set hx (.inl rfl)
    | @sync i =>
      have e : ∀ j, (upd w.ino i { w.ino i with cold := true } j).id = (w.ino j).id := fun j => by
        by_cases e : j = i
        · subst e; rw [upd_same]
        · rw [upd_ne _ _ e]
      intro j k hj hk he; exact h.uniq j k hj hk (by rw [← e j, ← e k]; exact he)
    | _ => exact h.uniq
  · cases d with
    | make => exact Nat.le_succ _
    | _ => exact Nat.le_refl _

theorem Fine.other (h : Fine w) (d : Other p w w1) : Fine w1 ∧ w.made ≤ w1.made := by
  refine ⟨⟨d.sane h.sane, ?_⟩, ?_⟩
  · cases d with
    | write _ hx _ => exact h.set hx (.inl rfl)
    | put hx _ => exact h.set hx (.inr ⟨rfl, rfl⟩)
    | remove => exact h.uniq
  · cases d with
    | put => exact Nat.le_succ _
    | _ => exact Nat.le_refl _

theorem Fine.did (h : Fine w) (d : Did p w l w1) : Fine w1 ∧ w.made ≤ w1.made := by
  induction d with
  | nil => exact ⟨h, Nat.le_refl _⟩
  | other d _ ih => have := h.other d; exact ⟨(ih this.1).1, Nat.le_trans this.2 (ih this.1).2⟩
  | act d _ ih => have := h.does d; exact ⟨(ih this.1).1, Nat.le_trans this.2 (ih this.1).2⟩

theorem Aged.refl (w : World) : Aged w w := ⟨fun _ h => h, fun _ _ => ⟨rfl, rfl⟩⟩

/-- A file made since has no identity of before. -/
def Newer (w w1 : World) : Prop := ∀ j, w.made ≤ j → j < w1.made → (w1.ino j).id ∉ w.used

theorem Newer.set {k n : Nat} {x : Ino Fid} (h : Newer w w1) (g : Aged w w1) (hx : x.id ∉ w1.used) (hn : n = w1.made ∨ n = w1.made + 1 ∧ k = w1.made) : ∀ j, w.made ≤ j → j < n → (upd w1.ino k x j).id ∉ w.used := by
  intro j h1 h2 hj
  by_cases e : j = k
  · subst e; rw [upd_same] at hj; exact hx (g.used _ hj)
  · rw [upd_ne _ _ e] at hj; exact h j h1 (by omega) hj

theorem Did.newer (d : Did p w1 l w2) : Newer w w1 → Aged w w1 → Newer w w2 := by
  induction d with
  | nil => exact fun h _ => h
  | other d _ ih =>
    refine fun h g => ih ?_ (g.other d)
    cases d with
    | write _ hx _ => exact h.set g hx (.inl rfl)
    | put hx _ => exact h.set g hx (.inr ⟨rfl, rfl⟩)
    | remove => exact h
  | @act wa _ _ _ _ d _ ih =>
    refine fun h g => ih ?_ (g.does d)
    cases d with
    | make _ hx _ => exact h.set g hx (.inr ⟨rfl, rfl⟩)
    | wr hx _ => exact h.set g hx (.inl rfl)
    | cut hx _ => exact h.set g hx (.inl rfl)
    | @sync i =>
      intro j h1 h2
      show (upd wa.ino i { wa.ino i with cold := true } j).id ∉ _
      by_cases e : j = i
      · subst e; rw [upd_same]; exact h j h1 h2
      · rw [upd_ne _ _ e]; exact h j h1 h2
    | _ => exact h

/-- One call, among what other programs do. -/
theorem Did.one {a : Act} (h : Did p w [a] w1) : ∃ w2 w3, Did p w [] w2 ∧ Does p w2 a w3 ∧ Did p w3 [] w1 := by
  generalize hl : [a] = l at h
  induction h with
  | nil => cases hl
  | other d _ ih => obtain ⟨w2, w3, h1, h2, h3⟩ := ih hl; exact ⟨w2, w3, .other d h1, h2, h3⟩
  | act d h _ => cases hl; exact ⟨_, _, .nil, d, h⟩

/-- What a read gave is still in the file, if that has an identity it had before the read. -/
theorem Did.rd {o : Nat} {r : List UInt8} (h : Did p w [.rd i o r] w1) (hi : (w1.ino i).id ∈ w.used) : ∃ k, 0 < k ∧ r = ((w1.ino i).data.drop o).take k := by
  obtain ⟨w2, w3, h1, d, h3⟩ := h.one
  have u : (w1.ino i).id ∈ w2.used := (h1.aged (Aged.refl w)).used _ hi
  cases d with
  | rd hk => exact ⟨_, hk, by rw [((h3.aged (Aged.refl _)).same i u).2]⟩

theorem Rds.front {s : List UInt8} (h : Rds i s l) : ∀ {w1}, Did p w l w1 → (w1.ino i).id ∈ w.used → s <+: (w1.ino i).data := by
  induction h with
  | nil => intro _ _ _; exact List.nil_prefix
  | @snoc s l r _ _ ih =>
    intro w1 d hi
    obtain ⟨w2, h1, h2⟩ := d.split l [_] rfl
    have g := h1.aged (Aged.refl w)
    have hs := (h2.aged (Aged.refl _)).same i (g.used _ hi)
    obtain ⟨q, hq⟩ := ih h1 (hs.1 ▸ hi)
    obtain ⟨k, -, hr⟩ := h2.rd (g.used _ hi)
    rw [hs.2, ← hq, List.drop_left] at *
    exact (List.prefix_append_right_inj _).2 (hr ▸ List.take_prefix _ _)

/-- All reads up to the end: the whole file. -/
theorem Rds.whole {s : List UInt8} (h : Rds i s l) (d : Did p w (l ++ [.rd i s.length []]) w1) (hi : (w1.ino i).id ∈ w.used) : s = (w1.ino i).data := by
  obtain ⟨w2, h1, h2⟩ := d.split l [_] rfl
  have g := h1.aged (Aged.refl w)
  have hs := (h2.aged (Aged.refl _)).same i (g.used _ hi)
  obtain ⟨q, hq⟩ := h.front h1 (hs.1 ▸ hi)
  obtain ⟨k, hk, hr⟩ := h2.rd (g.used _ hi)
  rw [hs.2, ← hq, List.drop_left] at hr
  rw [hs.2, ← hq]
  cases q with
  | nil => rw [List.append_nil]
  | cons a q => cases k with
    | zero => omega
    | succ k => cases hr

/-- What was read of the file, as long as that has the identity it was asked for before the first byte. -/
theorem read_fresh {x : Fid} {s : List UInt8} (F : Fine w) (hr : Rds i s l) (d : Did p w ([.openf p (some i), .fstat i (some x)] ++ l ++ [.rd i s.length []]) w1) :
    x ∈ w1.used ∧ ∀ y c, World.at w1 p = some (y, c) → y = x → c = s := by
  rw [List.append_assoc] at d
  obtain ⟨w2, d1, d2⟩ := d.split [_] ([_] ++ (l ++ [_])) rfl
  obtain ⟨w3, d2, d3⟩ := d2.split [_] (l ++ [_]) rfl
  obtain ⟨u1, u2, e1, o, e2⟩ := d1.one
  obtain ⟨u3, u4, e3, f, e4⟩ := d2.one
  have F1 := F.did e1
  have him : i < u2.made := by cases o with | openf h => exact F1.1.sane.named p i (.inl h.symm)
  have F2 := F1.1.does o
  have F3 := F2.1.did e2
  have F4 := F3.1.did e3
  have hx3 : (u4.ino i).id = x ∧ x ∈ u4.used := by
    cases f with
    | fstat => exact ⟨rfl, F4.1.sane.ids i (Nat.lt_of_lt_of_le him (Nat.le_trans F3.2 F4.2))⟩
  have F5 := F4.1.does f
  have g4 := e4.aged (Aged.refl u4)
  have g := d3.aged g4
  have nw := d3.newer (e4.newer (w := u4) (fun j h1 h2 => absurd h2 (Nat.not_lt.2 h1)) (Aged.refl _)) g4
  refine ⟨g.used _ hx3.2, fun y c hc hy => ?_⟩
  subst hy
  obtain ⟨j, hj, e⟩ := Option.map_eq_some_iff.1 hc
  injection e with e e'; subst e'
  have hjm : j < u4.made := by
    by_cases h : j < u4.made
    · exact h
    · exact absurd (e ▸ hx3.2) (nw j (Nat.not_lt.1 h) (((F5.1.did e4).1.did d3).1.sane.named p j (.inl hj.symm)))
  have hij : j = i := F5.1.uniq j i hjm (Nat.lt_of_lt_of_le him (Nat.le_trans F3.2 (Nat.le_trans F4.2 F5.2))) (by rw [hx3.1, ← (g.same j (e ▸ hx3.2)).1, e])
  subst hij
  exact (hr.whole d3 (e ▸ g4.used _ hx3.2)).symm

variable {xi : ExternalCalls} {gf : genv} {O : Fs xi gf} {H : Heap O} {pb dp np xb : block} {m₀ m : mem} {t : trace} {v : val}

/-- What the caller has: the identity `x`, or that there is no file, and the text `s`. -/
structure Gave (dp np xb : block) (m : mem) (x : Option Fid) (s : List UInt8) : Prop where
  id : IdAt m xb x
  n : ld8 m np (.Vlong (lr s.length))
  data : (s = [] ∧ ld8 m dp nullP) ∨ ∃ b, ld8 m dp (.Vptr b (ofs 0)) ∧ Held m b 0 s

/-- **What `file_load` gives.**  It says that it failed (-1), or it gives an identity and a text such that, whatever the disk `w` held and whatever other programs
do to it while it reads: when it gives none, there was a moment without the file; and the buffer is then as Reload.lean's `start` has it (as long as the file has the
identity given, the text is all of its bytes), so that all that is proved of the steps from there holds. -/
theorem load_fresh (R : LRes O H pb p dp np xb m₀ t v m) : (bad v ∧ Gave dp np xb m none []) ∨
    good v ∧ ∃ x s, Gave dp np xb m x s ∧ ∀ w w1, Fine w → Did p w (O.acts t) w1 → (x = none → s = [] ∧ ∃ w2, Did p w [] w2 ∧ World.at w2 p = none) ∧ Reload.Run (Reload.start x s (World.at w1 p) w1.used) := by
  have kn : ∀ {w1}, Fine w1 → ∀ y c, World.at w1 p = some (y, c) → y ∈ w1.used := fun F1 y c h => by
    obtain ⟨j, hj, e⟩ := Option.map_eq_some_iff.1 h
    injection e with e _; exact e ▸ F1.sane.ids j (F1.sane.named p j (.inl hj.symm))
  obtain ⟨-, -, ⟨hv, ha, hi, hd, hn⟩ | ⟨hv, i, x, s, l, b, c, ha, hr, hi, hx, hd, hn, -, -, hH, -⟩ | ⟨hv, hi, hd, hn⟩⟩ := R
  · refine .inr ⟨hv, none, [], ⟨hi, hn, .inl ⟨rfl, hd⟩⟩, fun w w1 F d => ⟨fun _ => ⟨rfl, ?_⟩, .start (kn (F.did d).1) nofun nofun⟩⟩
    rw [ha] at d
    obtain ⟨w2, w3, h1, d, -⟩ := d.one
    refine ⟨w2, h1, ?_⟩
    cases d with
    | absent h => show Option.map _ _ = none; rw [h]; rfl
  · refine .inr ⟨hv, some x, s, ⟨hi, hn, .inr ⟨b, hd, hH⟩⟩, fun w w1 F d => ⟨nofun, ?_⟩⟩
    have F1 := (F.did d).1
    rw [ha] at d
    obtain ⟨hu, hc⟩ := read_fresh F hr d
    exact .start (kn F1) (fun y e => by cases e; exact hu) fun y c h e => by cases e; exact (hc _ _ h rfl).symm
  · exact .inl ⟨hv, hi, hn, .inl ⟨rfl, hd⟩⟩

#print axioms load_fresh
end Homeros.Reader.Sv
