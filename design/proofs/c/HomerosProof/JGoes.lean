import HomerosProof.JDo

/-! # What the journal's file can be at every moment of an evening

An editor is told what to do, one call after another.  `Goes`: where the model is after them.  `Moment`: what the
file may be, at the end or killed anywhere inside a call; and what that gives back (`Moment.kill`). -/

namespace Homeros.Reader

open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.Globalenvs CompCert4Lean.Cfrontend.Clight

abbrev Bytes := List UInt8

/-- The file's identity, the text's state and the text. -/
structure Now where
  d : Ident
  st : Nat
  tx : Bytes

inductive Cmd
  | edit (pos ndel : Nat) (ins : Bytes) (st : Nat)   -- `journal_edit`, and then the text changes so
  | base                                             -- `journal_base`
  | saved (d : Ident)                                -- the file has the text, and has this identity now; `journal_saved`
  | sync                                             -- `journal_sync`

def Cmd.next : Cmd → Now → Now
  | .edit p n i s, w => ⟨w.d, s, Journal.splice w.tx p n i⟩
  | .saved d, w => { w with d := d }
  | _, w => w

abbrev Now.got (file : Bytes) (w : Now) : Journal.Got := gotJ file w.d w.st w.tx

structure Now.Ok (file : Bytes) (w : Now) : Prop where
  fits : Journal.Fits file (w.got file)
  id : w.d.Ok

/-- An edit lies in the text; and all fits. -/
def Can (file : Bytes) : List Cmd → Now → Prop
  | [], _ => True
  | c :: cs, w => (match c with | .edit p n i _ => p + n ≤ w.tx.length ∧ i.length < 2 ^ 54 | _ => True) ∧ (c.next w).Ok file ∧ Can file cs (c.next w)

abbrev Maybe (file : Bytes) (P Q : Journal.P) : Prop := Q = P ∨ Step' file P Q
/-- No sync failed; and no cut after a save failed while the journal did not have the last change (`step_do`). -/
def Fine (file : Bytes) (P Q : Journal.P) : Prop := Q.s = P.s ∨ Journal.Do ckB ckE file P.s Q.s

/-- What a save and a good sync promise. -/
def Says (P Q : Journal.P) (ops : List Op) : Cmd → Prop
  | .saved _ => Q.s.file = P.s.now.text ∧ Q.since = [P.s.now.text]
  | .sync => .sync true ∈ ops → Q.syn = P.s.recs ∧ (Journal.Same P.s.recs P.s.file P.s.last → Q.since = [P.s.last])
  | _ => True

def P0 (file : Bytes) (w : Now) : Journal.P := ⟨⟨[], [], false, w.got file, w.tx, w.tx⟩, [], [], [w.tx], false, false⟩

/-- The model after the calls `cs`; `ok` when all went well enough for a kill to lose nothing recorded. -/
inductive Goes (file : Bytes) (w₀ : Now) : List Cmd → Now → Journal.P → Bool → Prop
  | start : Goes file w₀ [] w₀ (P0 file w₀) true
  | call {cs w P ok} (c : Cmd) (ops : List Op) (P₁ P' : Journal.P) (ok' : Bool) : Goes file w₀ cs w P ok → Maybe file P P₁ → Maybe file P₁ P' → (P₁.s.now = P.s.now ∨ P₁ = P') → P'.s.now = (c.next w).got file →
      P'.s.disk = doneBy P.s.disk ops → Says P P' ops c → (ok' = true ↔ ok = true ∧ Fine file P P₁ ∧ Fine file P₁ P') → Goes file w₀ (cs ++ [c]) (c.next w) P' ok'

variable {file : Bytes} {w₀ w : Now} {cs : List Cmd} {P Q : Journal.P} {ok : Bool}

theorem Goes.run (h : Goes file w₀ cs w P ok) (hw : w₀.Ok file) : Journal.PRun ckB ckE file P := by
  have st : ∀ {P Q}, Journal.PRun ckB ckE file P → Maybe file P Q → Journal.PRun ckB ckE file Q := fun h s => s.elim (fun e => e ▸ h) (.step h)
  induction h with
  | start => exact .start _ hw.fits
  | call _ _ _ _ _ _ h1 h2 _ _ _ _ _ ih => exact st (st ih h1) h2

theorem Goes.now (h : Goes file w₀ cs w P ok) : P.s.now = w.got file := by cases h with | start => rfl | call => assumption

theorem Goes.fine (h : Goes file w₀ cs w P ok) (hw : w₀.Ok file) (hok : ok = true) : Journal.Run ckB ckE file P.s := by
  have st : ∀ {P Q : Journal.P}, Journal.Run ckB ckE file P.s → Fine file P Q → Journal.Run ckB ckE file Q.s := fun h s => s.elim (fun e => e ▸ h) (.step h)
  induction h with
  | start => exact .start _ hw.fits
  | call _ _ _ _ _ _ _ _ _ _ _ _ hf ih => obtain ⟨h0, h1, h2⟩ := hf.1 hok; exact st (st (ih h0) h1) h2

/-- The texts a promise can be about are texts the editor had. -/
theorem since_step (h : Step' file P Q) : ∀ s ∈ Q.s.last :: Q.since, s ∈ P.s.last :: P.since ∨ s = Q.s.now.text := by
  intro s hs
  cases h with
  | sync _ _ =>
    rename_i new _ _
    cases new with
    | true => simp only [ite_true, List.mem_cons, List.not_mem_nil, or_false, or_self] at hs; exact .inl (hs ▸ .head _)
    | false => exact .inl hs
  | saved cut => simp only [List.mem_cons, List.not_mem_nil, or_false, or_self] at hs; exact .inr hs
  | edit | base =>
    simp only [List.mem_cons] at hs ⊢
    rcases hs with hs | hs | hs
    · exact .inr hs
    · exact .inr hs
    · exact .inl (.inr hs)
  | _ => exact .inl hs

theorem Goes.told (h : Goes file w₀ cs w P ok) : ∀ s ∈ P.s.last :: P.since, ∃ pre, pre <+: cs ∧ s = (pre.foldl (fun w c => c.next w) w₀).tx := by
  have aft : ∀ {cs w P ok}, Goes file w₀ cs w P ok → w = cs.foldl (fun w c => c.next w) w₀ := fun h => by
    induction h with
    | start => rfl
    | call _ _ _ _ _ _ _ _ _ _ _ _ _ ih => rw [List.foldl_append, ← ih]; rfl
  induction h with
  | start => intro s hs; exact ⟨[], List.nil_prefix, by simpa [P0] using hs⟩
  | @call cs w P ok c ops P₁ P' ok' hg h1 h2 hm hn hd hs hf ih =>
    intro s hs
    have old : ∀ {s}, (∃ pre, pre <+: cs ∧ s = (pre.foldl (fun w c => c.next w) w₀).tx) → ∃ pre, pre <+: cs ++ [c] ∧ s = (pre.foldl (fun w c => c.next w) w₀).tx :=
      fun ⟨p, hp, e⟩ => ⟨p, hp.trans (List.prefix_append _ _), e⟩
    have new : P'.s.now.text = ((cs ++ [c]).foldl (fun w c => c.next w) w₀).tx := by rw [hn, List.foldl_append, ← aft hg]; rfl
    have cur : ∃ pre, pre <+: cs ++ [c] ∧ P.s.now.text = (pre.foldl (fun w c => c.next w) w₀).tx := ⟨cs, List.prefix_append _ _, by rw [hg.now, ← aft hg]; rfl⟩
    have one : ∀ {P Q : Journal.P} {s}, Maybe file P Q → s ∈ Q.s.last :: Q.since → s ∈ P.s.last :: P.since ∨ s = Q.s.now.text := fun h hs => h.elim (fun e => .inl (e ▸ hs)) fun h => since_step h _ hs
    rcases one h2 hs with hs | rfl
    · rcases one h1 hs with hs | rfl
      · exact old (ih s hs)
      · rcases hm with hm | rfl
        · rw [hm]; exact cur
        · exact ⟨_, List.prefix_rfl, new⟩
    · exact ⟨_, List.prefix_rfl, new⟩

/-- What the journal's file is at some moment: after the calls `cs`, or inside the next. -/
def Moment (file : Bytes) (w₀ : Now) (cmds : List Cmd) (d : Bytes) : Prop :=
  ∃ cs w P ok Q, cs <+: cmds ∧ Goes file w₀ cs w P ok ∧ Maybe file P Q ∧ (ok = true → Fine file P Q) ∧ Q.s.disk = d

/-- **Killed at any moment**, the journal or the file gives a text no older than the last save or good sync; and when no
sync failed, nor a cut after a save, it is the last text that was recorded or saved. -/
theorem Moment.kill {cmds d} (h : Moment file w₀ cmds d) (hw : w₀.Ok file) : ∃ cs w P ok Q, cs <+: cmds ∧ Goes file w₀ cs w P ok ∧ Maybe file P Q ∧ Q.s.disk = d ∧
    (Q.s.file ∈ Q.since ∨ ∃ g, Journal.given ckB ckE d = some (some g) ∧ g.text ∈ Q.since) ∧ (ok = true → Journal.found ckB ckE Q.s = some Q.s.last) := by
  obtain ⟨cs, w, P, ok, Q, h1, h2, h3, h4, rfl⟩ := h
  refine ⟨cs, w, P, ok, Q, h1, h2, h3, rfl, Journal.kill_sync ckB_lt ckE_lt (h3.elim (fun e => e ▸ h2.run hw) (.step (h2.run hw))), fun hok => Journal.kill (file := file) ckB_lt ckE_lt ?_⟩
  exact (h4 hok).elim (fun e => e ▸ h2.fine hw hok) (.step (h2.fine hw hok))

theorem Seen.append {a b : List Op} : ∀ {d d'}, Seen d (a ++ b) d' → Seen d a d' ∨ Seen (doneBy d a) b d' := by
  induction a with
  | nil => exact .inr
  | cons o a ih =>
    intro d d' h
    cases h with
    | here => exact .inl (.here _ _)
    | inside => exact .inl (.inside _ _ _ _ (by assumption))
    | next => rename_i h; exact (ih h).imp (.next _ _ _ _) id

/-- After a call: the model has taken it, and all that was seen of the file on the way is a moment. -/
structure Took (O : Os xi ge) (file : Bytes) (w₀ : Now) (cs : List Cmd) (c : Cmd) (w : Now) (P : Journal.P) (ok : Bool) (ops : List Op) (m' : mem) (jb : block) (fd : Nat) (x' : Jr) (P' : Journal.P) (ok' : Bool) : Prop where
  goes : Goes file w₀ (cs ++ [c]) (c.next w) P' ok'
  own : Jown O m' jb x'
  fd : x'.fd = fd
  rel : Rel x' P'
  disk : P'.s.disk = doneBy P.s.disk ops
  seen : ∀ d, Seen P.s.disk ops d → ∃ Q, Maybe file P Q ∧ (ok = true → Fine file P Q) ∧ Q.s.disk = d

section
variable {xi : ExternalCalls} {ge : genv} {x : Jr} {O : Os xi ge} {jb : block} {args : List val} {m m' : mem} {t : trace} {v : val}

theorem went_fine {P Q} (h : Q = P ∨ Went file P Q) : Maybe file P Q ∧ Fine file P Q :=
  h.elim (fun e => ⟨.inl e, .inl (e ▸ rfl)⟩) fun h => ⟨.inr h.1, .inr h.2⟩

theorem Did.took {c : Cmd} {x' : Jr} {ops : List Op} (h : Goes file w₀ cs w P ok) (D : Did file P ops ((c.next w).got file) x') (hj : Jown O m' jb x') (hfd : x'.fd = x.fd) (hs : ∀ Q, Says P Q ops c) :
    ∃ P', Took O file w₀ cs c w P ok ops m' jb x.fd x' P' ok := by
  obtain ⟨P', h1, h2, h3, h4⟩ := D.end_
  obtain ⟨a, b⟩ := went_fine h1
  exact ⟨P', .call c ops P' P' ok h a (.inl rfl) (.inr rfl) h2 h3 (hs _) ⟨fun h => ⟨h, b, .inl rfl⟩, (·.1)⟩, hj, hfd, h4, h3, fun d hd => by
    obtain ⟨Q, h1, h2⟩ := D.mid d hd; obtain ⟨a, b⟩ := went_fine h1; exact ⟨Q, a, fun _ => b, h2⟩⟩

theorem edit_took (hw : w₀.Ok file) (h : Goes file w₀ cs w P ok) (R : Rel x P) {ip ins pos ndel st} (hp : pos + ndel ≤ w.tx.length) (hi : ins.length < 2 ^ 54) (hf : (Cmd.next (.edit pos ndel ins st) w).Ok file)
    (hc : (editSpec O jb x ip ins pos ndel st).post args m t v m') : ∃ x' P', Took O file w₀ cs (.edit pos ndel ins st) w P ok (O.ops x.fd t) m' jb x.fd x' P' ok := by
  have hn := h.now
  have I := (h.run hw).inv
  obtain ⟨x', h1, h2, D⟩ := edit_did I R (by rw [hn]; exact ⟨hp, by have := I.fits.text; rwa [hn] at this, hi, hf.fits.state, rfl⟩) (by rw [hn]; exact hf.fits) hc
  rw [hn] at D
  exact ⟨x', Did.took h D h1 h2 fun _ => trivial⟩

theorem base_took (hw : w₀.Ok file) (h : Goes file w₀ cs w P ok) (R : Rel x P) {T : TextLib xi ge} {g xb ib io y} (hc : (jbaseSpec O T jb x g xb ib io file y w.tx w.d w.st).post args m t v m') :
    ∃ x' P', Took O file w₀ cs .base w P ok (O.ops x.fd t) m' jb x.fd x' P' ok := by
  obtain ⟨x', h1, h2, D⟩ := base_did (h.run hw).inv R h.now hc
  rw [h.now] at D
  exact ⟨x', Did.took h D h1 h2 fun _ => trivial⟩

open Classical in
theorem saved_took (h : Goes file w₀ cs w P ok) (R : Rel x P) {d : Ident} (hf : (Cmd.next (.saved d) w).Ok file) (hc : (savedSpec O jb x).post args m t v m') :
    ∃ x' P' ok', Took O file w₀ cs (.saved d) w P ok (O.ops x.fd t) m' jb x.fd x' P' ok' := by
  obtain ⟨x', h1, h2, cut, P₁, h3, h4, h5, h6, h7, h8, h9, h10, h11⟩ := saved_did (file := file) R hc
  let P' : Journal.P := { P₁ with s := { P₁.s with now := (Cmd.next (.saved d) w).got file } }
  have st : Step' file P₁ P' := .editLost _ _ h9 hf.fits
  refine ⟨x', P', decide (ok = true ∧ Fine file P P₁ ∧ Fine file P₁ P'), ⟨.call _ (O.ops x.fd t) P₁ P' _ h (.inr h3) (.inr st) (.inl h4) rfl h6 ⟨h5, h10⟩ decide_eq_true_iff, h1, h2, ⟨h7.based, h7.len, h7.dur, h7.dirty⟩, h6, fun e he => ?_⟩⟩
  have same : e = P.s.disk → ∃ Q, Maybe file P Q ∧ (ok = true → Fine file P Q) ∧ Q.s.disk = e := fun h => ⟨P, .inl rfl, fun _ => .inl rfl, h.symm⟩
  cases cut with
  | false => rw [h8] at he; exact same he.nil
  | true =>
    have h6' := h6
    rw [h8] at he h6'
    cases he with
    | here => exact same rfl
    | next => rename_i he; exact ⟨P₁, .inr h3, fun _ => .inr (h11 rfl), by rw [he.nil]; exact h6'⟩

open Classical in
theorem sync_took (h : Goes file w₀ cs w P ok) (R : Rel x P) {name} (hc : (syncSpec O jb x name).post args m t v m') :
    ∃ x' P' ok', Took O file w₀ cs .sync w P ok (O.ops x.fd t) m' jb x.fd x' P' ok' := by
  obtain ⟨x', h1, h2, P', h3, h4, h5, h6, h7, -, h8, h9⟩ := sync_did (file := file) R (decide (Journal.Same P.s.recs P.s.file P.s.last)) of_decide_eq_true hc
  have hd := h5.trans h6.symm
  refine ⟨x', P', decide (ok = true ∧ Fine file P P' ∧ Fine file P' P'), ⟨.call _ (O.ops x.fd t) P' P' _ h h3 (.inl rfl) (.inl h4) (h4.trans h.now) hd (fun hs => ⟨(h8 hs).1, fun hl => (h8 hs).2 (decide_eq_true hl)⟩) decide_eq_true_iff, h1, h2, h7, hd,
    fun e he => ⟨P, .inl rfl, fun _ => .inl rfl, ?_⟩⟩⟩
  exact (h9 e he).symm
end

#print axioms saved_took
#print axioms sync_took
#print axioms edit_took
#print axioms base_took
#print axioms Moment.kill
#print axioms Goes.told

end Homeros.Reader
