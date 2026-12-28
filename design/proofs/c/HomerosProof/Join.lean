import HomerosProof.SaveT
import HomerosProof.JGoes

/-! # `:w`, whole: `file_save`, then `journal_saved`

`save_safe` says what the file is at every moment, `Goes` what the journal is.  Here: what opening the file then
gives (`offer`, core.c's `recover`), with the two on one disk. -/

namespace Homeros.Reader.Sv

open Homeros.Disk
open CompCert4Lean CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.Memory CompCert4Lean.Common.ExternalCalls CompCert4Lean.Cfrontend.Clight
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

/-- The file at a name: its identity and its bytes. -/
def World.at (w : World) (n : FPath) : Option (Fid × List UInt8) := (w.name n).map fun i => ((w.ino i).id, (w.ino i).data)

/-- An identity as the journal has it: 40 bytes. -/
def key (x : Option Fid) : List UInt8 := match x with
  | some x => Ident.four ⟨1, x.dev, x.ino, x.size, x.time⟩ ++ Homeros.le 8 x.time
  | none => Ident.four ⟨0, 0, 0, 0, 0⟩ ++ Homeros.le 8 0

theorem key_inj {x y : Option Fid} (hx : ∀ z, x = some z → FidOk z) (hy : ∀ z, y = some z → FidOk z) (h : key x = key y) : x = y := by
  have cut : ∀ {a b : Nat} {r s : List UInt8}, a < 2 ^ 64 → b < 2 ^ 64 → Homeros.le 8 a ++ r = Homeros.le 8 b ++ s → a = b ∧ r = s := fun {a b r s} ha hb e => by
    rw [← le_eq, ← le_eq] at e
    have hl : ∀ n, (Journal.le 8 n).length = 8 := fun n => rfl
    obtain ⟨e1, e2⟩ := List.append_inj e ((hl a).trans (hl b).symm)
    exact ⟨by rw [← Journal.num8 ha, ← Journal.num8 hb, e1], e2⟩
  cases x with
  | none =>
    cases y with
    | none => rfl
    | some y => simp only [key, Ident.four, List.append_assoc] at h; exact absurd (cut (by omega) (by omega) h).1 (by decide)
  | some x =>
    have ox := hx _ rfl
    cases y with
    | none => simp only [key, Ident.four, List.append_assoc] at h; exact absurd (cut (by omega) (by omega) h).1 (by decide)
    | some y =>
      have oy := hy _ rfl
      simp only [key, Ident.four, List.append_assoc] at h
      obtain ⟨-, h⟩ := cut (by omega) (by omega) h
      obtain ⟨e1, h⟩ := cut ox.dev oy.dev h
      obtain ⟨e2, h⟩ := cut ox.ino oy.ino h
      obtain ⟨e3, h⟩ := cut (Nat.lt_trans ox.size (by decide)) (Nat.lt_trans oy.size (by decide)) h
      rw [← List.append_nil (Homeros.le 8 x.time), ← List.append_nil (Homeros.le 8 y.time)] at h
      obtain ⟨e4, -⟩ := cut ox.time oy.time h
      cases x; cases y; simp_all

/-- What opening gives: the bytes the text would be saved as, and whether the editor says that the file changed since (`:w` is
refused then).  `out`: the bytes of a text in an undo state (line ends, the last line's). -/
def offer (out : Nat → List UInt8 → List UInt8) (d : List UInt8) (f : Option (Fid × List UInt8)) : Option (List UInt8) × Bool :=
  match Journal.given ckB ckE d with
  | some (some g) => if f.map (·.2) = some (out g.state g.text) then (f.map (·.2), false) else (some (out g.state g.text), decide (key (f.map (·.1)) ≠ g.id))
  | _ => (f.map (·.2), false)

/-- An identity that was on the disk before is still only that file's, with the bytes it had. -/
structure Aged (w w1 : World) : Prop where
  used : ∀ x ∈ w.used, x ∈ w1.used
  same : ∀ i, (w1.ino i).id ∈ w.used → (w1.ino i).id = (w.ino i).id ∧ (w1.ino i).data = (w.ino i).data

theorem Aged.set {w w1 : World} {i : Nat} {x : Ino Fid} (h : Aged w w1) (hx : x.id ∉ w1.used) :
    (∀ y ∈ w.used, y ∈ x.id :: w1.used) ∧ ∀ j, (upd w1.ino i x j).id ∈ w.used → (upd w1.ino i x j).id = (w.ino j).id ∧ (upd w1.ino i x j).data = (w.ino j).data := by
  refine ⟨fun y hy => .tail _ (h.used y hy), fun j hj => ?_⟩
  by_cases e : j = i
  · subst e; rw [upd_same] at hj; exact absurd (h.used _ hj) hx
  · rw [upd_ne _ _ e] at hj ⊢; exact h.same j hj

theorem Aged.does {rl : FPath} {w w1 w2 : World} {a : Act} (h : Aged w w1) (d : Does rl w1 a w2) : Aged w w2 := by
  cases d with
  | make _ hx _ => have := h.set (i := w1.made) (x := ⟨[], _, false⟩) hx; exact ⟨this.1, this.2⟩
  | @wr i off s x hx _ => have := h.set (i := i) (x := ⟨over (w1.ino i).data off s, x, false⟩) hx; exact ⟨this.1, this.2⟩
  | @cut i k x hx _ => have := h.set (i := i) (x := ⟨fit (w1.ino i).data k, x, false⟩) hx; exact ⟨this.1, this.2⟩
  | @sync i =>
    refine ⟨h.used, fun j => ?_⟩
    show (upd w1.ino i _ j).id ∈ w.used → (upd w1.ino i _ j).id = _ ∧ (upd w1.ino i _ j).data = _
    by_cases e : j = i
    · subst e; rw [upd_same]; exact h.same j
    · rw [upd_ne _ _ e]; exact h.same j
  | _ => exact ⟨h.used, h.same⟩

theorem Aged.other {rl : FPath} {w w1 w2 : World} (h : Aged w w1) (d : Other rl w1 w2) : Aged w w2 := by
  cases d with
  | @write i s x c _ hx _ => have := h.set (i := i) (x := ⟨s, x, c⟩) hx; exact ⟨this.1, this.2⟩
  | @put s x c hx _ => have := h.set (i := w1.made) (x := ⟨s, x, c⟩) hx; exact ⟨this.1, this.2⟩
  | remove => exact ⟨h.used, h.same⟩

theorem Did.aged {rl : FPath} {w w1 w2 : World} {l : List Act} (h : Did rl w1 l w2) (h0 : Aged w w1) : Aged w w2 := by
  induction h with
  | nil => exact h0
  | other d _ ih => exact ih (h0.other d)
  | act d _ ih => exact ih (h0.does d)

/-- With no record missing the journal gives the text of now, whole. -/
theorem based_now {file : List UInt8} {P : Journal.P} (h : Journal.PInv ckB ckE file P) (hb : P.s.based = true) : Journal.given ckB ckE P.s.disk = some (some P.s.now) := by
  obtain ⟨hd, hr⟩ := h.based hb
  have := Journal.given_records (t := []) ckB_lt ckE_lt h.goodRecs (by rw [hr]; rfl)
  rwa [List.append_nil, hr, ← hd] at this

/-- Where a `:w` can be stopped: `file_save` has made the calls `l1` and the journal is as before, or it has saved, and `journal_saved` has cut the journal. -/
def Halt (rl : FPath) (acts : List Act) (v : val) (w : World) (d0 : List UInt8) (w1 : World) (d : List UInt8) : Prop :=
  (∃ l1, l1 <+: acts ∧ Did rl w l1 w1 ∧ d = d0) ∨ Did rl w acts w1 ∧ (v = .Vint (ir 0) ∨ v = .Vint (ir 2)) ∧ d = []

/-- **`:w` stopped at any moment, and what opening the file then gives.**  With no change missing from the journal when it began (`based`) it is the new text,
the journal's and, once that is cut, the file's; unless another program wrote the file then.  An answer 4 cuts nothing: the journal keeps the text that a power cut may take from the name.  With a change missing, it is the file (`Safe`), or the
older text the journal has; and then the editor says that the file changed, and refuses `:w`, unless the file is still the very version that text was made from. -/
theorem write_moment {xi : ExternalCalls} {ge : genv} (O : Fs xi ge) (T : FText xi ge) (a : Arg) {args m t v m'} (h : (saveSpec O T a).post args m t v m') (hf : a.force = false)
    {file : List UInt8} {w₀ W : Now} {cs : List Cmd} {P : Journal.P} {ok : Bool} (hg : Goes file w₀ cs W P ok) (hw : w₀.Ok file)
    (out : Nat → List UInt8 → List UInt8) (hn : a.new = out W.st W.tx) :
    O.acts t = [] ∧ v = .Vint (ir 3) ∨ ∃ rl, ∀ w, Begins rl w → (∀ g, Journal.given ckB ckE P.s.disk = some (some g) → ∃ x, g.id = key x ∧ ∀ y, x = some y → y ∈ w.used ∧ FidOk y) →
      ∀ w1 d, Halt rl (O.acts t) v w P.s.disk w1 d → (∀ x, (w1.at rl).map (·.1) = some x → FidOk x) →
        (P.s.based = true → (offer out d (w1.at rl)).1 = some a.new ∨ d = [] ∧ w1.quiet = false) ∧
        (offer out d (w1.at rl) = ((w1.at rl).map (·.2), false) ∧ Safe rl a.new w1 ∧ (Did rl w (O.acts t) w1 → Tells rl a.new (O.acts t) v w1) ∨
          ∃ g, Journal.given ckB ckE d = some (some g) ∧ (offer out d (w1.at rl)).1 = some (out g.state g.text) ∧
            ((offer out d (w1.at rl)).2 = true ∨ w1.at rl = none ∧ g.id = key none ∨
              ∃ i, w1.name rl = some i ∧ g.id = key (some (w.ino i).id) ∧ w1.at rl = some ((w.ino i).id, (w.ino i).data))) := by
  rcases save_safe O T a h with r | ⟨rl, R⟩
  · exact .inl r
  refine .inr ⟨rl, fun w hB hid w1 d hh hok => ?_⟩
  obtain ⟨S1, S2⟩ := R w hB
  have hP := (hg.run hw).inv
  have safe : Safe rl a.new w1 := by
    rcases hh with ⟨l1, hl, hd, -⟩ | ⟨hd, -, -⟩
    · exact (S1 l1 w1 hl hd hf).1
    · exact (S1 _ w1 List.prefix_rfl hd hf).1
  have aged : Aged w w1 := by
    have h0 : Aged w w := ⟨fun _ h => h, fun _ _ => ⟨rfl, rfl⟩⟩
    rcases hh with ⟨l1, -, hd, -⟩ | ⟨hd, -, -⟩ <;> exact hd.aged h0
  have cutS := S2 w1
  have nil : Journal.given ckB ckE [] = some none := by rfl
  constructor
  · intro hb
    rcases hh with ⟨-, -, -, ed⟩ | ⟨hd, hv, rfl⟩
    case inr =>
      cases hq : w1.quiet with
      | false => exact .inr ⟨rfl, rfl⟩
      | true =>
        have hk : some a.new = _ := (cutS hd).1 (hv.imp id .inl) hq
        refine .inl ?_
        simp only [offer, nil, World.at, hk, Option.map_map]; rfl
    refine .inl ?_
    have hg' := based_now hP hb
    rw [← ed, hg.now] at hg'
    have e : out (W.got file).state (W.got file).text = a.new := hn.symm
    unfold offer; rw [hg']; simp only [e]
    split
    · assumption
    · rfl
  · cases hq : Journal.given ckB ckE d with
    | none => exact .inl ⟨by simp only [offer, hq], safe, cutS⟩
    | some q =>
      cases q with
      | none => exact .inl ⟨by simp only [offer, hq], safe, cutS⟩
      | some g =>
        have ed : d = P.s.disk := by
          rcases hh with ⟨_, -, -, e⟩ | ⟨-, -, e⟩
          · exact e
          · rw [e, nil] at hq; cases hq
        by_cases hs : (w1.at rl).map (·.2) = some (out g.state g.text)
        · exact .inl ⟨by simp only [offer, hq, ite_eq_left hs], safe, cutS⟩
        refine .inr ⟨g, rfl, by simp only [offer, hq, ite_eq_right hs], ?_⟩
        simp only [offer, hq, ite_eq_right hs, decide_eq_true_eq]
        by_cases hx : key ((w1.at rl).map (·.1)) = g.id
        · refine .inr ?_
          obtain ⟨x, ex, hu⟩ := hid g (ed ▸ hq)
          have := key_inj hok (fun z hz => (hu z hz).2) (hx.trans ex)
          subst this
          cases hi : w1.name rl with
          | none => exact .inl ⟨by simp [World.at, hi], by simpa [World.at, hi] using ex⟩
          | some i =>
            have e : w1.at rl = some ((w1.ino i).id, (w1.ino i).data) := by simp [World.at, hi]
            obtain ⟨e1, e2⟩ := aged.same i (hu _ (by rw [e]; rfl)).1
            exact .inr ⟨i, rfl, by rw [ex, e, ← e1]; rfl, by rw [e, e1, e2]⟩
        · exact .inl hx

#print axioms write_moment

end Homeros.Reader.Sv
