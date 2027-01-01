import HomerosProof.JBase

/-! # What the C writes is what the journal's model does

`journal_base`, `journal_edit`, `journal_saved` and `journal_sync` each take one step of the model (`Journal.PDo`),
and at every moment inside a call the file is as after one such step: so `Journal.kill`, `kill_sync` and `power`
speak of the C. -/

namespace Homeros.Reader

open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.Globalenvs CompCert4Lean.Cfrontend.Clight CompCert4Lean.Lib.Integers
open CompCert4Lean.Common.AST
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs

variable {xi : ExternalCalls} {ge : genv}

/-! ## The file -/

def Op.act : Op → List UInt8 → List UInt8
  | .write s, d => d ++ s
  | .cut n, d => d.take n
  | .sync _, d => d

def doneBy (d : List UInt8) (ops : List Op) : List UInt8 := ops.foldl (fun d o => o.act d) d

/-- What the file can be while `ops` are done: before one of them, inside a write, or at the end. -/
inductive Seen : List UInt8 → List Op → List UInt8 → Prop
  | here (d ops) : Seen d ops d
  | inside (d s ops q) : q <+: s → Seen d (.write s :: ops) (d ++ q)
  | next (d o ops d') : Seen (o.act d) ops d' → Seen d (o :: ops) d'

theorem doneBy_writes (ws : List (List UInt8)) : ∀ (d : List UInt8) (r : List Op), doneBy d (ws.map .write ++ r) = doneBy (d ++ ws.flatten) r := by
  induction ws with
  | nil => intro d r; simp
  | cons w ws ih => intro d r; have := ih (d ++ w) r; simp only [doneBy, List.map_cons, List.cons_append, List.foldl_cons, List.flatten_cons, ← List.append_assoc] at *; exact this

theorem Seen.nil {d d' : List UInt8} (h : Seen d [] d') : d' = d := by cases h; rfl

theorem Seen.writes {r : List Op} {d' : List UInt8} : ∀ {ws : List (List UInt8)} {d}, Seen d (ws.map .write ++ r) d' → (∃ q, q <+: ws.flatten ∧ d' = d ++ q) ∨ Seen (d ++ ws.flatten) r d'
  | [], d, h => .inr (by simpa using h)
  | w :: ws, d, h => by
    cases h with
    | here => exact .inl ⟨[], List.nil_prefix, by simp⟩
    | inside => rename_i q hq; exact .inl ⟨q, hq.trans (List.prefix_append _ _), rfl⟩
    | next =>
      rename_i h
      rcases Seen.writes (ws := ws) (r := r) (d := d ++ w) h with ⟨q, h1, rfl⟩ | h
      · exact .inl ⟨w ++ q, (List.prefix_append_right_inj _).2 h1, by simp [Op.act]⟩
      · exact .inr (by simpa [Op.act] using h)

/-! ## The bytes -/

theorem le_eq (k n : Nat) : Journal.le k n = Homeros.le k n := by
  induction k generalizing n with
  | zero => rfl
  | succ k ih => simp only [Journal.le, Homeros.le, ih]

theorem enc_edit (pos ndel : Nat) (ins : List UInt8) (st : Nat) : (Journal.Rec.edit pos ndel ins st).enc ckB ckE = recB pos ndel ins st := by
  simp only [Journal.Rec.enc, Journal.body, recB, recE, le_eq, ckE]

/-- The model's text with its name, state and identity. -/
def gotJ (p : List UInt8) (d : Ident) (st : Nat) (tx : List UInt8) : Journal.Got := ⟨p, tx, st, d.four ++ Homeros.le 8 d.time⟩

theorem enc_base (p : List UInt8) (d : Ident) (st : Nat) (tx : List UInt8) : (Journal.Rec.base (gotJ p d st tx)).enc ckB ckE = baseB p d st tx := by
  have hh : Journal.head (gotJ p d st tx) = baseH p d st tx.length := by simp only [Journal.head, gotJ, baseH, le_eq, List.append_assoc]; rfl
  have ho : bOld (baseH p d st tx.length) = false := by simp only [baseH]; rfl
  simp only [Journal.Rec.enc, hh, baseB, restB, le_eq, ckB, baseSum, ho]
  simp [gotJ]

/-! ## The steps -/

abbrev Step' := Journal.PDo ckB ckE
/-- A step the model without syncs takes too. -/
abbrev Went (file : List UInt8) (P P' : Journal.P) : Prop := Step' file P P' ∧ Journal.Do ckB ckE file P.s P'.s
abbrev len' (rs : List Journal.Rec) : Nat := (Journal.bytes ckB ckE rs).length

/-- The C's struct says what the model's state says. -/
structure Rel (x : Jr) (P : Journal.P) : Prop where
  based : x.based = P.s.based
  len : x.len = len' P.s.recs
  dur : x.dur = len' P.syn
  dirty : x.dirty = P.dirty

/-- A call that did `ops`: it is a step of the model or none, and so is every moment inside it. -/
structure Did (file : List UInt8) (P : Journal.P) (ops : List Op) (now : Journal.Got) (x' : Jr) : Prop where
  end_ : ∃ P', (P' = P ∨ Went file P P') ∧ P'.s.now = now ∧ P'.s.disk = doneBy P.s.disk ops ∧ Rel x' P'
  mid : ∀ d, Seen P.s.disk ops d → ∃ P', (P' = P ∨ Went file P P') ∧ P'.s.disk = d

theorem torn_or {q s : List UInt8} (h : q <+: s) : q = s ∨ q.length < s.length :=
  (Nat.lt_or_ge q.length s.length).symm.imp_left fun hl => h.eq_of_length (Nat.le_antisymm h.length_le hl)

theorem bytes_len_snoc (rs : List Journal.Rec) (r : Journal.Rec) : len' (rs ++ [r]) = len' rs + (r.enc ckB ckE).length := by
  simp only [len', Journal.bytes_snoc, List.length_append]

section
variable {file : List UInt8} {P : Journal.P} {x : Jr} {O : Os xi ge} {jb : block} {args : List val} {m m' : mem} {t : trace} {v : val}

/-- `journal_edit`, and the change it is told of. -/
theorem edit_did (I : Journal.PInv ckB ckE file P) (R : Rel x P) {ip ins pos ndel st} (hg : (Journal.Rec.edit pos ndel ins st).Good file (some P.s.now)) (hf : Journal.Fits file (P.s.now.after pos ndel ins st))
    (h : (editSpec O jb x ip ins pos ndel st).post args m t v m') : ∃ x', Jown O m' jb x' ∧ x'.fd = x.fd ∧ Did file P (O.ops x.fd t) (P.s.now.after pos ndel ins st) x' := by
  obtain ⟨-, h⟩ := h
  cases hb : x.based with
  | false =>
    rw [hb, ite_eq_right (by decide)] at h
    obtain ⟨-, h1, h2⟩ := h
    rw [h1]
    have hb' : P.s.based = false := R.based ▸ hb
    exact ⟨x, h2, rfl, ⟨_, .inr ⟨.editLost P _ hb' hf, .editLost _ _ hb' hf⟩, rfl, rfl, ⟨hb.trans hb'.symm, R.len, R.dur, R.dirty⟩⟩, fun d hd => ⟨P, .inl rfl, hd.nil.symm⟩⟩
  | true =>
    rw [hb, ite_eq_left rfl, ← enc_edit] at h
    have hb' : P.s.based = true := R.based ▸ hb
    obtain ⟨k, hk, -⟩ := I.behind
    have mid : ∀ {ws : List (List UInt8)}, ws.flatten <+: (Journal.Rec.edit pos ndel ins st).enc ckB ckE → ∀ d, Seen P.s.disk (ws.map .write) d → ∃ P', (P' = P ∨ Went file P P') ∧ P'.s.disk = d := fun {ws} hw d hd => by
      have key : ∃ q, q <+: (Journal.Rec.edit pos ndel ins st).enc ckB ckE ∧ d = P.s.disk ++ q := by
        rcases Seen.writes (ws := ws) (r := []) (by simpa using hd) with ⟨q, h1, h2⟩ | h
        · exact ⟨q, h1.trans hw, h2⟩
        · exact ⟨_, hw, h.nil⟩
      obtain ⟨q, h1, rfl⟩ := key
      rcases torn_or h1 with rfl | hl
      · exact ⟨_, .inr ⟨.edit P pos ndel ins st hb' hg hf hk, .edit _ pos ndel ins st hb' hg hf⟩, rfl⟩
      · exact ⟨_, .inr ⟨.editTorn P pos ndel ins st q hb' hg hf ⟨h1, hl⟩, .editTorn _ pos ndel ins st q hb' hg hf ⟨h1, hl⟩⟩, rfl⟩
    rcases h with ⟨-, ⟨ws, h1, h2⟩, ms, h3⟩ | ⟨-, q, ⟨ws, h1, h2⟩, h3, h4, h5⟩
    · refine ⟨_, h3, rfl, ⟨_, .inr ⟨.edit P pos ndel ins st hb' hg hf hk, .edit _ pos ndel ins st hb' hg hf⟩, rfl, ?_, ⟨hb'.symm, ?_, R.dur, rfl⟩⟩, h1 ▸ mid (by rw [h2]; exact List.prefix_rfl)⟩
      · have := doneBy_writes ws P.s.disk []
        rw [List.append_nil] at this
        rw [h1, this, h2]; rfl
      · show x.len + _ = len' _
        rw [bytes_len_snoc, R.len]
    · have hl : q.length < ((Journal.Rec.edit pos ndel ins st).enc ckB ckE).length := h4.elim (fun h => by rw [h]; simp [Journal.Rec.enc, Journal.body, List.length_append]; omega) id
      refine ⟨_, h5, rfl, ⟨_, .inr ⟨.editTorn P pos ndel ins st q hb' hg hf ⟨h3, hl⟩, .editTorn _ pos ndel ins st q hb' hg hf ⟨h3, hl⟩⟩, rfl, ?_, ⟨rfl, R.len, R.dur, R.dirty⟩⟩, h1 ▸ mid (h2 ▸ h3)⟩
      have := doneBy_writes ws P.s.disk []
      rw [List.append_nil] at this
      rw [h1, this, h2]; rfl

/-- `journal_base`, called with the text the editor has. -/
theorem base_did (I : Journal.PInv ckB ckE file P) (R : Rel x P) {T : TextLib xi ge} {g xb ib io p y tx d st} (hnow : P.s.now = gotJ p d st tx)
    (h : (jbaseSpec O T jb x g xb ib io p y tx d st).post args m t v m') : ∃ x', Jown O m' jb x' ∧ x'.fd = x.fd ∧ Did file P (O.ops x.fd t) P.s.now x' := by
  obtain ⟨-, h⟩ := h
  have none' : O.ops x.fd t = [] → Did file P (O.ops x.fd t) P.s.now x := fun h => by
    rw [h]; exact ⟨⟨P, .inl rfl, rfl, rfl, R⟩, fun d hd => ⟨P, .inl rfl, hd.nil.symm⟩⟩
  cases hb : x.based with
  | true =>
    rw [hb, ite_eq_left rfl] at h
    exact ⟨x, h.2.2, rfl, none' h.2.1⟩
  | false =>
  rw [hb, ite_eq_right (by decide), ← enc_base, ← hnow] at h
  have hb' : P.s.based = false := R.based ▸ hb
  obtain ⟨k, hk, -⟩ := I.behind
  have cut := I.cut
  -- a front of the base, behind the cut
  have front : ∀ {q}, q <+: (Journal.Rec.base P.s.now).enc ckB ckE → ∃ P', (P' = P ∨ Went file P P') ∧ P'.s.disk = P.s.disk.take x.len ++ q := fun {q} h1 => by
    rw [R.len]
    rcases torn_or h1 with rfl | hl
    · exact ⟨_, .inr ⟨.base P hb' hk, .base _ hb'⟩, rfl⟩
    · exact ⟨_, .inr ⟨.baseTorn P q false hb' ⟨h1, hl⟩, .baseTorn _ q hb' ⟨h1, hl⟩⟩, rfl⟩
  have again : ∀ q, (P.s.disk.take x.len ++ q).take x.len = P.s.disk.take x.len := fun q => by
    rw [R.len, cut]; exact List.take_left
  have mid : ∀ {ws : List (List UInt8)} {r : List Op}, (r = [] ∨ r = [.cut x.len]) → ws.flatten <+: (Journal.Rec.base P.s.now).enc ckB ckE → ∀ d', Seen P.s.disk (.cut x.len :: (ws.map .write ++ r)) d' →
      ∃ P', (P' = P ∨ Went file P P') ∧ P'.s.disk = d' := fun {ws r} hr hw d' hd => by
    cases hd with
    | here => exact ⟨P, .inl rfl, rfl⟩
    | next =>
      rename_i hd
      rcases Seen.writes (ws := ws) (r := r) hd with ⟨q, h1, rfl⟩ | h
      · exact front (h1.trans hw)
      · rcases hr with rfl | rfl
        · rw [h.nil]; exact front hw
        · cases h with
          | here => exact front hw
          | next =>
            rename_i h
            rw [h.nil]
            obtain ⟨P', h1, h2⟩ := front List.nil_prefix
            exact ⟨P', h1, by rw [h2, List.append_nil]; exact (again _).symm⟩
  rcases h with ⟨-, ⟨ws, h1, h2⟩, ms, h3⟩ | ⟨-, h1, h2⟩ | ⟨-, ⟨ws, h1, h2, h3⟩, d', ms, h4, h5⟩
  · refine ⟨_, h3, rfl, ⟨_, .inr ⟨.base P hb' hk, .base _ hb'⟩, rfl, ?_, ⟨rfl, ?_, R.dur, rfl⟩⟩, ?_⟩
    · have := doneBy_writes ws (P.s.disk.take x.len) []
      rw [List.append_nil] at this
      rw [h1]; show _ = doneBy (P.s.disk.take x.len) (ws.map .write)
      rw [this, h2, R.len]; rfl
    · show x.len + _ = len' _
      rw [bytes_len_snoc, R.len]
    · have := mid (ws := ws) (.inl rfl) (by rw [h2]; exact List.prefix_rfl)
      rwa [List.append_nil, ← h1] at this
  · exact ⟨x, h2, rfl, none' h1⟩
  · have hdy : (P.dirty || d') = d' := by
      rw [← R.dirty]; cases hx : x.dirty with
      | true => rw [h5 hx]; rfl
      | false => rfl
    rcases h3 with h3 | h3
    · refine ⟨_, h4, rfl, ⟨_, .inr ⟨.baseTorn P [] d' hb' (Journal.torn_nil _), .baseTorn _ [] hb' (Journal.torn_nil _)⟩, rfl, ?_, ⟨hb'.symm, R.len, R.dur, hdy.symm⟩⟩, h3 ▸ mid (.inr rfl) h1⟩
      rw [h3]; show _ = doneBy (P.s.disk.take x.len) (ws.map .write ++ [.cut x.len])
      rw [doneBy_writes]; show P.s.disk.take (len' P.s.recs) ++ [] = (P.s.disk.take x.len ++ ws.flatten).take x.len
      rw [again, R.len, List.append_nil]
    · refine ⟨_, h4, rfl, ⟨_, .inr ⟨.baseTorn P ws.flatten d' hb' ⟨h1, h2⟩, .baseTorn _ ws.flatten hb' ⟨h1, h2⟩⟩, rfl, ?_, ⟨hb'.symm, R.len, R.dur, hdy.symm⟩⟩, ?_⟩
      · have := doneBy_writes ws (P.s.disk.take x.len) []
        rw [List.append_nil] at this
        rw [h3]; show _ = doneBy (P.s.disk.take x.len) (ws.map .write)
        rw [this, R.len]; rfl
      · have := mid (ws := ws) (.inl rfl) h1
        rwa [List.append_nil, ← h3] at this

/-- `journal_saved`, once the file has the text. -/
theorem saved_did (R : Rel x P) (h : (savedSpec O jb x).post args m t v m') : ∃ x', Jown O m' jb x' ∧ x'.fd = x.fd ∧ ∃ cut : Bool, ∃ P', Journal.PDo ckB ckE file P P' ∧ P'.s.now = P.s.now ∧
    P'.s.file = P.s.now.text ∧ P'.s.disk = doneBy P.s.disk (O.ops x.fd t) ∧ Rel x' P' ∧ (O.ops x.fd t = if cut then [.cut 0] else []) ∧
    P'.s.based = false ∧ P'.since = [P.s.now.text] ∧ (cut = true → Journal.Do ckB ckE file P.s P'.s) := by
  obtain ⟨-, h1, h2⟩ := h
  rcases h2 with h2 | h2
  · exact ⟨_, h1, rfl, true, _, .saved P true, rfl, rfl, by rw [h2]; rfl, ⟨rfl, rfl, rfl, R.dirty⟩, h2, rfl, rfl, fun _ => .saved _⟩
  · exact ⟨_, h1, rfl, false, _, .saved P false, rfl, rfl, by rw [h2]; rfl, ⟨rfl, rfl, rfl, R.dirty⟩, h2, rfl, rfl, nofun⟩

/-- `journal_sync`: 0 when all is on the disk (`new`: that this promises the last text again), -1 when what is not synced counts no more. -/
theorem sync_did (R : Rel x P) {name} (new : Bool) (hn : new = true → Journal.Same P.s.recs P.s.file P.s.last) (h : (syncSpec O jb x name).post args m t v m') : ∃ x', Jown O m' jb x' ∧ x'.fd = x.fd ∧
    ∃ P', (P' = P ∨ Step' file P P') ∧ P'.s.now = P.s.now ∧ P'.s.disk = P.s.disk ∧ doneBy P.s.disk (O.ops x.fd t) = P.s.disk ∧ Rel x' P' ∧ (v = .Vint (ir 0) → x.dirty = true → P'.syn = P.s.recs) ∧
    (.sync true ∈ O.ops x.fd t → P'.syn = P.s.recs ∧ (new = true → P'.since = [P.s.last])) ∧ ∀ d, Seen P.s.disk (O.ops x.fd t) d → d = P.s.disk := by
  obtain ⟨-, h⟩ := h
  cases hd : x.dirty with
  | false =>
    rw [hd, ite_eq_right (by decide)] at h
    obtain ⟨rfl, h1, h2⟩ := h
    exact ⟨x, h2, rfl, P, .inl rfl, rfl, rfl, by rw [h1]; rfl, R, fun _ h => (by cases h), fun h => (by rw [h1] at h; cases h), fun d h => (by rw [h1] at h; exact h.nil)⟩
  | true =>
    rw [hd, ite_eq_left rfl] at h
    obtain ⟨ok, dirs, rfl, h1, h2⟩ := h
    have ha : doneBy P.s.disk (O.ops x.fd t) = P.s.disk := by rw [h1]; rfl
    have hm : ∀ d, Seen P.s.disk (O.ops x.fd t) d → d = P.s.disk := fun d h => by
      rw [h1] at h
      cases h with
      | here => rfl
      | next => rename_i h; exact h.nil
    cases ok with
    | true => exact ⟨_, h2, rfl, _, .inr (.sync P new (R.dirty ▸ hd) hn), rfl, rfl, ha, ⟨R.based, R.len, R.len, rfl⟩, fun _ _ => rfl, fun _ => ⟨rfl, fun h => by rw [h]; rfl⟩, hm⟩
    | false =>
      refine ⟨_, h2, rfl, _, .inr (.syncFail P), rfl, rfl, ha, ⟨rfl, R.dur, R.dur, rfl⟩, fun h => ?_, fun h => (by rw [h1] at h; simp at h), hm⟩
      have := congrArg (fun v => match v with | .Vint i => CompCert4Lean.Lib.Integers.Int.eq i (ir 0) | _ => false) h
      exact absurd this (by decide +kernel)
end

/-! ## A kill or a power loss inside a call -/

/-- Wherever a call is killed, the journal or the file gives a text no older than the last good sync or save. -/
theorem Did.kill {file ops now x'} {P : Journal.P} (h : Journal.PRun ckB ckE file P) (D : Did file P ops now x') {d : List UInt8} (hd : Seen P.s.disk ops d) :
    ∃ P', (P' = P ∨ Went file P P') ∧ P'.s.disk = d ∧ (P'.s.file ∈ P'.since ∨ ∃ g, Journal.given ckB ckE d = some (some g) ∧ g.text ∈ P'.since) := by
  obtain ⟨P', h1, rfl⟩ := D.mid d hd
  exact ⟨P', h1, rfl, Journal.kill_sync ckB_lt ckE_lt (h1.elim (fun e => e ▸ h) fun s => .step h s.1)⟩

/-- The model that knows no syncs takes the same steps, but where a sync fails, or the cut after a save fails
while the journal did not have the last change. -/
theorem step_do {file} {P P' : Journal.P} (h : Step' file P P') :
    P'.s = P.s ∨ Journal.Do ckB ckE file P.s P'.s ∨ P' = { P with s := { P.s with recs := P.syn, based := false }, dirty := false, loose := true } ∨
      (P.s.last ≠ P.s.now.text ∧ P'.s = { P.s with recs := [], based := false, file := P.s.now.text, last := P.s.now.text }) := by
  cases h with
  | edit _ p d i st hb hg hf _ => exact .inr (.inl (.edit _ p d i st hb hg hf))
  | base _ hb _ => exact .inr (.inl (.base _ hb))
  | editTorn _ p d i st q hb hg hf hq => exact .inr (.inl (.editTorn _ p d i st q hb hg hf hq))
  | editLost _ t hb hf => exact .inr (.inl (.editLost _ t hb hf))
  | baseTorn _ q b hb hq => exact .inr (.inl (.baseTorn _ q hb hq))
  | saved _ cut =>
    cases cut with
    | true => exact .inr (.inl (.saved _))
    | false =>
      by_cases hl : P.s.last = P.s.now.text
      · exact .inr (.inl (.savedUncut _ hl))
      · exact .inr (.inr (.inr ⟨hl, rfl⟩))
  | sync _ _ _ _ => exact .inl rfl
  | syncFail _ => exact .inr (.inr (.inl rfl))

#print axioms Did.kill
#print axioms step_do
#print axioms edit_did
#print axioms base_did
#print axioms saved_did
#print axioms sync_did

end Homeros.Reader
