import HomerosProof.Ask

/-! # A function of file.c while it runs: its variables, what it may write, the descriptors that were open before it; and the small calls between -/

namespace Homeros.Reader.Sv

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv} {f : function} {Q : Post} {e : env} {le : temp_env} {m m' m₀ m₁ : mem}

/-- What does not change while the body runs.  `W`: what it may write outside its own variables. -/
structure Fr (O : Fs xi ge) (vars : List (ident × type)) (e : env) (m₀ m₁ : mem) (V : ident → block) (W : block → Z → Prop) : Prop where
  lcl : Lcl ge m₀ vars e m₁ V
  sig : Mem.valid_block m₀ O.sig
  err : Room m₀ O.err 0 4
  ne : O.err ≠ O.sig
  sys : ∀ b i, SysW O.sig O.err b i → W b i

/-- The memory at a moment of the body. -/
structure In (O : Fs xi ge) (vars : List (ident × type)) (m₀ m₁ : mem) (V : ident → block) (W : block → Z → Prop) (m : mem) : Prop where
  only : Only (Loc vars V W) m₁ m
  er : Er O.err m
  fds : ∀ g, O.open_ m₀ g ≠ none → O.open_ m g = O.open_ m₀ g

section
variable {O : Fs xi ge} {vars : List (ident × type)} {V : ident → block} {W : block → Z → Prop} (F : Fr O vars e m₀ m₁ V W)
include F

theorem Fr.verr : Mem.valid_block m₀ O.err := valid_room F.err (by omega)

theorem In.first (h : Er O.err m₀) : In O vars m₀ m₁ V W m₁ := ⟨Only.refl _ _, h.keep F.lcl.ent.only fun _ h => h, fun _ _ => by rw [O.keep' F.lcl.ent.only fun _ h => h]⟩

theorem In.sy (h : In O vars m₀ m₁ V W m) (s : Sy O m m') (hf : ∀ g, O.open_ m₀ g ≠ none → O.open_ m' g = O.open_ m g) : In O vars m₀ m₁ V W m' :=
  ⟨h.only.trans (s.only.mono fun _ _ h => .inr (F.sys _ _ h)), s.er h.er, fun g hg => (hf g hg).trans (h.fds g hg)⟩

theorem In.sy' (h : In O vars m₀ m₁ V W m) {b n} (s : Sy' O b n m m') (hb : ∃ x ∈ vars, b = V x.1) (hf : ∀ g, O.open_ m₀ g ≠ none → O.open_ m' g = O.open_ m g) : In O vars m₀ m₁ V W m' :=
  ⟨h.only.trans (s.only.mono fun _ _ h => h.elim (fun h => .inr (F.sys _ _ h)) fun h => .inl (by rw [h.1]; exact hb)), s.er h.er, fun g hg => (hf g hg).trans (h.fds g hg)⟩

/-- A write that is not the system's. -/
theorem In.wr (h : In O vars m₀ m₁ V W m) {b n} (w : Wrote b 0 n m m') (hb : (∃ x ∈ vars, b = V x.1) ∨ ∀ i, Within 0 n i → W b i) (h1 : b ≠ O.sig) (h2 : b ≠ O.err) : In O vars m₀ m₁ V W m' :=
  ⟨h.only.trans (w.mono fun _ _ h => by rw [h.1]; exact hb.imp id fun g => g _ h.2), h.er.keep w fun _ h => h2 h.1.symm, fun g hg => by rw [O.keep' w fun _ h => h1 h.1.symm]; exact h.fds g hg⟩

theorem Fr.var {x} (hx : x ∈ vars) : V x.1 ≠ O.sig ∧ V x.1 ≠ O.err := ⟨F.lcl.old F.sig hx, F.lcl.old F.verr hx⟩

theorem In.room (h : In O vars m₀ m₁ V W m) {x} (hx : x ∈ vars) {n : Nat} (hn : intOfZ (sizeof ge.genv_cenv x.2) = n) : Room m (V x.1) 0 n := F.lcl.room h.only hx hn

theorem In.rerr (h : In O vars m₀ m₁ V W m) : Room m O.err 0 4 := (F.err.keep F.lcl.ent.only).keep h.only

/-- An older block that nobody may write. -/
theorem In.load (h : In O vars m₀ m₁ V W m) {c : memory_chunk} {b : block} {o n : Nat} {v : val} (hl : Mem.load c m₀ b (zOfInt o) = some v) (hn : intOfZ (size_chunk c) = n) (hW : ∀ i, Within o n i → ¬ W b i) :
    Mem.load c m b (zOfInt o) = some v :=
  h.only.load (F.lcl.ent.only.load hl hn fun _ _ h => h) hn fun i hi h => h.elim (fun ⟨_, hx, h⟩ => F.lcl.old (valid_load hl) hx h.symm) (hW i hi)

theorem In.str (h : In O vars m₀ m₁ V W m) {b : block} {s : FPath} (hs : Str m₀ b s) (hb : Mem.valid_block m₀ b) (hW : ∀ i, ¬ W b i) : Str m b s := ⟨F.lcl.held h.only hs.1 hb fun i _ => hW i, hs.2⟩

theorem In.text (T : FText xi ge) (h : In O vars m₀ m₁ V W m) {xb : block} {tx : List UInt8} (hT : T.Is m₀ xb tx) (hW : ∀ b i, T.foot m₀ xb b → ¬ W b i) : T.Is m xb tx ∧ ∀ b, T.foot m xb b ↔ T.foot m₀ xb b := by
  refine T.keep hT (Mem.unchanged_on_trans _ _ _ _ (Mem.unchanged_on_implies _ _ _ _ F.lcl.ent.only.rest fun _ _ _ _ h => h) (Mem.unchanged_on_implies _ _ _ _ h.only.rest fun b i hb _ h => ?_))
  exact h.elim (fun ⟨_, hx, h⟩ => F.lcl.old (T.old hT hb) hx h.symm) (hW b i hb)

/-- Returning. -/
theorem In.leave (h : In O vars m₀ m₁ V W m) : ∃ m3, Mem.free_list m (blocks_of_env ge e) = some m3 ∧ Thru (fun _ => False) W m₀ m3 ∧ Er O.err m3 ∧ (∀ g, O.open_ m₀ g ≠ none → O.open_ m3 g = O.open_ m₀ g) ∧
    Mem.unchanged_on (fun b _ => Mem.valid_block m₀ b) m m3 := by
  obtain ⟨m3, h1, h2, h3⟩ := F.lcl.leave h.only
  have ho : O.open_ m3 = O.open_ m := (O.keep (Mem.unchanged_on_implies _ _ _ _ h2 fun b _ hb _ => by rw [hb]; exact F.sig)).2
  exact ⟨m3, h1, h3, h.er.elim fun x h => ⟨x, Mem.load_unchanged_on _ _ _ _ _ _ _ h2 (fun _ _ => F.verr) h⟩, fun g hg => by rw [ho]; exact h.fds g hg, h2⟩
end

/-! ## Steps of the model on the way to a return -/

/-- `Q` holds after `S` if what `S` does goes on where `t1` stopped. -/
theorem wp_after {s : statement} {R : trace → val → mem → Prop} (h : Wp xi ge f s { normal := fun _ _ _ _ => False, ret := R } e le m) (hq : ∀ t v m', R t v m' → Q.ret t v m') : Wp xi ge f s Q e le m :=
  wp_conseq (fun _ _ _ _ (h : False) => h.elim) (fun _ _ _ _ (h : False) => h.elim) (fun _ _ _ _ (h : False) => h.elim) hq h

/-! ## The small statements -/

abbrev eno (t : Nat) : statement := skip1 (.Scall (some (idOf t)) (.Evar (idOf 103) (tfun [] (tptr tint))) [])
abbrev enoE (t : Nat) : expr := .Ederef (tmp t (tptr tint)) tint
/-- `x = errno;` -/
abbrev errG (x t : Nat) : statement := .Ssequence (eno t) (.Sset (idOf x) (enoE t))
/-- `errno = x;` -/
abbrev errP (x t : Nat) : statement := .Ssequence (eno t) (.Sassign (enoE t) (tmp x tint))
abbrev closeS (c : Nat) : statement := skip1 (.Scall none (.Evar (idOf 121) (tfun [tint] tint)) [tmp c tint])
abbrev retI (n : Int) : statement := skip1 (.Sreturn (some (ci n tint)))

section
variable {O : Fs xi ge}

theorem wp_errG {x t : Nat} (hn : PTree.get (idOf 103) e = none) (h : Er O.err m) (hq : ∀ z, Q.normal E0 e (PTree.set (idOf x) (.Vint z) (PTree.set (idOf t) (.Vptr O.err (ofs 0)) le)) m) : Wp xi ge f (errG x t) Q e le m := by
  obtain ⟨z, h⟩ := h
  apply wp_seq
  refine wp_calls O.errno hn (vargs := []) rfl rfl ?_
  rintro t1 v1 m1 ⟨rfl, rfl, rfl⟩
  refine wp_set (v := .Vint z) ?_ (hq z)
  have : PTree.get (idOf t) (PTree.set (idOf t) (.Vptr O.err (ofs 0)) le) = some (.Vptr O.err (ofs 0)) := temps_gss _ _ _
  show Exec.evalExpr ge e (PTree.set (idOf t) (.Vptr O.err (ofs 0)) le) _ _ = _
  simp only [Exec.evalExpr, this]; exact h

theorem wp_errP {x t : Nat} {z : Lib.Integers.int} (hn : PTree.get (idOf 103) e = none) (hne : O.err ≠ O.sig) (hr : Room m O.err 0 4) (hx : PTree.get (idOf x) le = some (.Vint z)) (hxt : idOf x ≠ idOf t)
    (hq : ∀ m', Sy O m m' → O.open_ m' = O.open_ m → Q.normal E0 e (PTree.set (idOf t) (.Vptr O.err (ofs 0)) le) m') : Wp xi ge f (errP x t) Q e le m := by
  apply wp_seq
  refine wp_calls O.errno hn (vargs := []) rfl rfl ?_
  rintro t1 v1 m1 ⟨rfl, rfl, rfl⟩
  have g : PTree.get (idOf t) (PTree.set (idOf t) (.Vptr O.err (ofs 0)) le) = some (.Vptr O.err (ofs 0)) := temps_gss _ _ _
  obtain ⟨m', hs, hW, hl, -⟩ := store_ok (o := 0) .Mint32 (.Vint z) (n := 4) rfl hr rfl
  refine wp_assign (loc := O.err) (ofs := ofs 0) (bf := .Full) (v := .Vint z) (v2 := .Vint z) (m' := m') ?_ (eval_tmp ((temps_gso _ _ hxt).trans hx)) rfl ?_
    (hq m' ⟨hW.mono fun _ _ h => .inr h.1, fun _ => ⟨z, hl⟩⟩ (O.keep' hW fun _ h => hne h.1.symm))
  · show Exec.evalLvalue ge e (PTree.set (idOf t) (.Vptr O.err (ofs 0)) le) _ _ = _
    simp only [Exec.evalLvalue, Exec.evalExpr, g]
  · simp only [Exec.assignLoc, typeof, show access_mode tint = .By_value .Mint32 from rfl]; exact hs

theorem wp_close (A : Ask O) {c g : Nat} (hn : PTree.get (idOf 121) e = none) (hc : PTree.get (idOf c) le = some (.Vint (ir g))) {x : Nat × Nat} (ho : O.open_ m g = some x)
    (hq : ∀ t m', O.acts t = [] → Sy O m m' → (∀ h, h ≠ g → O.open_ m' h = O.open_ m h) → Q.normal t e le m') : Wp xi ge f (closeS c) Q e le m := by
  refine wp_calls (A.close g) hn (args1 (eval_tmp hc) rfl) ⟨rfl, _, ho⟩ ?_
  rintro t v m1 ⟨s, a, -, o⟩
  exact hq t m1 a s o

theorem wp_retI {n : Int} (hf : f.fn_return = tint) (h : ∃ m', Mem.free_list m (blocks_of_env ge e) = some m' ∧ Q.ret E0 (.Vint (ir n)) m') : Wp xi ge f (retI n) Q e le m :=
  wp_ret hf (by simp only [Exec.evalExpr]) rfl h
end

theorem ge0 {z : Int} (h1 : -2 ^ 31 ≤ z) (h2 : z < 2 ^ 31) : sem_binary_operation ge.genv_cenv .Oge (.Vint (ir z)) tint (.Vint (ir 0)) tint m = some (Val.of_bool (decide (0 ≤ z))) := by
  refine (rfl : _ = some (Val.of_bool (!Lib.Integers.Int.lt (ir z) (ir 0)))).trans ?_
  rw [ir_lt ⟨by omega, by omega⟩ ⟨by omega, by omega⟩]; congr 2; by_cases h : z < 0 <;> simp [h] <;> omega
theorem ltz {z : Int} (h1 : -2 ^ 31 ≤ z) (h2 : z < 2 ^ 31) : sem_binary_operation ge.genv_cenv .Olt (.Vint (ir z)) tint (.Vint (ir 0)) tint m = some (Val.of_bool (decide (z < 0))) := by
  refine (rfl : _ = some (Val.of_bool (Lib.Integers.Int.lt (ir z) (ir 0)))).trans ?_
  rw [ir_lt ⟨by omega, by omega⟩ ⟨by omega, by omega⟩]

end Homeros.Reader.Sv
