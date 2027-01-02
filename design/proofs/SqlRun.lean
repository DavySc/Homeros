/-! # What F5 sends, and to which server

A SQL buffer's session (src/sql/sql.c: run, go, next, set, send, wake, drop, sql_key, sql_connect, sql_declare), step by step, for SQL Server.
`right` says, of any sequence of key presses, edits, answers and lost connections, however long: every text sent belongs to one F5, went to the connection that was shown
when that key was pressed, and was the next part of what that F5 asks for, each part once.  SqlSess.tla checks the same for small runs, and also that a run ends and
what it says when it is cut off.  `make follow` runs sql.c on random events and compares each step with `step`. -/

namespace Homeros.SqlRun

/-- The connection's state: db.h's DB_*. -/
inductive Srv | login | busy | ready | cancel
  deriving DecidableEq, Repr

/-- One F5.  `C`: connections; `B`: the buffer's text; `S`: the part of it to run; `T`: a text sent. -/
structure F5 (C B S T : Type) where
  to : C                     -- the connection shown at the key press
  buf : B                    -- the buffer then
  sel : S
  want : List (T × Nat)      -- its batches, each with its count
  plan : Option (T × T)      -- the plan's SET .. ON and OFF around them
  sent : List (C × T) := []  -- what went out, and where
  stop : Option Nat := none  -- Break came after this many
  done : Bool := false       -- it ended by itself

/-- The run that is on: what is left of it (the first count is of the runs left), and its plan's SET: 0 not sent, 1 ON sent, 2 OFF too. -/
structure Cur (C B S T : Type) where
  f : F5 C B S T
  rest : List (T × Nat)
  on : Nat := 0

structure St (C B S T : Type) where
  buf : B
  shown : Option C := none
  link : Option (C × Srv) := none
  ask : Option (S × B × Option (T × T)) := none   -- F5 waits for a :Declare prompt's answer
  past : List (F5 C B S T) := []
  cur : Option (Cur C B S T) := none
  early : Bool := false                           -- something was sent while the server was not ready

inductive Ev (C B S T : Type)
  | edit (b : B)                                  -- typed, or read again from disk
  | f5 (sel : S) (plan : Option (T × T)) (asks : Bool)
  | declared (asks : Bool)                        -- the prompt's answer; asks: for the next variable
  | key                                           -- any other key forgets the prompt
  | login | answer | ack                          -- the server's
  | lost
  | brk
  | connect (c : C)
  | disconnect

variable {C B S T : Type}

/-- The run is over (`end`). -/
def St.over (s : St C B S T) (d : Bool) : St C B S T :=
  match s.cur with
  | none => s
  | some c => { s with past := s.past ++ [{ c.f with done := d }], cur := none }

/-- The connection goes, and the run with it. -/
def St.drop (s : St C B S T) : St C B S T := { s.over false with link := none }

/-- `t` goes out on the connection there is; `ok`: it could be sent, else the connection is dropped. -/
def St.send (s : St C B S T) (ok : Bool) (c : Cur C B S T) (t : T) : St C B S T :=
  match s.link with
  | none => s
  | some (k, v) =>
    let s := { s with cur := some { c with f := { c.f with sent := c.f.sent ++ [(k, t)] } }, link := some (k, .busy), early := s.early || v ≠ .ready }
    if ok then s else s.drop

/-- The next text of the run, once the server is ready. -/
def St.next (s : St C B S T) (ok : Bool) : St C B S T :=
  match s.cur with
  | none => s
  | some c =>
    match c.f.plan, c.on, c.rest with
    | some (o, _), 0, _ :: _ => s.send ok { c with on := 1 } o
    | _, _, _ =>
      match c.rest.dropWhile (·.2 = 0) with
      | (t, n) :: l => s.send ok { c with rest := (t, n - 1) :: l } t
      | [] =>
        match c.f.plan, c.on with
        | some (_, o), 1 => s.send ok { c with rest := [], on := 2 } o
        | _, _ => ({ s with cur := some { c with rest := [] } } : St C B S T).over true

/-- F5, or its prompt's answer: `b` is the buffer at the key press. -/
def St.go (cut : B → S → List (T × Nat)) (s : St C B S T) (ok : Bool) (sel : S) (b : B) (plan : Option (T × T)) : St C B S T :=
  match s.cur, s.shown, cut s.buf sel with
  | none, some c, w :: ws =>
    let s := { s with cur := some { f := { to := c, buf := b, sel, want := w :: ws, plan }, rest := w :: ws } }
    match s.link with
    | none => if ok then { s with link := some (c, .login) } else s.drop
    | some _ => s.next ok
  | _, _, _ => s

/-- `same b b' sel`: the part `sel` holds the same text in both. -/
def step (cut : B → S → List (T × Nat)) (same : B → B → S → Bool) (s : St C B S T) (ok : Bool) : Ev C B S T → St C B S T
  | .edit b => { s with buf := b }
  | .f5 sel plan asks => if asks then (if s.cur.isNone then { s with ask := some (sel, s.buf, plan) } else s) else ({ s with ask := none } : St C B S T).go cut ok sel s.buf plan
  | .declared asks =>
    match s.ask with
    | some (sel, b, plan) => if same s.buf b sel then if asks then s else ({ s with ask := none } : St C B S T).go cut ok sel b plan else { s with ask := none }
    | none => s
  | .key => { s with ask := none }
  | .login => match s.link with
    | some (c, .login) => ({ s with link := some (c, .ready) } : St C B S T).next ok
    | _ => s
  | .answer => match s.link with
    | some (c, .busy) => ({ s with link := some (c, .ready) } : St C B S T).next ok
    | _ => s
  | .ack => match s.link with
    | some (c, .cancel) => ({ s with link := some (c, .ready), cur := s.cur.map fun r => { r with rest := [] } } : St C B S T).next ok
    | _ => s
  | .lost => s.drop
  | .brk => match s.cur, s.link with
    | some r, some (c, .busy) => if ok then { s with link := some (c, .cancel), cur := some { r with f := { r.f with stop := some r.f.sent.length } } } else s.drop
    | some _, some (_, .cancel) => s
    | some _, _ => s.drop
    | none, _ => s
  | .connect c => { s.drop with shown := some c, ask := none }
  | .disconnect => s.drop

/-! ## What is right -/

/-- Each batch as often as its count says. -/
def all (w : List (T × Nat)) : List T := w.flatMap fun x => List.replicate x.2 x.1

/-- The texts sent for `f`: of the batches the first so many, the plan's SETs around them. -/
def Parts (f : F5 C B S T) (d : List T) : Prop := ∃ k, match f.plan with
  | none => d = (all f.want).take k
  | some (o, x) => d = [] ∨ d = o :: (all f.want).take k ∨ d = o :: (all f.want).take k ++ [x]

/-- All of them. -/
def Whole (f : F5 C B S T) (d : List T) : Prop := match f.plan with
  | none => d = all f.want
  | some (o, x) => d = o :: all f.want ++ [x]

structure Right (cut : B → S → List (T × Nat)) (same : B → B → S → Bool) (f : F5 C B S T) : Prop where
  /-- to the connection shown at the key press -/
  to : ∀ x ∈ f.sent, x.1 = f.to
  /-- the batches of the text as it stood then -/
  text : ∃ b, (b = f.buf ∨ same b f.buf f.sel) ∧ f.want = cut b f.sel
  /-- in order, each once, and nothing else -/
  parts : Parts f (f.sent.map (·.2))
  /-- ended by itself, and nobody pressed Break: all of them -/
  whole : f.done = true → f.stop = none → Whole f (f.sent.map (·.2))
  /-- after Break nothing, but for the plan's OFF -/
  stopped : ∀ n, f.stop = some n → f.sent.length ≤ n ∨ ∃ o x, f.plan = some (o, x) ∧ (f.sent.drop n).map (·.2) = [x]

/-! ## And it is so -/

theorem all_cons (x : T × Nat) (w : List (T × Nat)) : all (x :: w) = List.replicate x.2 x.1 ++ all w := by simp [all]
theorem all_drop (w : List (T × Nat)) : all (w.dropWhile (·.2 = 0)) = all w := by
  induction w with
  | nil => rfl
  | cons x w ih =>
    rw [List.dropWhile_cons]; split
    · rename_i h; have h : x.2 = 0 := by simpa using h
      rw [ih, all_cons, h]; rfl
    · rfl

/-- `d` of the batches went out: what is left is the rest, or Break came and nothing is. -/
def Left (c : Cur C B S T) (d : List T) : Prop := d ++ all c.rest = all c.f.want ∨ (c.f.stop ≠ none ∧ c.rest = [] ∧ ∃ k, d = (all c.f.want).take k)

structure CurOk (cut : B → S → List (T × Nat)) (same : B → B → S → Bool) (c : Cur C B S T) (v : Srv) : Prop where
  to : ∀ x ∈ c.f.sent, x.1 = c.f.to
  text : ∃ b, (b = c.f.buf ∨ same b c.f.buf c.f.sel) ∧ c.f.want = cut b c.f.sel
  parts : match c.f.plan with
    | none => Left c (c.f.sent.map (·.2))
    | some (o, x) => (c.on = 0 ∧ c.f.sent = [] ∧ (c.rest = [] → c.f.stop ≠ none) ∧ Left c []) ∨ (c.on = 1 ∧ ∃ d, c.f.sent.map (·.2) = o :: d ∧ Left c d) ∨
        (c.on = 2 ∧ c.rest = [] ∧ ∃ d, c.f.sent.map (·.2) = o :: d ++ [x] ∧ Left c d)
  stop : ∀ n, c.f.stop = some n → (c.f.sent.length = n ∧ (v = .cancel ∨ c.rest = [])) ∨ (c.on = 2 ∧ c.rest = [] ∧ v ≠ .cancel ∧ ∃ o x, c.f.plan = some (o, x) ∧ (c.f.sent.drop n).map (·.2) = [x])
  brk : v = .cancel → c.f.stop ≠ none
  done : c.f.done = false

theorem Left.take {c : Cur C B S T} {d : List T} (h : Left c d) : ∃ k, d = (all c.f.want).take k := by
  rcases h with h | ⟨_, _, h⟩
  · exact ⟨d.length, by rw [← h]; simp⟩
  · exact h

theorem CurOk.right {cut : B → S → List (T × Nat)} {same : B → B → S → Bool} {c : Cur C B S T} {v : Srv} (h : CurOk cut same c v) (d : Bool) (hd : d = true → c.f.stop = none → Whole c.f (c.f.sent.map (·.2))) :
    Right cut same { c.f with done := d } where
  to := h.to
  text := h.text
  whole := hd
  stopped n hn := by
    rcases h.stop n hn with ⟨h, _⟩ | ⟨_, _, _, h⟩
    · exact .inl (Nat.le_of_eq h)
    · exact .inr h
  parts := by
    have hp := h.parts
    show Parts c.f _
    unfold Parts
    split at hp <;> rename_i e <;> dsimp only
    · exact hp.take
    · rcases hp with ⟨_, h, _⟩ | ⟨_, d, h, h'⟩ | ⟨_, _, d, h, h'⟩
      · exact ⟨0, .inl (by rw [h]; rfl)⟩
      · obtain ⟨k, hk⟩ := h'.take; exact ⟨k, .inr (.inl (by rw [h, hk]))⟩
      · obtain ⟨k, hk⟩ := h'.take; exact ⟨k, .inr (.inr (by rw [h, hk]))⟩

structure Inv (cut : B → S → List (T × Nat)) (same : B → B → S → Bool) (s : St C B S T) : Prop where
  past : ∀ f ∈ s.past, Right cut same f
  early : s.early = false
  link : ∀ c v, s.link = some (c, v) → s.shown = some c
  idle : s.cur = none → ∀ c v, s.link = some (c, v) → v = .ready
  cur : ∀ r, s.cur = some r → ∃ v, s.link = some (r.f.to, v) ∧ CurOk cut same r v

variable {cut : B → S → List (T × Nat)} {same : B → B → S → Bool} {s : St C B S T}

/-- The run ends, and the connection stays (then it is ready) or goes. -/
theorem Inv.ends (h : Inv cut same s) {r : Cur C B S T} {v : Srv} (hc : CurOk cut same r v) (d : Bool) (hd : d = true → r.f.stop = none → Whole r.f (r.f.sent.map (·.2)))
    {l : Option (C × Srv)} (hl : l = none ∨ (l = s.link ∧ ∀ c v, l = some (c, v) → v = .ready)) :
    Inv cut same { s with past := s.past ++ [{ r.f with done := d }], cur := none, link := l } where
  past f hf := by
    rcases List.mem_append.1 hf with hf | hf
    · exact h.past f hf
    · rw [List.mem_singleton.1 hf]; exact hc.right d hd
  early := h.early
  link c v e := by
    rcases hl with rfl | ⟨rfl, _⟩
    · cases e
    · exact h.link c v e
  idle _ c v e := by
    rcases hl with rfl | ⟨_, hl⟩
    · cases e
    · exact hl c v e
  cur r e := nomatch e

theorem Inv.drop (h : Inv cut same s) : Inv cut same s.drop := by
  unfold St.drop St.over
  split
  · rename_i e; exact { past := h.past, early := h.early, link := nofun, idle := fun _ => nofun, cur := fun r e' => by rw [e] at e'; cases e' }
  · rename_i c e; obtain ⟨v, -, hc⟩ := h.cur c e
    exact h.ends hc false nofun (.inl rfl)

theorem drop_shown (s : St C B S T) : s.drop.shown = s.shown ∧ s.drop.link = none ∧ s.drop.cur = none := by
  unfold St.drop St.over; split <;> simp_all

/-- A text goes out, the server being ready. -/
theorem Inv.send (h : Inv cut same s) {r r' : Cur C B S T} {t : T} (ok : Bool) (hl : s.link = some (r.f.to, .ready)) (e : r'.f = r.f)
    (hc : CurOk cut same { r' with f := { r.f with sent := r.f.sent ++ [(r.f.to, t)] } } .busy) : Inv cut same (s.send ok r' t) := by
  have key : Inv cut same { s with cur := some { r' with f := { r'.f with sent := r'.f.sent ++ [(r.f.to, t)] } }, link := some (r.f.to, .busy), early := s.early || (Srv.ready ≠ .ready) } := {
    past := h.past
    early := by simp [h.early]
    link := fun c v q => by cases q; exact h.link _ _ hl
    idle := nofun
    cur := fun q hq => by cases hq; exact ⟨.busy, by rw [e], by rw [e]; exact hc⟩ }
  unfold St.send
  simp only [hl]
  cases ok
  · exact key.drop
  · exact key

theorem Inv.next (h : Inv cut same s) (ok : Bool) (hl : ∀ c v, s.link = some (c, v) → v = .ready) : Inv cut same (s.next ok) := by
  unfold St.next
  split
  · exact h
  rename_i c e
  obtain ⟨v, hv, hc⟩ := h.cur c e
  obtain rfl := hl _ _ hv
  have hto : ∀ t, ∀ x ∈ c.f.sent ++ [(c.f.to, t)], x.1 = c.f.to := fun t x hx => (List.mem_append.1 hx).elim (hc.to x) fun hx => by rw [List.mem_singleton.1 hx]
  have hp := hc.parts
  -- Break came: nothing but OFF is left
  have hs : c.rest ≠ [] → c.f.stop = none := fun hr => by
    cases hq : c.f.stop with
    | none => rfl
    | some n => rcases hc.stop n hq with ⟨_, h | h⟩ | ⟨_, h, _⟩; cases h; exact (hr h).elim; exact (hr h).elim
  split
  · rename_i o x w ws ep e0 er
    have hn := hs (by rw [er]; exact List.cons_ne_nil _ _)
    simp only [ep, e0] at hp
    rcases hp with ⟨-, h0, -, hL⟩ | ⟨h1, -⟩ | ⟨h1, -⟩; rotate_left; cases h1; cases h1
    refine h.send ok hv rfl { to := hto o, text := hc.text, done := hc.done, brk := nofun, parts := ?_, stop := fun n hq => by rw [hn] at hq; cases hq }
    simp only [ep]
    exact .inr (.inl ⟨trivial, [], by rw [h0]; rfl, hL⟩)
  · rename_i hno
    have hall := all_drop c.rest
    split
    · rename_i t n l er
      have hne : c.rest ≠ [] := fun h => by rw [h] at er; cases er
      have hn := hs hne
      have hn0 : n ≠ 0 := by
        intro h0; subst h0
        have := List.head?_dropWhile_not (p := fun x : T × Nat => decide (x.2 = 0)) c.rest
        rw [er] at this; simp at this
      have hL : ∀ d, Left c d → Left { c with rest := (t, n - 1) :: l, f := { c.f with sent := c.f.sent ++ [(c.f.to, t)] } } (d ++ [t]) := fun d hd => by
        rcases hd with hd | ⟨hd, _⟩
        · refine .inl ?_
          rw [← hall, er, all_cons] at hd
          show d ++ [t] ++ all ((t, n - 1) :: l) = _
          rw [all_cons, ← hd]
          obtain ⟨k, rfl⟩ : ∃ k, n = k + 1 := ⟨n - 1, by omega⟩
          simp [List.replicate_succ]
        · exact (hd hn).elim
      refine h.send ok hv rfl { to := hto t, text := hc.text, done := hc.done, brk := nofun, parts := ?_, stop := fun n hq => by rw [hn] at hq; cases hq }
      cases ep : c.f.plan with
      | none => simp only [ep] at hp ⊢; rw [List.map_append]; exact hL _ hp
      | some p =>
        obtain ⟨o, x⟩ := p
        simp only [ep] at hp ⊢
        rcases hp with ⟨h0, -⟩ | ⟨h1, d, hd, hd'⟩ | ⟨-, h2, -⟩
        · exfalso
          obtain ⟨w, ws, hw⟩ := List.exists_cons_of_ne_nil hne
          exact hno o x w ws ep h0 hw
        · exact .inr (.inl ⟨h1, d ++ [t], by rw [List.map_append, hd]; rfl, hL _ hd'⟩)
        · exact (hne h2).elim
    · rename_i er
      have h0 : all c.rest = [] := by rw [← hall, er]; rfl
      have hL : ∀ d, Left c d → (c.f.stop = none → d = all c.f.want) ∧ ((d ++ all [] = all c.f.want) ∨ (c.f.stop ≠ none ∧ ∃ k, d = (all c.f.want).take k)) := fun d hd => by
        rcases hd with hd | ⟨hd, _, h⟩
        · rw [h0, List.append_nil] at hd; exact ⟨fun _ => hd, .inl (by rw [← hd]; simp [all])⟩
        · exact ⟨fun h' => (hd h').elim, .inr ⟨hd, h⟩⟩
      split
      · rename_i q o ep e1
        simp only [ep, e1] at hp
        rcases hp with ⟨h1, -⟩ | ⟨-, d, hd, hd'⟩ | ⟨h1, -⟩
        · cases h1
        · refine h.send ok hv rfl { to := hto o, text := hc.text, done := hc.done, brk := nofun, parts := ?_, stop := fun n hn => ?_ }
          · simp only [ep]
            refine .inr (.inr ⟨trivial, trivial, d, by rw [List.map_append, hd]; rfl, ?_⟩)
            exact (hL d hd').2.imp id fun h => ⟨h.1, rfl, h.2⟩
          · rcases hc.stop n hn with ⟨h1, -⟩ | ⟨h1, -⟩
            · exact .inr ⟨rfl, rfl, nofun, q, o, ep, by rw [← h1]; simp⟩
            · rw [e1] at h1; cases h1
        · cases h1
      · rename_i hno'
        refine h.ends (r := { c with rest := [] }) (v := .ready) ⟨hc.to, hc.text, ?_, fun n hn => (hc.stop n hn).imp (fun h => ⟨h.1, .inr rfl⟩) fun h => ⟨h.1, rfl, h.2.2⟩, nofun, hc.done⟩ true ?_ (.inr ⟨rfl, hl⟩)
        · have lf : ∀ d, Left c d → Left { c with rest := [] } d := fun d hd => (hL d hd).2.imp id fun h => ⟨h.1, rfl, h.2⟩
          cases ep : c.f.plan with
          | none => simp only [ep] at hp ⊢; exact lf _ hp
          | some p =>
            simp only [ep] at hp ⊢
            rcases hp with ⟨h1, h2, h3, h4⟩ | ⟨h1, -⟩ | ⟨h1, h2, d, h3, h4⟩
            · refine .inl ⟨h1, h2, fun _ => h3 ?_, lf _ h4⟩
              cases hr : c.rest with
              | nil => rfl
              | cons w ws => exact (hno p.1 p.2 w ws ep h1 hr).elim
            · exact (hno' p.1 p.2 ep h1).elim
            · exact .inr (.inr ⟨h1, trivial, d, h3, lf _ h4⟩)
        · intro _ hs0
          show Whole c.f _
          unfold Whole
          cases ep : c.f.plan with
          | none => simp only [ep] at hp ⊢; exact (hL _ hp).1 hs0
          | some p =>
            simp only [ep] at hp ⊢
            rcases hp with ⟨h1, h2, h3, h4⟩ | ⟨h1, -⟩ | ⟨h1, h2, d, h3, h4⟩
            · exfalso
              cases hr : c.rest with
              | nil => exact h3 hr hs0
              | cons w ws => exact hno p.1 p.2 w ws ep h1 hr
            · exact (hno' p.1 p.2 ep h1).elim
            · rw [h3, (hL d h4).1 hs0]

theorem Inv.go (h : Inv cut same s) (ok : Bool) {sel : S} {b : B} {plan : Option (T × T)} (hb : s.buf = b ∨ same s.buf b sel) : Inv cut same (s.go cut ok sel b plan) := by
  unfold St.go
  split
  · rename_i c w ws e1 e2 e3
    have hc : ∀ v, v ≠ .cancel → CurOk cut same ({ f := { to := c, buf := b, sel, want := w :: ws, plan }, rest := w :: ws } : Cur C B S T) v := fun v hv => {
      brk := fun h => (hv h).elim
      to := nofun, text := ⟨s.buf, hb, e3.symm⟩, done := rfl, stop := nofun
      parts := by
        cases plan with
        | none => exact .inl rfl
        | some p => exact .inl ⟨rfl, rfl, nofun, .inl rfl⟩ }
    dsimp only
    rcases el : s.link with _ | ⟨c', v⟩
    · have key : Inv cut same { s with cur := some { f := { to := c, buf := b, sel, want := w :: ws, plan }, rest := w :: ws }, link := some (c, .login) } := {
        past := h.past, early := h.early, link := fun c' v q => by cases q; exact e2, idle := nofun
        cur := fun r q => by cases q; exact ⟨.login, rfl, hc _ nofun⟩ }
      cases ok
      · have := key.drop
        exact (by simpa [St.drop, St.over] using this)
      · exact key
    · obtain rfl := h.idle e1 c' v el
      obtain rfl : c' = c := by have := h.link _ _ el; rw [e2] at this; cases this; rfl
      exact Inv.next (s := { s with cur := some { f := { to := c', buf := b, sel, want := w :: ws, plan }, rest := w :: ws }, link := some (c', .ready) })
        { past := h.past, early := h.early, link := (fun c v q => by cases q; exact e2), idle := nofun, cur := (fun r q => by cases q; exact ⟨.ready, rfl, hc _ nofun⟩) } ok fun c v q => by cases q; rfl
  · exact h

/-- The prompt waits with the buffer as it was. -/
theorem Inv.ask (h : Inv cut same s) (a) : Inv cut same { s with ask := a } := ⟨h.past, h.early, h.link, h.idle, h.cur⟩

theorem Inv.step (h : Inv cut same s) (ok : Bool) (e : Ev C B S T) : Inv cut same (step cut same s ok e) := by
  -- the server's answer, whose state was `v`
  have ready : ∀ {c v} (_ : s.link = some (c, v)) (f : Cur C B S T → Cur C B S T) (_ : ∀ r, CurOk cut same r v → CurOk cut same (f r) .ready) (_ : ∀ r, (f r).f.to = r.f.to),
      Inv cut same (({ s with link := some (c, .ready), cur := s.cur.map f } : St C B S T).next ok) := fun {c v} hl f hf ht =>
    Inv.next (s := { s with link := some (c, .ready), cur := s.cur.map f }) {
      past := h.past
      early := h.early
      link := fun c' v' q => by cases q; exact h.link _ _ hl
      idle := fun _ c' v' q => by cases q; rfl
      cur := fun r q => by
        cases hr : s.cur with
        | none => have q : s.cur.map f = _ := q; rw [hr] at q; cases q
        | some r' =>
          have q : s.cur.map f = _ := q
          rw [hr] at q; cases q
          obtain ⟨v', hv', hc⟩ := h.cur r' hr
          rw [hl] at hv'; cases hv'
          exact ⟨.ready, by rw [ht], hf _ hc⟩ } ok fun c' v' q => by cases q; rfl
  have calm : ∀ {c v} (_ : s.link = some (c, v)) (_ : v ≠ .cancel), Inv cut same (({ s with link := some (c, .ready) } : St C B S T).next ok) := fun {c v} hl hv => by
    have := ready hl id (fun r hc => ⟨hc.to, hc.text, hc.parts, fun n hn => (hc.stop n hn).imp (fun q => ⟨q.1, q.2.elim (fun q => (hv q).elim) .inr⟩) fun q => ⟨q.1, q.2.1, nofun, q.2.2.2⟩, nofun, hc.done⟩) fun _ => rfl
    simpa using this
  cases e with
  | edit b => exact ⟨h.past, h.early, h.link, h.idle, h.cur⟩
  | f5 sel plan asks =>
    show Inv _ _ (if asks then _ else _)
    split
    · split
      · exact h.ask _
      · exact h
    · exact (h.ask none).go ok (.inl rfl)
  | declared asks =>
    simp only [SqlRun.step]
    split
    · split
      · split
        · exact h
        exact (h.ask none).go ok (.inr (by assumption))
      · exact h.ask none
    · exact h
  | key => exact h.ask none
  | login =>
    simp only [SqlRun.step]; split
    · rename_i hl; exact calm hl (by decide)
    · exact h
  | answer =>
    simp only [SqlRun.step]; split
    · rename_i hl; exact calm hl (by decide)
    · exact h
  | ack =>
    simp only [SqlRun.step]; split
    · rename_i c hl
      refine ready hl _ (fun r hc => ?_) fun _ => rfl
      have hb := hc.brk rfl
      have lf : ∀ d, Left r d → Left { r with rest := [] } d := fun d hd => .inr ⟨hb, rfl, hd.take⟩
      refine ⟨hc.to, hc.text, ?_, fun n hn => (hc.stop n hn).imp (fun q => ⟨q.1, .inr rfl⟩) fun q => ⟨q.1, rfl, nofun, q.2.2.2⟩, nofun, hc.done⟩
      have hp := hc.parts
      cases ep : r.f.plan with
      | none => simp only [ep] at hp ⊢; exact lf _ hp
      | some p =>
        simp only [ep] at hp ⊢
        exact hp.imp (fun q => ⟨q.1, q.2.1, fun _ => hb, lf _ q.2.2.2⟩) (.imp (fun ⟨q, d, q', hd⟩ => ⟨q, d, q', lf d hd⟩) fun ⟨q, _, d, q', hd⟩ => ⟨q, trivial, d, q', lf d hd⟩)
    · exact h
  | lost => exact h.drop
  | brk =>
    simp only [SqlRun.step]; split
    · rename_i r c er el
      split
      · obtain ⟨v, hv, hc⟩ := h.cur r er
        rw [el] at hv; cases hv
        have lf : ∀ d, Left r d → Left { r with f := { r.f with stop := some r.f.sent.length } } d := fun d hd => hd.imp id fun q => ⟨nofun, q.2⟩
        have hc' : CurOk cut same { r with f := { r.f with stop := some r.f.sent.length } } .cancel := by
          refine ⟨hc.to, hc.text, ?_, fun n hn => by cases hn; exact .inl ⟨rfl, .inl rfl⟩, fun _ => nofun, hc.done⟩
          have hp := hc.parts
          cases ep : r.f.plan with
          | none => simp only [ep] at hp ⊢; exact lf _ hp
          | some p =>
            simp only [ep] at hp ⊢
            exact hp.imp (fun q => ⟨q.1, q.2.1, fun _ => nofun, lf _ q.2.2.2⟩) (.imp (fun ⟨q, d, q', hd⟩ => ⟨q, d, q', lf d hd⟩) fun ⟨q, q1, d, q', hd⟩ => ⟨q, q1, d, q', lf d hd⟩)
        exact { past := h.past, early := h.early, link := (fun c v q => by cases q; exact h.link _ _ el), idle := nofun, cur := fun q hq => by cases hq; exact ⟨.cancel, rfl, hc'⟩ }
      · exact h.drop
    · exact h
    · exact h.drop
    · exact h
  | connect c =>
    have hd := h.drop
    obtain ⟨_, h2, h3⟩ := drop_shown s
    exact { past := hd.past, early := hd.early, link := fun c v q => (nomatch h2.symm.trans q), idle := fun _ c v q => (nomatch h2.symm.trans q)
            cur := fun r q => (nomatch h3.symm.trans q) }
  | disconnect => exact h.drop

/-- Whatever happens, `ok` saying what could be sent or dialled. -/
def run (cut : B → S → List (T × Nat)) (same : B → B → S → Bool) (b : B) (es : List (Bool × Ev C B S T)) : St C B S T := es.foldl (fun s e => step cut same s e.1 e.2) { buf := b }

/-- All the F5s, the one that runs last. -/
def St.f5s (s : St C B S T) : List (F5 C B S T) := s.past ++ (s.cur.map (·.f)).toList

/-- **Order and server.**  For any sequence of events: all that was sent is what its F5s sent, one F5 after the other (`St.send` is all that sends, and only for the run that is on);
each of them is `Right`; and nothing was sent while the server was not ready. -/
theorem right (b : B) (es : List (Bool × Ev C B S T)) : (run cut same b es).early = false ∧ ∀ f ∈ (run cut same b es).f5s, Right cut same f := by
  have h : ∀ (es : List (Bool × Ev C B S T)) (s : St C B S T), Inv cut same s → Inv cut same (es.foldl (fun s e => step cut same s e.1 e.2) s) := fun es => by
    induction es with
    | nil => exact fun _ h => h
    | cons e es ih => exact fun s h => ih _ (h.step e.1 e.2)
  have h := h es { buf := b } ⟨nofun, rfl, nofun, fun _ => nofun, nofun⟩
  refine ⟨h.early, fun f hf => ?_⟩
  rcases List.mem_append.1 hf with hf | hf
  · exact h.past f hf
  · cases hc : (run cut same b es).cur with
    | none => rw [hc] at hf; cases hf
    | some r =>
      rw [hc] at hf; obtain rfl := List.mem_singleton.1 hf
      obtain ⟨v, -, h'⟩ := h.cur r hc
      have := h'.right false nofun
      rwa [show ({ r.f with done := false } : F5 C B S T) = r.f by rw [← h'.done]] at this

#print axioms right

end Homeros.SqlRun
