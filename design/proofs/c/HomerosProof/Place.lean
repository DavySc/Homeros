import HomerosProof.Swap

/-! # Saving in place: save_in_place of src/file/file.c

Where a swap would break the file (hard links, no temp to be made in the folder, an owner that cannot be kept) the C writes over the
file itself, with a durable copy of it made first.  Proved: `backed`, from the first byte written until the file is whole again the
copy is there; `unhurt`, at every other moment the name holds a text somebody put there whole; both also after a power cut.
Another program that writes after the last check is not guarded against (`quiet`), nor `:w!` when no copy can be made (`Bare`). -/

namespace Homeros.Disk.Place

set_option linter.unusedSectionVars false

variable {N Id : Type} [DecidableEq N] [Sized Id]

/-- The copy: its name, its file, and whether nobody wrote while it was made. -/
structure Bak (N : Type) where
  b : N
  j : Nat
  g : Bool

inductive Pc (N Id : Type)
  | start
  | opened (i : Nat)
  | held (i : Nat) (y : Id)                                -- its identity is acceptable
  | copy (i : Nat) (y : Id) (b : N) (j k : Nat) (r : Bytes)   -- k bytes copied, r read and to be written
  | ended (i : Nat) (y : Id) (b : N) (j : Nat)
  | copied (i : Nat) (y : Id) (b : N) (j : Nat)            -- durable
  | named (i : Nat) (y : Id) (b : N) (j : Nat)            -- its name too
  | scrap (r : Res) (b : N)
  | fill (i : Nat) (y : Id) (k : Option (Bak N)) (n : Nat)
  | trimmed (i : Nat) (y : Id) (k : Option (Bak N))
  | firm (i : Nat) (y : Id) (k : Option (Bak N))
  | clean (i : Nat) (x : Id) (k : Bak N)
  | done (i : Nat) (x : Id)
  | torn (i : Nat)                                         -- failed, and no copy (`:w!`)
  | undo (i : Nat) (y : Id) (k : Bak N)
  | back (i : Nat) (y : Id) (k : Bak N) (n : Nat) (r : Bytes)
  | level (i : Nat) (y : Id) (k : Bak N)
  | short (i : Nat) (y : Id) (k : Bak N)
  | mended (i : Nat) (y : Id) (k : Bak N)
  | stuck (i : Nat) (y : Id) (k : Bak N)                   -- failed, and the copy is kept
  | same (i : Nat)                                         -- failed, and the file is as it was
  | stop (r : Res)                                         -- nothing written

/-- After a failure. -/
def fell (i : Nat) (y : Id) : Option (Bak N) → Pc N Id
  | none => .torn i
  | some k => .undo i y k

section
variable (path : N) (new : Bytes) (seen : Option Id) (force : Prop)

inductive Go : Pc N Id → Act N Id → Pc N Id → Prop
  | noopen : Go .start (.openf path none) (.stop .err)
  | openf {i} : Go .start (.openf path (some i)) (.opened i)
  | nostat {i} : Go (.opened i) (.fstat i none) (.stop .err)
  | held {i y} : Fine seen force (some y) → Go (.opened i) (.fstat i (some y)) (.held i y)
  | other {i y} : ¬ Fine seen force (some y) → Go (.opened i) (.fstat i (some y)) (.stop .changed)
  | make {i y b j} : b ≠ path → Go (.held i y) (.make b (some j)) (.copy i y b j 0 [])
  | again {i y b} : Go (.held i y) (.make b none) (.held i y)
  | nomake {i y b} : Go (.held i y) (.make b none) (.stop .err)
  | bare {i y b} : force → Go (.held i y) (.make b none) (.fill i y none 0)
  | read {i y b j k s} : s ≠ [] → Go (.copy i y b j k []) (.rd i k s) (.copy i y b j k s)
  | wrote {i y b j k r s} : s <+: r → Go (.copy i y b j k r) (.wr j k s) (.copy i y b j (k + s.length) (r.drop s.length))
  | ended {i y b j k} : Go (.copy i y b j k []) (.rd i k []) (.ended i y b j)
  | nocopy {i y b j k r} : Go (.copy i y b j k r) .fail (.scrap .err b)
  | copied {i y b j} : Go (.ended i y b j) (.sync j) (.copied i y b j)
  | nosync {i y b j} : Go (.ended i y b j) .fail (.scrap .err b)
  | named {i y b j} : Go (.copied i y b j) (.syncdir b) (.named i y b j)
  | noname {i y b j} : Go (.copied i y b j) .fail (.scrap .err b)
  | nocheck {i y b j} : Go (.named i y b j) (.check i none) (.scrap .err b)
  | check {i y b j} : Go (.named i y b j) (.check i (some y)) (.fill i y (some ⟨b, j, true⟩) 0)
  | mixed {i y b j z} : z ≠ y → force → Go (.named i y b j) (.check i (some z)) (.fill i y (some ⟨b, j, false⟩) 0)
  | changed {i y b j z} : z ≠ y → ¬ force → Go (.named i y b j) (.check i (some z)) (.scrap .changed b)
  | scrap {r b} : Go (.scrap r b) (.del b) (.stop r)
  | noscrap {r b} : Go (.scrap r b) .fail (.stop r)
  | fill {i y k n s} : s <+: new.drop n → Go (.fill i y k n) (.wr i n s) (.fill i y k (n + s.length))
  | trim {i y k n} : new.length ≤ n → Go (.fill i y k n) (.cut i new.length) (.trimmed i y k)
  | firm {i y k} : Go (.trimmed i y k) (.sync i) (.firm i y k)
  | ident {i y x k} : Go (.firm i y (some k)) (.fstat i (some x)) (.clean i x k)
  | ident0 {i y x} : Go (.firm i y none) (.fstat i (some x)) (.done i x)
  | clean {i x k} : Go (.clean i x k) (.del k.b) (.done i x)
  | noclean {i x k} : Go (.clean i x k) .fail (.done i x)
  | nofill {i y k n} : Go (.fill i y k n) .fail (fell i y k)
  | nofirm {i y k} : Go (.trimmed i y k) .fail (fell i y k)
  | noident {i y k} : Go (.firm i y k) (.fstat i none) (fell i y k)
  | undo {i y k j} : Go (.undo i y k) (.openf k.b (some j)) (.back i y { k with j := j } 0 [])   -- whatever has the name
  | noundo {i y k} : Go (.undo i y k) (.openf k.b none) (.stuck i y k)
  | reread {i y k n s} : s ≠ [] → Go (.back i y k n []) (.rd k.j n s) (.back i y k n s)
  | rewrote {i y k n r s} : s <+: r → Go (.back i y k n r) (.wr i n s) (.back i y k (n + s.length) (r.drop s.length))
  | level {i y k n} : Go (.back i y k n []) (.rd k.j n []) (.level i y k)
  | short {i y k} : Go (.level i y k) (.cut i (Sized.size y)) (.short i y k)
  | mended {i y k} : Go (.short i y k) (.sync i) (.mended i y k)
  | noback {i y k n r} : Go (.back i y k n r) .fail (.stuck i y k)
  | nolevel {i y k} : Go (.level i y k) .fail (.stuck i y k)
  | noshort {i y k} : Go (.short i y k) .fail (.stuck i y k)
  | same {i y k} : Go (.mended i y k) (.del k.b) (.same i)
  | nosame {i y k} : Go (.mended i y k) .fail (.same i)

inductive Runs : Pc N Id → W N Id → Prop
  | start {w} : Disk.Runs path new seen force .place w → Runs .start w   -- file_save comes here
  | go {p p' a w w'} : Runs p w → Go path new seen force p a p' → Does path w a w' → Runs p' w'
  | other {p w w'} : Runs p w → Other path w w' → Runs p w'
end

/-! ## What stays true -/

/-- The file we opened had identity `y` and the bytes `D`, and has them while its identity is `y`. -/
structure Src (w : W N Id) (i : Nat) (y : Id) (D : Bytes) : Prop where
  made : i < w.made
  used : y ∈ w.used
  size : Sized.size y = D.length
  same : (w.ino i).id = y → (w.ino i).data = D
  vers : some D ∈ w.vers

variable {path : N} {new : Bytes} {seen : Option Id} {force : Prop} {w w' : W N Id} {i j n : Nat} {y x : Id} {D : Bytes} {k : Bak N} {bk : Option (Bak N)} {t : N} {z : Ino Id}

theorem Src.other (h : Src w i y D) (d : Other path w w') : Src w' i y D := by
  obtain ⟨h1, h2, h3, h4, h5⟩ := h
  cases d
  case write j s x c hj hx _ =>
    refine ⟨h1, .tail _ h2, h3, fun e => ?_, .tail _ h5⟩
    have e : (upd w.ino j ⟨s, x, c⟩ i).id = y := e
    show (upd w.ino j ⟨s, x, c⟩ i).data = D
    by_cases q : i = j
    · subst q; rw [upd_same] at e; exact absurd (by rw [show x = y from e]; exact h2) hx
    · rw [upd_ne _ _ q] at e ⊢; exact h4 e
  case put s x c hx _ =>
    refine ⟨Nat.lt_succ_of_lt h1, .tail _ h2, h3, fun e => ?_, .tail _ h5⟩
    have e : (upd w.ino w.made ⟨s, x, c⟩ i).id = y := e
    show (upd w.ino w.made ⟨s, x, c⟩ i).data = D
    rw [upd_ne _ _ (Nat.ne_of_lt h1)] at e ⊢; exact h4 e
  case remove => exact ⟨h1, h2, h3, h4, .tail _ h5⟩

theorem Src.set (h : Src w i y D) (hij : i ≠ j) : Src (w.set j z) i y D :=
  ⟨h.made, .tail _ h.used, h.size, by show (upd w.ino j z i).id = y → (upd w.ino j z i).data = D; rw [upd_ne _ _ hij]; exact h.same, h.vers⟩

theorem Src.quiet {q : Bool} (h : Src w i y D) : Src { w with quiet := q } i y D := ⟨h.made, h.used, h.size, h.same, h.vers⟩

/-- The copy as it is while the file is written; `D`: what the file held. -/
structure Copy (path : N) (w : W N Id) (i : Nat) (D : Bytes) (k : Bak N) : Prop where
  ne : i ≠ k.j
  file : ∃ z, Mine path w k.b k.j z ∧ z.cold = true ∧ (k.g = true → z.data = D)
  sync : w.was k.b = []

theorem Copy.set (h : Copy path w i D k) : Copy path (w.set i z) i D k := by
  obtain ⟨h1, ⟨z', h2, h3⟩, h4⟩ := h
  exact ⟨h1, ⟨z', ⟨⟨h2.ne, h2.at_, (upd_ne _ _ h1.symm).trans h2.is_, h2.off, h2.made⟩, h2.hid, h2.ours⟩, h3⟩, h4⟩

theorem _root_.Homeros.Disk.Other.was (d : Other path w w') (h : t ≠ path) : w'.was t = w.was t := by cases d <;> first | rfl | exact upd_ne _ _ h

theorem Copy.other (h : Copy path w i D k) (d : Other path w w') : Copy path w' i D k := by
  obtain ⟨h1, ⟨z', h2, h3⟩, h4⟩ := h
  exact ⟨h1, ⟨z', d.mine h2, h3⟩, (d.was h2.ne).trans h4⟩

/-- While the file is not whole. -/
structure Hurt (path : N) (force : Prop) (w : W N Id) (i : Nat) (y : Id) (bk : Option (Bak N)) (D : Bytes) : Prop where
  sane : w.Sane
  but : ∀ e, w.may path e → e = some i ∨ e.map (fun i => (w.ino i).data) ∈ w.vers
  made : i < w.made
  size : Sized.size y = D.length
  vers : some D ∈ w.vers
  copy : ∀ k, bk = some k → Copy path w i D k
  bare : (bk = none ∨ ∃ k, bk = some k ∧ k.g = false) → force

theorem Hurt.other (h : Hurt path force w i y bk D) (d : Other path w w') : Hurt path force w' i y bk D := by
  refine ⟨d.sane h.sane, fun e he => ?_, ?_, h.size, ?_, fun k e => (h.copy k e).other d, h.bare⟩
  · rcases d.entry (new := []) (b := False) h.sane he with q | ⟨q, r⟩
    · exact .inr (q.elim id fun q => q.1.elim)
    · exact (h.but e q).imp id fun q => (r (.inl q)).elim id fun q => q.1.elim
  · cases d <;> first | exact h.made | exact Nat.lt_succ_of_lt h.made
  · cases d <;> exact .tail _ h.vers

/-- Our own write to the file. -/
theorem Hurt.set (h : Hurt path force w i y bk D) (hz : Sized.size z.id = z.data.length) : Hurt path force (w.set i z) i y bk D := by
  refine ⟨h.sane.set hz, fun e he => ?_, h.made, h.size, h.vers, fun k e => (h.copy k e).set, h.bare⟩
  by_cases q : e = some i
  · exact .inl q
  · refine .inr (((h.but e he).resolve_left q |> fun r => ?_))
    have : e.map (fun j => (upd w.ino i z j).data) = e.map (fun j => (w.ino j).data) := by
      cases e with
      | none => rfl
      | some j => show some (upd w.ino i z j).data = some (w.ino j).data; rw [upd_ne w.ino z fun q' => q (by rw [q'])]
    show e.map (fun j => (upd w.ino i z j).data) ∈ w.vers
    rw [this]; exact r

theorem Hurt.sync (h : Hurt path force w i y bk D) : Hurt path force { w with ino := upd w.ino i { w.ino i with cold := true } } i y bk D := by
  have := h.set (z := { w.ino i with cold := true }) (h.sane.size i h.made)
  refine ⟨(Does.sync (path := path)).sane h.sane, this.but, this.made, this.size, this.vers, fun k e => ?_, this.bare⟩
  obtain ⟨h1, ⟨z, h2, h3⟩, h4⟩ := this.copy k e
  exact ⟨h1, ⟨z, ⟨⟨h2.ne, h2.at_, h2.is_, h2.off, h2.made⟩, h2.hid, h2.ours⟩, h3⟩, h4⟩

/-- The writing begins. -/
theorem Hurt.of (h : Base path new seen force False w) (hs : Src w i y D) (hc : ∀ k, bk = some k → Copy path w i D k) (hf : (bk = none ∨ ∃ k, bk = some k ∧ k.g = false) → force) : Hurt path force w i y bk D :=
  ⟨h.sane, fun e he => .inr ((h.holds e he).elim id fun q => q.1.elim), hs.made, hs.size, hs.vers, hc, hf⟩

/-- What we know of the file if nobody came since the last check. -/
def At (path : N) (w : W N Id) (i : Nat) (P : Ino Id → Prop) : Prop := w.quiet = true → w.name path = some i ∧ P (w.ino i)

theorem _root_.Homeros.Disk.Other.at_ (d : Other path w w') {P : Ino Id → Prop} : At path w' i P := fun h => by rw [d.quiet] at h; cases h
theorem At.set {P Q : Ino Id → Prop} (h : At path w i P) (hq : P (w.ino i) → Q z) : At path (w.set i z) i Q := fun q => ⟨(h q).1, by show Q (upd w.ino i z i); rw [upd_same]; exact hq (h q).2⟩
theorem At.imp {P Q : Ino Id → Prop} (h : At path w i P) (hq : P (w.ino i) → Q (w.ino i)) : At path w i Q := fun q => ⟨(h q).1, hq (h q).2⟩

/-- The first `n` bytes are those of `T`. -/
def Upto (T : Bytes) (n : Nat) (z : Ino Id) : Prop := n ≤ z.data.length ∧ z.data.take n = T.take n

variable (path new seen force)

def Inv : Pc N Id → W N Id → Prop
  | .start, w | .stop _, w => Base path new seen force False w
  | .opened i, w => Base path new seen force False w ∧ i < w.made ∧ some (w.ino i).data ∈ w.vers ∧ At path w i fun _ => True
  | .held i y, w => Base path new seen force False w ∧ (∃ D, Src w i y D) ∧ At path w i fun _ => True
  | .copy i y b j k r, w => Base path new seen force False w ∧ ∃ D, Src w i y D ∧ i ≠ j ∧ ∃ z, Mine path w b j z ∧ z.data.length = k ∧ ((w.ino i).id = y → z.data ++ r <+: D)
  | .ended i y b j, w => Base path new seen force False w ∧ ∃ D, Src w i y D ∧ i ≠ j ∧ ∃ z, Mine path w b j z ∧ ((w.ino i).id = y → z.data = D)
  | .copied i y b j, w => Base path new seen force False w ∧ ∃ D, Src w i y D ∧ i ≠ j ∧ ∃ z, Mine path w b j z ∧ z.cold = true ∧ ((w.ino i).id = y → z.data = D)
  | .named i y b j, w => Base path new seen force False w ∧ ∃ D, Src w i y D ∧ i ≠ j ∧ w.was b = [] ∧ ∃ z, Mine path w b j z ∧ z.cold = true ∧ ((w.ino i).id = y → z.data = D)
  | .scrap _ b, w => Base path new seen force False w ∧ ∃ j z, Mine path w b j z
  | .fill i y bk n, w => (∃ D, Hurt path force w i y bk D) ∧ n ≤ new.length ∧ At path w i (Upto new n)
  | .trimmed i y bk, w => (∃ D, Hurt path force w i y bk D) ∧ At path w i (·.data = new)
  | .firm i y bk, w => (∃ D, Hurt path force w i y bk D) ∧ At path w i fun z => z.data = new ∧ z.cold = true
  | .clean i x k, w => (∃ y D, Hurt path force w i y (some k) D) ∧ At path w i (· = ⟨new, x, true⟩)
  | .done i x, w => w.Sane ∧ (∀ e, w.may path e → e = some i ∨ e.map (fun i => (w.ino i).data) ∈ w.vers) ∧ At path w i (· = ⟨new, x, true⟩)
  | .torn _, _ => force
  | .undo i y k, w => ∃ D, Hurt path force w i y (some k) D ∧ At path w i fun _ => True
  | .stuck i y k, w => ∃ D, Hurt path force w i y (some k) D
  | .back i y k n r, w => ∃ D, Hurt path force w i y (some k) D ∧ (k.g = true → n ≤ D.length ∧ r <+: D.drop n) ∧ At path w i fun z => k.g = true → Upto D n z
  | .level i y k, w => ∃ D, Hurt path force w i y (some k) D ∧ At path w i fun z => k.g = true → Upto D D.length z
  | .short i y k, w => ∃ D, Hurt path force w i y (some k) D ∧ At path w i fun z => k.g = true → z.data = D
  | .mended i y k, w => ∃ D, Hurt path force w i y (some k) D ∧ At path w i fun z => z.cold = true ∧ (k.g = true → z.data = D)
  | .same i, w => w.Sane ∧ (∀ e, w.may path e → e = some i ∨ e.map (fun i => (w.ino i).data) ∈ w.vers) ∧ At path w i fun z => z.cold = true ∧ (¬ force → some z.data ∈ w.vers)

variable {path new seen force}

theorem Inv.other {p : Pc N Id} (h : Inv path new seen force p w) (d : Other path w w') : Inv path new seen force p w' := by
  have but {i : Nat} : w.Sane → (∀ e, w.may path e → e = some i ∨ e.map (fun i => (w.ino i).data) ∈ w.vers) → ∀ e, w'.may path e → e = some i ∨ e.map (fun i => (w'.ino i).data) ∈ w'.vers := fun hs h e he => by
    rcases d.entry (new := []) (b := False) hs he with q | ⟨q, r⟩
    · exact .inr (q.elim id fun q => q.1.elim)
    · exact (h e q).imp id fun q => (r (.inl q)).elim id fun q => q.1.elim
  have id_ {i : Nat} {y : Id} (D : Bytes) {P : Prop} (hs : Src w i y D) (hp : (w.ino i).id = y → P) : (w'.ino i).id = y → P := by
    obtain ⟨h1, h2, -, -, -⟩ := hs
    cases d
    case write j s x c hj hx _ =>
      intro e
      have e : (upd w.ino j ⟨s, x, c⟩ i).id = y := e
      by_cases q : i = j
      · subst q; rw [upd_same] at e; exact absurd (by rw [show x = y from e]; exact h2) hx
      · rw [upd_ne _ _ q] at e; exact hp e
    case put s x c hx _ =>
      intro e
      have e : (upd w.ino w.made ⟨s, x, c⟩ i).id = y := e
      rw [upd_ne _ _ (Nat.ne_of_lt h1)] at e; exact hp e
    case remove => exact hp
  cases p <;> simp only [Inv] at h ⊢
  case start | stop => exact d.base h
  case opened i =>
    refine ⟨d.base h.1, ?_, ?_, d.at_⟩
    · cases d <;> first | exact h.2.1 | exact Nat.lt_succ_of_lt h.2.1
    · cases d
      case write j s x c _ _ _ =>
        show some (upd w.ino j ⟨s, x, c⟩ i).data ∈ some s :: w.vers
        by_cases q : i = j
        · subst q; rw [upd_same]; exact .head _
        · rw [upd_ne _ _ q]; exact .tail _ h.2.2.1
      case put s x c _ _ =>
        show some (upd w.ino w.made ⟨s, x, c⟩ i).data ∈ some s :: w.vers
        rw [upd_ne _ _ (Nat.ne_of_lt h.2.1)]; exact .tail _ h.2.2.1
      case remove => exact .tail _ h.2.2.1
  case held => obtain ⟨h1, ⟨D, h2⟩, h3⟩ := h; exact ⟨d.base h1, ⟨D, h2.other d⟩, d.at_⟩
  case copy => obtain ⟨h1, D, h2, h3, z, h4, h5, h6⟩ := h; exact ⟨d.base h1, D, h2.other d, h3, z, d.mine h4, h5, id_ D h2 h6⟩
  case ended => obtain ⟨h1, D, h2, h3, z, h4, h6⟩ := h; exact ⟨d.base h1, D, h2.other d, h3, z, d.mine h4, id_ D h2 h6⟩
  case copied => obtain ⟨h1, D, h2, h3, z, h4, h5, h6⟩ := h; exact ⟨d.base h1, D, h2.other d, h3, z, d.mine h4, h5, id_ D h2 h6⟩
  case named => obtain ⟨h1, D, h2, h3, hb, z, h4, h5, h6⟩ := h; exact ⟨d.base h1, D, h2.other d, h3, (d.was h4.ne).trans hb, z, d.mine h4, h5, id_ D h2 h6⟩
  case scrap => obtain ⟨h1, j, z, h2⟩ := h; exact ⟨d.base h1, j, z, d.mine h2⟩
  case fill => obtain ⟨⟨D, h1⟩, h2, h3⟩ := h; exact ⟨⟨D, h1.other d⟩, h2, d.at_⟩
  case trimmed | firm => obtain ⟨⟨D, h1⟩, h3⟩ := h; exact ⟨⟨D, h1.other d⟩, d.at_⟩
  case clean => obtain ⟨⟨y, D, h1⟩, h3⟩ := h; exact ⟨⟨y, D, h1.other d⟩, d.at_⟩
  case done | same => exact ⟨d.sane h.1, but h.1 h.2.1, d.at_⟩
  case torn => exact h
  case undo => obtain ⟨D, h, _⟩ := h; exact ⟨D, h.other d, d.at_⟩
  case stuck => obtain ⟨D, h⟩ := h; exact ⟨D, h.other d⟩
  case back => obtain ⟨D, h, h2, _⟩ := h; exact ⟨D, h.other d, h2, d.at_⟩
  case level | short | mended => obtain ⟨D, h, _⟩ := h; exact ⟨D, h.other d, d.at_⟩

/-! ## Our own calls -/

theorem prefix_drop {r s T : Bytes} {n : Nat} (hs : s <+: r) (hr : r <+: T.drop n) : r.drop s.length <+: T.drop (n + s.length) := by
  obtain ⟨a, rfl⟩ := hs
  obtain ⟨c, hc⟩ := hr
  rw [← List.drop_drop, ← hc, List.append_assoc, List.drop_left, List.drop_left]
  exact ⟨c, rfl⟩

theorem Upto.over {T s : Bytes} (h : Upto T n z) (hs : s <+: T.drop n) (hn : n ≤ T.length) {x : Id} {c : Bool} : Upto T (n + s.length) ⟨over z.data n s, x, c⟩ :=
  over_piece h.1 h.2 hs hn

theorem Hurt.del (h : Hurt path force w i y (some k) D) (_ : w.name k.b = some j) :
    ((w.lose (some j)).point k.b none).Sane ∧ ∀ e, ((w.lose (some j)).point k.b none).may path e → e = some i ∨ e.map (fun i => (w.ino i).data) ∈ w.vers := by
  obtain ⟨-, ⟨z, h2, -⟩, -⟩ := h.copy k rfl
  exact ⟨(h.sane.ghost (w' := w.lose _) rfl rfl rfl rfl rfl).point fun _ e => (by cases e), fun e he => h.but e ((may_other (w := w.lose _) h2.ne).1 he)⟩

theorem Hurt.fell (h : Hurt path force w i y bk D) {P} (ha : At path w i P) : Inv path new seen force (fell i y bk) w := by
  cases bk with
  | none => exact h.bare (.inl rfl)
  | some k => exact ⟨D, h, ha.imp fun _ => trivial⟩

theorem Inv.go {p p' : Pc N Id} {a : Act N Id} (h : Inv path new seen force p w) (g : Go path new seen force p a p') (d : Does path w a w') : Inv path new seen force p' w' := by
  cases g <;> simp only [Inv] at h ⊢
  case noopen => cases d; exact h
  case openf i =>
    cases d with | openf hi =>
    exact ⟨h.quiet, h.sane.named _ _ (.inl hi.symm), (h.holds _ (.inl hi.symm)).elim id fun q => q.1.elim, fun _ => ⟨hi, trivial⟩⟩
  case nostat => cases d; exact h.1
  case held =>
    cases d
    exact ⟨h.1, ⟨_, h.2.1, h.1.sane.ids _ h.2.1, h.1.sane.size _ h.2.1, fun _ => rfl, h.2.2.1⟩, h.2.2.2⟩
  case other => cases d; exact h.1
  case make i y b j hb =>
    obtain ⟨h1, ⟨D, h2⟩, -⟩ := h
    have ht : Disk.Inv path new seen force (.temp none) w := ⟨h1, .inl rfl⟩
    obtain ⟨h3, -, z, h4, h5, -⟩ := Disk.Inv.go ht (.temp hb) d
    cases d with | @make _ x hn hx _ =>
    have hij : i ≠ w.made := Nat.ne_of_lt h2.made
    have h6 : z.data = [] := h5
    refine ⟨h3, D, ⟨Nat.lt_succ_of_lt h2.made, .tail _ h2.used, h2.size, ?_, h2.vers⟩, hij, z, h4, by rw [h6]; rfl, fun _ => by rw [h6]; exact List.nil_prefix⟩
    show (upd w.ino w.made _ i).id = y → (upd w.ino w.made _ i).data = D
    rw [upd_ne _ _ hij]; exact h2.same
  case again => cases d; exact h
  case nomake => cases d; exact h.1
  case bare hf => cases d; obtain ⟨h1, ⟨D, h2⟩, h3⟩ := h; exact ⟨⟨D, .of h1 h2 nofun fun _ => hf⟩, Nat.zero_le _, h3.imp fun _ => ⟨Nat.zero_le _, rfl⟩⟩
  case read i y b j k s hs =>
    obtain ⟨h1, D, h2, h3, z, h4, h5, h6⟩ := h
    generalize hr : s = r at d
    cases d with | @rd _ _ m hm =>
    refine ⟨h1, D, h2, h3, z, h4, h5, fun e => ?_⟩
    have h6 := h6 e
    rw [List.append_nil] at h6
    obtain ⟨c, hc⟩ := h6
    rw [h2.same e, ← h5, ← hc, List.drop_left, List.prefix_append_right_inj]
    exact List.take_prefix _ _
  case wrote i y b j k r s hs =>
    obtain ⟨h1, D, h2, h3, z, h4, h5, h6⟩ := h
    cases d with | @wr _ _ _ x hx hz =>
    have ho : over (w.ino j).data k s = z.data ++ s := by
      rw [h4.is_, over, fit_take (by omega), List.take_of_length_le (by omega), List.drop_eq_nil_of_le (by omega), List.append_nil]
    refine ⟨h1.set h4.hid hz, D, h2.set h3, h3, _, h4.set, ?_, ?_⟩
    · show (over (w.ino j).data k s).length = _
      rw [ho, List.length_append, h5]
    · show (upd w.ino j _ i).id = y → over (w.ino j).data k s ++ _ <+: D
      rw [upd_ne _ _ h3, ho]
      intro e
      obtain ⟨c, rfl⟩ := hs
      rw [List.drop_left, List.append_assoc]; exact h6 e
  case ended i y b j k =>
    obtain ⟨h1, D, h2, h3, z, h4, h5, h6⟩ := h
    generalize hr : ([] : Bytes) = r at d
    cases d with | @rd _ _ m hm =>
    refine ⟨h1, D, h2, h3, z, h4, fun e => ?_⟩
    have h6 := h6 e
    rw [List.append_nil] at h6
    have := congrArg List.length hr
    rw [h2.same e, List.length_take, List.length_drop, List.length_nil] at this
    exact h6.eq_of_length_le (by omega)
  case nocopy => obtain ⟨h1, D, h2, h3, z, h4, -⟩ := h; cases d; exact ⟨h1, _, z, h4⟩
  case copied i y b j =>
    obtain ⟨h1, D, h2, h3, z, h4, h6⟩ := h
    cases d
    have hs := h1.set (x := { w.ino j with cold := true }) h4.hid (h1.sane.size j h4.made)
    refine ⟨⟨(Does.sync (path := path)).sane h1.sane, hs.holds, hs.spared⟩, D, ⟨h2.made, h2.used, h2.size, ?_, h2.vers⟩, h3, { w.ino j with cold := true },
      ⟨⟨h4.ne, h4.at_, upd_same _ _ _, h4.off, h4.made⟩, h4.hid, h4.ours⟩, rfl, ?_⟩
    · show (upd w.ino j _ i).id = y → (upd w.ino j _ i).data = D
      rw [upd_ne _ _ h3]; exact h2.same
    · show (upd w.ino j _ i).id = y → (w.ino j).data = D
      rw [upd_ne _ _ h3, h4.is_]; exact h6
  case nosync => obtain ⟨h1, D, h2, h3, z, h4, -⟩ := h; cases d; exact ⟨h1, _, z, h4⟩
  case named i y b j =>
    obtain ⟨h1, D, h2, h3, z, h4, h5, h6⟩ := h
    cases d with | syncdir s hp =>
    have less {n : N} {e} (h : W.may { w with was := fun m => if s m then [] else w.was m } n e) : w.may n e := h.imp id fun q => by
      dsimp only at q; split at q <;> first | exact q | cases q
    refine ⟨⟨(Does.syncdir s hp (path := path)).sane h1.sane, h1.holds.step id (fun e he => .inl ⟨less he, fun _ _ => rfl⟩) rfl, h1.spared⟩, D, ⟨h2.made, h2.used, h2.size, h2.same, h2.vers⟩, h3, ?_, z,
      ⟨⟨h4.ne, h4.at_, h4.is_, h4.off, h4.made⟩, fun q => h4.hid (less q), h4.ours⟩, h5, h6⟩
    show (if s b then [] else _) = _
    rw [hp]; rfl
  case noname => obtain ⟨h1, D, h2, h3, z, h4, -⟩ := h; cases d; exact ⟨h1, _, z, h4⟩
  case nocheck => obtain ⟨h1, D, h2, h3, h4, z, h5, -⟩ := h; cases d; exact ⟨h1, _, z, h5⟩
  case check i y b j =>
    obtain ⟨h1, D, h2, h3, h4, z, h5, h6, h7⟩ := h
    generalize hy : some y = o at d
    cases d with
    | nocheck => cases hy
    | check =>
    refine ⟨⟨D, .of h1.quiet h2.quiet (fun k e => ?_) (fun q => ?_)⟩, Nat.zero_le _, fun q => ⟨of_decide_eq_true q, Nat.zero_le _, rfl⟩⟩
    · cases e; exact ⟨h3, ⟨z, h5.quiet, h6, fun _ => h7 (by cases hy; rfl)⟩, h4⟩
    · rcases q with q | ⟨k, q, r⟩
      · cases q
      · cases q; cases r
  case mixed i y b j s y' hn hf =>
    obtain ⟨h1, D, h2, h3, h4, z, h5, h6, h7⟩ := h
    cases d
    refine ⟨⟨D, .of h1.quiet h2.quiet (fun k e => ?_) (fun q => hf)⟩, Nat.zero_le _, fun q => ⟨of_decide_eq_true q, Nat.zero_le _, rfl⟩⟩
    cases e; exact ⟨h3, ⟨z, h5.quiet, h6, nofun⟩, h4⟩
  case changed => obtain ⟨h1, D, h2, h3, h4, z, h5, -⟩ := h; cases d; exact ⟨h1.quiet, _, z, h5.quiet⟩
  case scrap =>
    obtain ⟨h1, j, z, h2⟩ := h
    cases d with | @del _ j' hj =>
    obtain rfl : j' = j := by have := hj.symm.trans h2.at_; cases this; rfl
    exact h1.del h2.ne hj (.inl h2.ours)
  case noscrap => cases d; exact h.1
  case fill i y k n s hs =>
    obtain ⟨⟨D, h1⟩, h2, h3⟩ := h
    cases d with | wr hx hz =>
    refine ⟨⟨D, h1.set hz⟩, ?_, h3.set fun q => q.over hs h2⟩
    have := hs.length_le; rw [List.length_drop] at this; omega
  case trim i y k n hn =>
    obtain ⟨⟨D, h1⟩, h2, h3⟩ := h
    cases d with | cut hx hz =>
    refine ⟨⟨D, h1.set (hz.trans (fit_length _ _).symm)⟩, h3.set fun ⟨q, r⟩ => ?_⟩
    obtain rfl : n = new.length := by omega
    show fit _ _ = _
    rw [fit_take q, r, List.take_length]
  case firm =>
    obtain ⟨⟨D, h1⟩, h3⟩ := h
    cases d
    exact ⟨⟨D, h1.sync⟩, fun q => ⟨(h3 q).1, by show (upd w.ino _ _ _).data = _ ∧ (upd w.ino _ _ _).cold = _; rw [upd_same]; exact ⟨(h3 q).2, rfl⟩⟩⟩
  case ident =>
    obtain ⟨⟨D, h1⟩, h3⟩ := h
    cases d
    exact ⟨⟨_, D, h1⟩, h3.imp fun ⟨a, b⟩ => by rw [← a, ← b]⟩
  case ident0 =>
    obtain ⟨⟨D, h1⟩, h3⟩ := h
    cases d
    exact ⟨h1.sane, h1.but, h3.imp fun ⟨a, b⟩ => by rw [← a, ← b]⟩
  case clean =>
    obtain ⟨⟨y, D, h1⟩, h3⟩ := h
    cases d with | del hj =>
    obtain ⟨a, b⟩ := h1.del hj
    have hb := (h1.copy _ rfl).file.choose_spec.1.ne
    exact ⟨a, b, fun q => ⟨(upd_ne _ _ hb.symm).trans (h3 q).1, (h3 q).2⟩⟩
  case noclean => obtain ⟨⟨y, D, h1⟩, h3⟩ := h; cases d; exact ⟨h1.sane, h1.but, h3⟩
  case nofill => obtain ⟨⟨D, h1⟩, -, h2⟩ := h; cases d; exact h1.fell h2
  case nofirm | noident => obtain ⟨⟨D, h1⟩, h2⟩ := h; cases d; exact h1.fell h2
  case undo i y k j =>
    obtain ⟨D, h1, ha⟩ := h
    have hb := (h1.copy _ rfl).file.choose_spec.1.ne
    cases d with | openf hj =>
    obtain rfl : k.j = j := by have := (h1.copy _ rfl).file.choose_spec.1.at_; rw [this] at hj; exact Option.some.inj hj
    rw [show (w.quiet || decide (k.b = path)) = w.quiet by simp [hb]]
    exact ⟨D, h1, fun _ => ⟨Nat.zero_le _, List.nil_prefix⟩, fun q => ⟨(ha q).1, fun _ => ⟨Nat.zero_le _, rfl⟩⟩⟩
  case noundo => obtain ⟨D, h, _⟩ := h; cases d; exact ⟨D, h⟩
  case reread i y k n s hs =>
    obtain ⟨D, h1, h2, h3⟩ := h
    obtain ⟨-, ⟨z, h4, -, h5⟩, -⟩ := h1.copy _ rfl
    generalize hr : s = r at d
    cases d with | @rd _ _ m hm =>
    refine ⟨D, h1, fun g => ⟨(h2 g).1, ?_⟩, h3⟩
    rw [h4.is_, h5 g]; exact List.take_prefix _ _
  case rewrote i y k n r s hs =>
    obtain ⟨D, h1, h2, h3⟩ := h
    cases d with | wr hx hz =>
    refine ⟨D, h1.set hz, fun g => ⟨?_, prefix_drop hs (h2 g).2⟩, h3.set fun q g => (q g).over (hs.trans (h2 g).2) (h2 g).1⟩
    have := (hs.trans (h2 g).2).length_le; rw [List.length_drop] at this; have := (h2 g).1; omega
  case level i y k n =>
    obtain ⟨D, h1, h2, h3⟩ := h
    obtain ⟨-, ⟨z, h4, -, h5⟩, -⟩ := h1.copy _ rfl
    generalize hr : ([] : Bytes) = r at d
    cases d with | @rd _ _ m hm =>
    refine ⟨D, h1, h3.imp fun q g => ?_⟩
    have := congrArg List.length hr
    rw [h4.is_, h5 g, List.length_take, List.length_drop, List.length_nil] at this
    obtain rfl : n = D.length := by have := (h2 g).1; omega
    exact q g
  case short =>
    obtain ⟨D, h1, h3⟩ := h
    cases d with | cut hx hz =>
    refine ⟨D, h1.set (hz.trans (fit_length _ _).symm), h3.set fun q g => ?_⟩
    show fit _ _ = _
    rw [h1.size, fit_take (q g).1, (q g).2, List.take_length]
  case mended =>
    obtain ⟨D, h1, h3⟩ := h
    cases d
    exact ⟨D, h1.sync, fun q => ⟨(h3 q).1, by show (upd w.ino _ _ _).cold = _ ∧ (_ → (upd w.ino _ _ _).data = _); rw [upd_same]; exact ⟨rfl, (h3 q).2⟩⟩⟩
  case noback | nolevel | noshort => obtain ⟨D, h1, -⟩ := h; cases d; exact ⟨D, h1⟩
  case same i y k =>
    obtain ⟨D, h1, h3⟩ := h
    cases d with | del hj =>
    obtain ⟨a, b⟩ := h1.del hj
    have hb := (h1.copy _ rfl).file.choose_spec.1.ne
    refine ⟨a, b, fun q => ⟨(upd_ne _ _ hb.symm).trans (h3 q).1, (h3 q).2.1, fun hf => ?_⟩⟩
    have hg : k.g = true := by cases hg : k.g with | true => rfl | false => exact absurd (h1.bare (.inr ⟨k, rfl, hg⟩)) hf
    show some (w.ino i).data ∈ w.vers
    rw [(h3 q).2.2 hg]; exact h1.vers
  case nosame i y k =>
    obtain ⟨D, h1, h3⟩ := h
    cases d
    refine ⟨h1.sane, h1.but, h3.imp fun q => ⟨q.1, fun hf => ?_⟩⟩
    have hg : k.g = true := by cases hg : k.g with | true => rfl | false => exact absurd (h1.bare (.inr ⟨k, rfl, hg⟩)) hf
    rw [q.2 hg]; exact h1.vers

theorem Runs.inv {p : Pc N Id} (h : Runs path new seen force p w) : Inv path new seen force p w := by
  induction h with
  | start h => exact h.inv
  | go _ g d ih => exact ih.go g d
  | other _ d ih => exact ih.other d

/-! ## The promises -/

/-- The copy that counts while the file may be half written; `none`: there is no such moment, or no such copy. -/
def Pc.hurt : Pc N Id → Option (Option (Bak N))
  | .fill _ _ k _ | .trimmed _ _ k | .firm _ _ k => some k
  | .clean _ _ k | .undo _ _ k | .back _ _ k _ _ | .level _ _ k | .short _ _ k | .mended _ _ k | .stuck _ _ k => some (some k)
  | .torn _ => some none
  | _ => none

theorem Inv.hurt {p : Pc N Id} (h : Inv path new seen force p w) {bk} (hp : p.hurt = some bk) : force ∧ bk = none ∨ ∃ i y D, Hurt path force w i y bk D := by
  cases p <;> simp only [Pc.hurt, Option.some.injEq, reduceCtorEq] at hp <;> subst hp <;> simp only [Inv] at h
  case fill | trimmed | firm => obtain ⟨⟨D, h⟩, -⟩ := h; exact .inr ⟨_, _, D, h⟩
  case clean => obtain ⟨⟨y, D, h⟩, -⟩ := h; exact .inr ⟨_, y, D, h⟩
  case torn => exact .inl ⟨h, rfl⟩
  all_goals first | (obtain ⟨D, h, -⟩ := h; exact .inr ⟨_, _, D, h⟩) | (obtain ⟨D, h⟩ := h; exact .inr ⟨_, _, D, h⟩)

/-- From the first byte written until the copy is removed: it holds a text the file had, whole, and still does after a power cut.  Only `:w!` goes on without one, or with one that another program may have disturbed. -/
theorem backed {p : Pc N Id} (h : Runs path new seen force p w) {bk} (hp : p.hurt = some bk) :
    force ∧ (bk = none ∨ ∃ k, bk = some k ∧ k.g = false) ∨ ∃ k D, bk = some k ∧ some D ∈ w.vers ∧ w.killed k.b (some D) ∧ ∀ o, w.dark k.b o → o = some D := by
  rcases h.inv.hurt hp with h | ⟨i, y, D, h⟩
  · exact .inl ⟨h.1, .inl h.2⟩
  · cases bk with
    | none => exact .inl ⟨h.bare (.inl rfl), .inl rfl⟩
    | some k =>
      cases hg : k.g with
      | false => exact .inl ⟨h.bare (.inr ⟨k, rfl, hg⟩), .inr ⟨k, rfl, hg⟩⟩
      | true =>
        obtain ⟨-, ⟨z, h2, h3, h4⟩, h5⟩ := h.copy k rfl
        refine .inr ⟨k, D, rfl, h.vers, ?_, fun o => ?_⟩
        · rw [W.killed, h2.at_]; simp [h2.is_, h4 hg]
        · rintro ⟨e, he, hd⟩
          rcases he with rfl | he
          · rw [h2.at_] at hd
            obtain ⟨d, rfl, hd⟩ := hd
            rw [hd (by rw [h2.is_, h3]), h2.is_, h4 hg]
          · rw [h5] at he; cases he

/-- At every other moment, if no other program came since our last check, the name holds a text somebody put there whole, ours included;
after a power cut too, but for bytes of others that had not reached the disk. -/
theorem unhurt {p : Pc N Id} (h : Runs path new seen force p w) (hp : p.hurt = none) (hq : w.quiet = true) (hf : ¬ force) (o : Option Bytes) :
    (w.killed path o → o = some new ∨ o ∈ w.vers) ∧
    (w.dark path o → o = some new ∨ o ∈ w.vers ∨ ∃ i, w.may path (some i) ∧ (w.ino i).cold = false ∧ some (w.ino i).data ∈ w.vers) := by
  have key : ∀ e, w.may path e → e.map (fun i => (w.ino i).data) ∈ w.vers ∨ ∃ i, e = some i ∧ (w.ino i).data = new ∧ (w.ino i).cold = true := by
    have base (h : Base path new seen force False w) : ∀ e, w.may path e → e.map (fun i => (w.ino i).data) ∈ w.vers := fun e he => (h.holds e he).elim id fun q => q.1.elim
    have h := h.inv
    cases p <;> simp only [Pc.hurt, reduceCtorEq] at hp <;> simp only [Inv] at h
    case done i x =>
      intro e he
      rcases h.2.1 e he with rfl | r
      · exact .inr ⟨_, rfl, by rw [(h.2.2 hq).2], by rw [(h.2.2 hq).2]⟩
      · exact .inl r
    case same i =>
      intro e he
      rcases h.2.1 e he with rfl | r
      · exact .inl ((h.2.2 hq).2.2 hf)
      · exact .inl r
    all_goals first | exact fun e he => .inl (base h e he) | exact fun e he => .inl (base h.1 e he)
  constructor
  · rintro rfl
    rcases key _ (.inl rfl) with h | ⟨i, h1, h2, -⟩
    · exact .inr h
    · left; rw [h1]; exact congrArg some h2
  · rintro ⟨e, he, hd⟩
    cases e with
    | none => subst hd; exact .inr (.inl ((key _ he).elim id fun ⟨_, h, _⟩ => by cases h))
    | some i =>
      obtain ⟨d, rfl, hd⟩ := hd
      rcases key _ he with h | ⟨j, h1, h2, h3⟩
      · cases hc : (w.ino i).cold with
        | false => exact .inr (.inr ⟨i, he, hc, h⟩)
        | true => rw [hd hc]; exact .inr (.inl h)
      · cases h1; rw [hd h3, h2]; exact .inl rfl

/-- A save in place that says it wrote did, durably, if no other program came since the last check. -/
theorem written {x : Id} (h : Runs path new seen force (.done i x) w) (hq : w.quiet = true) : w.name path = some i ∧ w.ino i = ⟨new, x, true⟩ := h.inv.2.2 hq

#print axioms backed
#print axioms unhurt
#print axioms written

end Homeros.Disk.Place
