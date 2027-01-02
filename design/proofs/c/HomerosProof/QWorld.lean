import HomerosProof.LMain
import HomerosProof.QSource
import HomerosProof.Tds

/-! # What src/sql/tds_send.c stands on: the connection, malloc, and a growing string -/

namespace Homeros.Reader.Sq

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source
open Homeros.Reader.Sv (nullP ld8)

/-! ## The connection -/

/-- What was asked of the connection: bytes given to it whole, to be sealed and queued; that it failed at; that what is queued goes out. -/
inductive Act
  | put (s : List UInt8)
  | bad
  | flush (ok : Bool)

/-- `Net` is this long: src/sql/net.h. -/
abbrev NET : Nat := 552

/-- The world outside the unit.  `conn m b`: the connection whose `Net` is at the start of block `b` is in order; `own m`: the blocks that
net.c, TLS, malloc and the C library keep for themselves; `Is m b n`: malloc gave `b`, of `n` bytes, and it is not freed. -/
structure Out (xi : ExternalCalls) where
  acts : trace → List Act
  nil : acts E0 = []
  app : ∀ a b, acts (a ++ b) = acts a ++ acts b
  conn : mem → block → Prop
  own : mem → block → Prop
  Is : mem → block → Nat → Prop
  room : ∀ {m b n}, Is m b n → Room m b 0 n
  size : ∀ {m b n}, Is m b n → 0 < n ∧ n < 2 ^ 63
  keep : ∀ {m m' b n F W}, Is m b n → Thru F W m m' → ¬ F b → (∀ i, W b i → Within 0 n i) → Is m' b n
  valid : ∀ {m t b}, conn m t → own m b → Mem.valid_block m b
  tds : ∀ {m t}, conn m t → ¬ own m t ∧ Mem.valid_block m t
  /-- it stays in order as long as nobody writes what is its -/
  still : ∀ {m m' t F W}, conn m t → Thru F W m m' → ¬ F t → (∀ b, own m b → ¬ F b ∧ ∀ i, ¬ W b i) → (∀ i, W t i → ¬ Within 0 NET i) →
    conn m' t ∧ ∀ b, own m' b → own m b

variable {xi : ExternalCalls} {ge : genv} {A : Out xi} {tb : block} {m m' m'' : mem} {F F' : block → Prop} {W W' : block → Z → Prop}

/-- From `m` to `m'` `F`'s blocks may be gone and `W` written, besides what the connection and malloc do with their own. -/
structure Step (A : Out xi) (tb : block) (F : block → Prop) (W : block → Z → Prop) (m m' : mem) : Prop where
  thru : Thru (fun b => A.own m b ∨ F b) W m m'
  own : ∀ b, A.own m' b → A.own m b ∨ ¬ Mem.valid_block m b
  conn : A.conn m' tb

theorem Step.refl (h : A.conn m tb) : Step A tb F W m m :=
  ⟨⟨Mem.unchanged_on_refl _ _, fun _ _ _ _ _ _ h => h⟩, fun _ => .inl, h⟩

theorem Step.valid (h : Step A tb F W m m') {b : block} (hb : Mem.valid_block m b) : Mem.valid_block m' b := h.thru.valid hb

theorem Step.trans (h : Step A tb F W m m') (h' : Step A tb F' W' m' m'') (hF : ∀ b, Mem.valid_block m b → F' b → F b)
    (hW : ∀ b i, Mem.valid_block m b → W' b i → W b i) : Step A tb F W m m'' :=
  ⟨Homeros.Reader.Sv.Thru.far h.thru h'.thru (fun b hv hn q => hn (q.elim (fun q => (h.own b q).elim .inl fun q => (q hv).elim) fun q => .inr (hF b hv q))) hW,
   fun b q => (h'.own b q).elim (h.own b) fun q => .inr fun hv => q (h.valid hv), h'.conn⟩

theorem Step.mono (h : Step A tb F W m m') (hF : ∀ b, Mem.valid_block m b → F b → F' b) (hW : ∀ b i, Mem.valid_block m b → W b i → W' b i) : Step A tb F' W' m m' :=
  ⟨⟨Mem.unchanged_on_implies _ _ _ _ h.thru.rest fun b i hp hv => ⟨hp.1, fun q => hp.2.1 (q.imp id (hF b hv)), fun q => hp.2.2 (hW b i hv q)⟩,
    fun b i k p hv hn => h.thru.perm b i k p hv fun q => hn (q.imp id (hF b hv))⟩, h.own, h.conn⟩

/-- What is written in a block that may be gone needs no mention. -/
theorem Step.trans' (h : Step A tb F W m m') (h' : Step A tb F' W' m' m'') (hF : ∀ b, Mem.valid_block m b → F' b → F b)
    (hW : ∀ b i, Mem.valid_block m b → W' b i → W b i ∨ F b) : Step A tb F W m m'' :=
  have k := (h.mono (W' := fun b i => W b i ∨ F b) (fun _ _ => id) fun _ _ _ => .inl).trans h' hF hW
  ⟨⟨Mem.unchanged_on_implies _ _ _ _ k.thru.rest fun _ _ hp _ => ⟨hp.1, hp.2.1, fun q => q.elim hp.2.2 fun q => hp.2.1 (.inr q)⟩, k.thru.perm⟩, k.own, k.conn⟩

/-- What this unit does itself. -/
theorem Step.here (hc : A.conn m tb) (h : Thru F W m m') (hF : ¬ F tb) (hO : ∀ b, A.own m b → ¬ F b ∧ ∀ i, ¬ W b i) (hT : ∀ i, W tb i → ¬ Within 0 NET i) : Step A tb F W m m' :=
  have k := A.still hc h hF hO hT
  ⟨⟨Mem.unchanged_on_implies _ _ _ _ h.rest fun _ _ hp _ => ⟨hp.1, fun q => hp.2.1 (.inr q), hp.2.2⟩, fun b i k p hv hn => h.perm b i k p hv fun q => hn (.inr q)⟩, fun b q => .inl (k.2 b q), k.1⟩

/-- A store into one of this unit's own blocks. -/
theorem Step.wrote {b : block} {o n : Nat} (hc : A.conn m tb) (h : Wrote b o n m m') (hb : b ≠ tb) (ho : ¬ A.own m b) : Step A tb (fun _ => False) (Span b o n) m m' :=
  Step.here hc (Homeros.Reader.Only.thru h) id (fun _ q => ⟨id, fun _ hs => ho (hs.1 ▸ q)⟩) fun _ hs => (hb hs.1.symm).elim

/-- A block that is this unit's. -/
structure Mine (A : Out xi) (tb : block) (m : mem) (b : block) : Prop where
  valid : Mem.valid_block m b
  own : ¬ A.own m b
  ne : b ≠ tb

theorem Mine.step (h : Mine A tb m b) (s : Step A tb F W m m') : Mine A tb m' b := ⟨s.valid h.valid, fun q => (s.own _ q).elim h.own fun q => q h.valid, h.ne⟩

theorem Mine.held (h : Mine A tb m b) (s : Step A tb F W m m') {o : Nat} {l : List UInt8} (hh : Held m b o l) (hF : ¬ F b) (hW : ∀ i, Within o l.length i → ¬ W b i) : Held m' b o l :=
  hh.keep s.thru.rest fun i hi => ⟨h.valid, fun q => q.elim h.own hF, hW i hi⟩

theorem Mine.room (h : Mine A tb m b) (s : Step A tb F W m m') {o n : Nat} (hr : Room m b o n) (hF : ¬ F b) : Room m' b o n :=
  s.thru.room hr h.valid fun q => q.elim h.own hF

theorem Mine.load (h : Mine A tb m b) (s : Step A tb F W m m') {c : memory_chunk} {o n : Nat} {v : val} (hl : Mem.load c m b (zOfInt o) = some v) (hn : intOfZ (size_chunk c) = n) (hF : ¬ F b)
    (hW : ∀ i, Within o n i → ¬ W b i) : Mem.load c m' b (zOfInt o) = some v :=
  Mem.load_unchanged_on _ _ _ _ _ _ _ s.thru.rest (fun i hi => ⟨h.valid, fun q => q.elim h.own hF, hW i (by
    have h1 : intOfZ (zOfInt o) ≤ intOfZ i := hi.1
    have h2 : intOfZ i < intOfZ (ZArith.BinInt.Z.add (zOfInt o) (size_chunk c)) := hi.2
    simp only [intOfZ_zOfInt, intOfZ_add, hn] at h1 h2
    exact ⟨h1, h2⟩)⟩) hl

/-! ## A growing string -/

abbrev tStr : type := .Tstruct (idOf 1) at0
abbrev tTds : type := .Tstruct (idOf 19) at0

/-- Where the bytes are: nowhere, or in a block of malloc's of so many bytes. -/
abbrev Dat := Option (block × Nat)
def Dat.ptr : Dat → val
  | none => nullP
  | some (q, _) => .Vptr q (ofs 0)
def Dat.cap : Dat → Nat
  | none => 0
  | some (_, c) => c
/-- The block, which growing may give back to malloc. -/
def Dat.gone (d : Dat) (b : block) : Prop := ∃ c, d = some (b, c)

/-- The bytes `s` are in `d`, and a byte more fits. -/
structure Kept (A : Out xi) (tb : block) (m : mem) (q : block) (c : Nat) (s : List UInt8) : Prop where
  is : A.Is m q c
  held : Held m q 0 s
  fits : s.length < c
  mine : Mine A tb m q

/-- `Str` at the start of block `b`. -/
structure StrAt (A : Out xi) (tb : block) (m : mem) (b : block) (d : Dat) (s : List UInt8) : Prop where
  p : ld8 m b d.ptr
  n : Mem.load .Mint64 m b (zOfInt (8 : Nat)) = some (.Vlong (lr s.length))
  cap : Mem.load .Mint64 m b (zOfInt (16 : Nat)) = some (.Vlong (lr d.cap))
  room : Room m b 0 24
  mine : Mine A tb m b
  none : d = none → s = []
  some : ∀ q c, d = some (q, c) → Kept A tb m q c s ∧ q ≠ b

theorem Kept.step {q : block} {c : Nat} {s : List UInt8} (h : Kept A tb m q c s) (t : Step A tb F W m m') (hF : ¬ F q) (hW : ∀ i, ¬ W q i) : Kept A tb m' q c s :=
  ⟨A.keep h.is t.thru (fun q => q.elim h.mine.own hF) fun i q => (hW i q).elim, h.mine.held t h.held hF fun i _ => hW i, h.fits, h.mine.step t⟩

theorem StrAt.step {b : block} {d : Dat} {s : List UInt8} (h : StrAt A tb m b d s) (t : Step A tb F W m m') (hb : ¬ F b) (hF : ∀ q, d.gone q → ¬ F q) (hW : ∀ i, Within 0 24 i → ¬ W b i)
    (hQ : ∀ q i, d.gone q → ¬ W q i) : StrAt A tb m' b d s where
  p := h.mine.load t h.p (n := 8) rfl hb fun i hi => hW i ⟨by have := hi.1; omega, by have := hi.2; omega⟩
  n := h.mine.load t h.n (n := 8) rfl hb fun i hi => hW i ⟨by have := hi.1; omega, by have := hi.2; omega⟩
  cap := h.mine.load t h.cap (n := 8) rfl hb fun i hi => hW i ⟨by have := hi.1; omega, by have := hi.2; omega⟩
  room := h.mine.room t h.room hb
  mine := h.mine.step t
  none := h.none
  some q c e := ⟨(h.some q c e).1.step t (hF q ⟨c, e⟩) fun i => hQ q i ⟨c, e⟩, (h.some q c e).2⟩

/-- The bytes stayed in their block, or are in a new one. -/
def Moved (m : mem) (d d' : Dat) : Prop := ∀ q c, d' = some (q, c) → d.gone q ∨ ¬ Mem.valid_block m q

theorem Moved.refl (d : Dat) : Moved m d d := fun _ c h => .inl ⟨c, h⟩
theorem Moved.trans {d d' d'' : Dat} (h : Moved m d d') (h' : Moved m' d' d'') (hv : ∀ b, Mem.valid_block m b → Mem.valid_block m' b) : Moved m d d'' := fun q c e =>
  (h' q c e).elim (fun ⟨c', e'⟩ => h q c' e') fun n => .inr fun q => n (hv _ q)
theorem Moved.gone {d d' : Dat} (h : Moved m d d') {b : block} (hb : Mem.valid_block m b) (g : d'.gone b) : d.gone b := by
  obtain ⟨c, e⟩ := g; exact (h b c e).elim id fun n => (n hb).elim

/-! ## The calls -/

def quiet (A : Out xi) (t : trace) : Prop := A.acts t = []

/-- realloc(NULL, n) is malloc(n). -/
def reallocSpec (A : Out xi) (tb : block) (d : Dat) (s : List UInt8) (n : Nat) : FunSpec where
  pre args m := args = [d.ptr, .Vlong (lr n)] ∧ A.conn m tb ∧ (∀ q c, d = some (q, c) → Kept A tb m q c s) ∧ (d = none → s = []) ∧ 0 < n ∧ n < 2 ^ 64 ∧ d.cap ≤ n
  post _ m t v m' := A.acts t = [] ∧ ((v = nullP ∧ Step A tb (fun _ => False) (fun _ _ => False) m m' ∧ ∀ q c, d = some (q, c) → A.Is m' q c) ∨
    (Step A tb d.gone (fun _ _ => False) m m' ∧ ∃ q, v = .Vptr q (ofs 0) ∧ Moved m d (some (q, n)) ∧ A.Is m' q n ∧ Held m' q 0 s ∧ Mine A tb m' q))

def freeSpec (A : Out xi) (tb : block) (d : Dat) (s : List UInt8) : FunSpec where
  pre args m := args = [d.ptr] ∧ A.conn m tb ∧ ∀ q c, d = some (q, c) → Kept A tb m q c s
  post _ m t _ m' := A.acts t = [] ∧ Step A tb d.gone (fun _ _ => False) m m'

def strlenSpec (b : block) (s : List UInt8) : FunSpec where
  pre args m := args = [.Vptr b (ofs 0)] ∧ Held m b 0 (s ++ [0]) ∧ 0 ∉ s
  post _ m t v m' := t = E0 ∧ m' = m ∧ v = .Vlong (lr s.length)

/-- net_send: the bytes are sealed as one TLS record and queued, or it fails for good. -/
def sendSpec (A : Out xi) (tb pb : block) (s : List UInt8) : FunSpec where
  pre args m := args = [.Vptr tb (ofs 0), .Vptr pb (ofs 0), .Vlong (lr s.length)] ∧ A.conn m tb ∧ Mine A tb m pb ∧ Held m pb 0 s ∧ 0 < s.length ∧ s.length < 2 ^ 31
  post _ m t v m' := Step A tb (fun _ => False) (Span tb 0 NET) m m' ∧ ∃ ok : Bool, v = .Vint (ir (if ok then 0 else -1)) ∧ A.acts t = [if ok then .put s else .bad]

/-- net_flush: as much of the queue as the socket takes now; the event loop sends the rest in the same way. -/
def flushSpec (A : Out xi) (tb : block) : FunSpec where
  pre args m := args = [.Vptr tb (ofs 0)] ∧ A.conn m tb
  post _ m t v m' := Step A tb (fun _ => False) (Span tb 0 NET) m m' ∧ ∃ ok : Bool, v = .Vint (ir (if ok then 0 else -1)) ∧ A.acts t = [.flush ok]

abbrev vp : type := tptr .Tvoid
abbrev cp : type := tptr tschar
abbrev tNet : type := .Tstruct (idOf 5) at0

structure Asks (A : Out xi) (ge : genv) : Prop where
  realloc : ∀ tb d s n, Calls xi ge (idOf 75) [vp, tulong] vp (reallocSpec A tb d s n)
  free : ∀ tb d s, Calls xi ge (idOf 76) [vp] .Tvoid (freeSpec A tb d s)
  memcpy : ∀ db d sb so s, Calls xi ge (idOf 77) [vp, vp, tulong] vp (copySpec db d sb so s)
  memset : ∀ (b : block) (n : Nat), n < 2 ^ 63 → Calls xi ge (idOf 78) [vp, tint, tulong] vp
    { pre := fun args m => args = [.Vptr b (ofs 0), .Vint (ir 0), .Vlong (lr n)] ∧ Room m b 0 n
      post := fun _ m t _ m' => t = E0 ∧ Wrote b 0 n m m' ∧ Held m' b 0 (List.replicate n 0) }
  strlen : ∀ b s, Calls xi ge (idOf 81) [cp] tulong (strlenSpec b s)
  send : ∀ tb pb s, Calls xi ge (idOf 134) [tptr tNet, vp, tulong] tint (sendSpec A tb pb s)
  flush : ∀ tb, Calls xi ge (idOf 135) [tptr tNet] tint (flushSpec A tb)

def sge : genv := Cfrontend.Clight.globalenv sq.locals
kernel_rfl net_size : sizeof sge.genv_cenv tNet = zOfInt 552

/-- `Str`'s and `Tds`'s fields, as the compiler lays them out. -/
structure Lay (ge : genv) : Prop where
  s : Fld ge tStr (idOf 2) 0
  n : Fld ge tStr (idOf 3) 8
  cap : Fld ge tStr (idOf 4) 16
  size : sizeof ge.genv_cenv tStr = zOfInt 24
  align : alignof_blockcopy ge.genv_cenv tStr = zOfInt 8
  net : Fld ge tTds (idOf 20) 0
  state : Fld ge tTds (idOf 21) 552
  eom : Fld ge tTds (idOf 28) 696
  pkt : Fld ge tTds (idOf 29) 700
  txn : Fld ge tTds (idOf 30) 704
set_option maxRecDepth 100000 in
theorem slay : Lay sge := ⟨fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, rfl, rfl, fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl⟩

end Homeros.Reader.Sq
