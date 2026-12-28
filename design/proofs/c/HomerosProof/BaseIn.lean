import HomerosProof.Base

/-! # `replay_base`: the state between its statements -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv}

/-! ## Temporaries -/

/-- What the temporaries hold, as far as it matters. -/
def Tmp (le : temp_env) (l : List (ident × val)) : Prop := ∀ x ∈ l, PTree.get x.1 le = some x.2

theorem Tmp.nil (le : temp_env) : Tmp le [] := fun _ h => by cases h
theorem Tmp.head {le l i v} (h : Tmp le ((i, v) :: l)) : PTree.get i le = some v := h _ (.head _)
theorem Tmp.tail {le l x} (h : Tmp le (x :: l)) : Tmp le l := fun y hy => h y (.tail _ hy)
theorem Tmp.set {le l} (h : Tmp le l) (i : ident) (v : val) (hi : (l.map Prod.fst).contains i = false) : Tmp (PTree.set i v le) l := fun x hx => by
  rw [temps_gso _ _ (fun e => by
    have : (l.map Prod.fst).contains i = true := by simp only [List.contains_iff_mem]; exact e ▸ List.mem_map_of_mem hx
    rw [hi] at this; cases this)]
  exact h x hx
theorem Tmp.put {le l} (h : Tmp le l) (i : ident) (v : val) (hi : (l.map Prod.fst).contains i = false) : Tmp (PTree.set i v le) ((i, v) :: l) := fun x hx => by
  cases hx with
  | head => exact temps_gss _ _ _
  | tail _ hx => exact h.set i v hi x hx

/-! ## The variables in memory -/

inductive Vr | m | pl | f | len | h | mt | st | s | c
  deriving DecidableEq

def Vr.id : Vr → ident
  | m => VM | pl => VPL | f => VF | len => VLEN | h => HH | mt => VMT | st => VST | s => VS | c => VID
def Vr.ty : Vr → type
  | m => tarray tschar 8 | f | h => tarray tulong 4 | pl | len => tulong | mt => tlong | st | s => tuint | c => tId
def Vr.size : Vr → Nat
  | m | pl | len | mt => 8 | f | h => 32 | st | s => 4 | c => 40

/-- They are in the blocks `V`, all different. -/
structure InEnv (e : env) (V : Vr → block) : Prop where
  get : ∀ v : Vr, PTree.get v.id e = some (V v, v.ty)
  none : ∀ i, i ∉ [VM, VPL, VF, VLEN, HH, VMT, VST, VS, VID] → PTree.get i e = none
  inj : ∀ v w, V v = V w → v = w

/-- `r`'s place, the journal's block, `errno`'s and
`MAGIC`'s, and what else may be written (the file's name, later on). -/
structure Out where
  (r j err g : block) (ro : Nat) (X : block → Z → Prop)

structure Rooms (M : mem) (V : Vr → block) (O : Out) : Prop where
  v : ∀ v : Vr, Room M (V v) 0 v.size
  err : Room M O.err 0 4

structure Far (V : Vr → block) (O : Out) : Prop where
  r : ∀ v, V v ≠ O.r
  j : ∀ v, V v ≠ O.j
  err : ∀ v, V v ≠ O.err
  er : O.err ≠ O.r
  ej : O.err ≠ O.j
  g : ∀ v, V v ≠ O.g
  gr : O.g ≠ O.r
  ge : O.g ≠ O.err
  x : ∀ b i, O.X b i → b ≠ O.j ∧ b ≠ O.g ∧ b ≠ O.r ∧ ∀ v, V v ≠ b

/-- Where the function writes before it takes the text: its variables, `*r` and `errno`. -/
def Mine (V : Vr → block) (O : Out) (b : block) (i : Z) : Prop := (∃ v, b = V v) ∨ Span O.r O.ro 24 b i ∨ b = O.err ∨ O.X b i

theorem not_in {α β : Type} [BEq α] [LawfulBEq α] {l : List (α × β)} {a : α} (h : (l.map Prod.fst).contains a = false) : ∀ x ∈ l, x.1 ≠ a := fun x hx e => by
  have : (l.map Prod.fst).contains a = true := by simp only [List.contains_iff_mem]; exact e ▸ List.mem_map_of_mem hx
  rw [h] at this; cases this

/-- The state: from `m₁` only `Mine` was written; `s` is left to read; the
variables hold `vs`, the temporaries `ts`. -/
structure St (m₁ : mem) (V : Vr → block) (O : Out) (m : mem) (so : Nat) (s : List UInt8) (k : Bool) (vs : List (Vr × List UInt8)) : Prop where
  only : Only (Mine V O) m₁ m
  rd : Rd m O.r O.ro O.j so s k
  vs : ∀ x ∈ vs, Held m (V x.1) 0 x.2

section
variable {m₁ : mem} {V : Vr → block} {O : Out} {m : mem} {so : Nat} {s : List UInt8} {k : Bool} {vs : List (Vr × List UInt8)}

/-- After a write in the variable `v`. -/
theorem St.step (h : St m₁ V O m so s k vs) (hF : Far V O) (hi : ∀ v w, V v = V w → v = w) {m' : mem} {v : Vr} {o n : Nat} (hW : Wrote (V v) o n m m')
    (hv : (vs.map Prod.fst).contains v = false) : St m₁ V O m' so s k vs := by
  have hr := (hF.r v).symm
  have hj := (hF.j v).symm
  exact ⟨h.only.trans (hW.mono fun _ _ h => .inl ⟨v, h.1⟩), ⟨hW.load h.rd.p (n := 8) rfl fun _ _ h => hr h.1, hW.load h.rd.n (n := 8) rfl fun _ _ h => hr h.1,
    hW.load h.rd.ok (n := 4) rfl fun _ _ h => hr h.1, h.rd.room.keep hW, h.rd.src.only hW fun _ _ h => hj h.1, h.rd.apart, h.rd.align, h.rd.fit, h.rd.fits⟩,
    fun x hx => (h.vs x hx).only hW fun _ _ h => not_in hv x hx (hi _ _ h.1)⟩

theorem St.add (h : St m₁ V O m so s k vs) {v : Vr} {l : List UInt8} (hh : Held m (V v) 0 l) : St m₁ V O m so s k ((v, l) :: vs) :=
  ⟨h.only, h.rd, fun x hx => by cases hx with | head => exact hh | tail _ hx => exact h.vs x hx⟩

theorem St.sub (h : St m₁ V O m so s k vs) {ws : List (Vr × List UInt8)} (hs : ∀ x ∈ ws, x ∈ vs) : St m₁ V O m so s k ws :=
  ⟨h.only, h.rd, fun x hx => h.vs x (hs x hx)⟩
end

/-! ## Single statements -/

section
variable {f : function} {Q : Post} {e : env} {le : temp_env} {m m₁ : mem} {V : Vr → block} {O : Out} {so : Nat} {s : List UInt8} {k : Bool}
  {vs : List (Vr × List UInt8)} {ts : List (ident × val)}

theorem St.p (hl : Layout ge) (h : St m₁ V O m so s k vs) (gR : PTree.get R le = some (.Vptr O.r (ofs O.ro))) :
    Exec.evalExpr ge e le m pE = some (.Vptr O.j (ofs so)) := by
  have hf := h.rd.fit
  rw [rval (e := e) (m := m) (t := tptr tschar) (isRd_star gR) hl.p rfl (by omega)]; exact h.rd.p
theorem St.n (hl : Layout ge) (h : St m₁ V O m so s k vs) (gR : PTree.get R le = some (.Vptr O.r (ofs O.ro))) :
    Exec.evalExpr ge e le m nE = some (.Vlong (lr s.length)) := by
  have hf := h.rd.fit
  rw [rval (e := e) (m := m) (t := tulong) (isRd_star gR) hl.n rfl (by omega)]; exact h.rd.n
theorem St.ok (hl : Layout ge) (h : St m₁ V O m so s k vs) (gR : PTree.get R le = some (.Vptr O.r (ofs O.ro))) :
    Exec.evalExpr ge e le m kE = some (.Vint (ir (if k then 1 else 0))) := by
  have hf := h.rd.fit
  rw [rval (e := e) (m := m) (t := tint) (isRd_star gR) hl.ok rfl (by omega)]; exact h.rd.ok
theorem St.nok (hl : Layout ge) (h : St m₁ V O m so s k vs) (gR : PTree.get R le = some (.Vptr O.r (ofs O.ro))) :
    Exec.evalExpr ge e le m noOk = some (Val.of_bool (!k)) := eval_un (h.ok hl gR) (by cases k <;> rfl)

/-- A variable's number. -/
theorem eval_v64 {i : ident} {b : block} {l : List UInt8} (hi : PTree.get i e = some (b, tulong)) (h : Held m b 0 l) (hl : l.length = 8) :
    Exec.evalExpr ge e le m (.Evar i tulong) = some (.Vlong (lr (num l))) := by
  rw [show Exec.evalExpr ge e le m (.Evar i tulong) = Mem.load .Mint64 m b (zOfInt (0 : Nat)) by simp only [Exec.evalExpr, lval_var hi]; rfl]
  exact h.load64 hl rfl

theorem eval_v32 {i : ident} {b : block} {l : List UInt8} (hi : PTree.get i e = some (b, tuint)) (h : Held m b 0 l) (hl : l.length = 4) :
    Exec.evalExpr ge e le m (.Evar i tuint) = some (.Vint (ir (num l))) := by
  rw [eval_var hi]; exact h.load32 hl rfl

theorem eval_addr' {i : ident} {t : type} {b : block} (h : PTree.get i e = some (b, t)) :
    Exec.evalExpr ge e le m (addr i t) = some (.Vptr b (ofs 0)) := eval_addr h

theorem eval_array {i : ident} {t : type} {n : Z} {b : block} (h : PTree.get i e = some (b, .Tarray t n at0)) :
    Exec.evalExpr ge e le m (.Evar i (.Tarray t n at0)) = some (.Vptr b (ofs 0)) := by
  simp only [Exec.evalExpr, lval_var h]; rfl

/-- `take(r, out, n)`, `out` one of the variables. -/
theorem wp_takeR {rest : statement} {out sz : expr} {vo vn : val} {v : Vr} {n : Nat} (ht : takeFn xi ge) (hV : InEnv e V) (hF : Far V O) (h : St m₁ V O m so s k vs)
    (gR : PTree.get R le = some (.Vptr O.r (ofs O.ro))) (ho : Exec.evalExpr ge e le m out = some vo)
    (hoc : sem_cast vo (typeof out) (tptr .Tvoid) m = some (.Vptr (V v) (ofs 0))) (hn : Exec.evalExpr ge e le m sz = some vn)
    (hnc : sem_cast vn (typeof sz) tulong m = some (.Vlong (lr n))) (hw : Room m₁ (V v) 0 n) (hv : (vs.map Prod.fst).contains v = false) (hn64 : n < 2 ^ 64)
    (hyes : ∀ m', k = true → n ≤ s.length → St m₁ V O m' (so + n) (s.drop n) true ((v, s.take n) :: vs) → Wp xi ge f rest Q e le m')
    (hno : ∀ m', after s k n = false → St m₁ V O m' so s false vs → (∀ l, Held m (V v) 0 l → Held m' (V v) 0 l) → Wp xi ge f rest Q e le m') :
    Wp xi ge f (.Ssequence (takeR out sz) rest) Q e le m := by
  apply wp_seq
  refine wp_calls (ht O.r O.ro O.j so s k (V v) 0 n) (hV.none _ (by decide)) (argsC (eval_tmp gR) rfl (argsC ho hoc (args1 hn hnc)))
    ⟨rfl, h.rd, hw.keep h.only, hF.r v, hF.j v, by omega⟩ ?_
  rintro t v' m' ⟨rfl, hO, hR⟩
  show Wp xi ge f rest Q e le m'
  have hO' : Only (Mine V O) m₁ m' := h.only.trans (hO.mono fun c i h => h.elim (fun h => .inr (.inl h)) fun h => .inl ⟨v, h.1⟩)
  have hh : ∀ x ∈ vs, Held m' (V x.1) 0 x.2 := fun x hx =>
    (h.vs x hx).only hO fun _ _ h => h.elim (fun h => hF.r _ h.1) fun h => not_in hv x hx (hV.inj _ _ h.1)
  by_cases ha : after s k n = true
  · rw [ha] at hR
    have ha : k = true ∧ n ≤ s.length := by simpa [after] using ha
    refine hyes m' ha.1 ha.2 ⟨hO', hR.1, fun x hx => ?_⟩
    cases hx with
    | head => exact hR.2
    | tail _ hx => exact hh x hx
  · have ha := Bool.eq_false_iff.2 ha
    rw [ha] at hR
    exact hno m' ha ⟨hO', hR.1, hh⟩ hR.2
end

end Homeros.Reader
