import HomerosProof.SaveT
import HomerosProof.Target

/-! # The program that saves once

`main` (at the end of fl.c) is told what to save, saves it and ends with the answer. -/

namespace Homeros.Reader.Sv

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv}

abbrev varsM : List (ident × type) := fl.fn.main.fn_vars
abbrev toldTy : List type := [tptr (tptr tschar), tptr (tptr tTx), tptr tulong, tptr tint, tptr (tptr tFid), tptr tint, tptr (tptr tschar), tptr tulong]
abbrev adr (i : Nat) (t : type) : expr := .Eaddrof (.Evar (idOf i) t) (tptr t)
kernel_rfl mainS_body : fl.body.main = .Ssequence
  (.Ssequence (skip1 (.Scall none (.Evar (idOf 167) (tfun toldTy .Tvoid)) [adr 124 (tptr tschar), adr 85 (tptr tTx), adr 78 tulong, adr 87 tint, adr 122 (tptr tFid), adr 138 tint, adr 139 (tptr tschar), adr 140 tulong]))
    (.Ssequence (skip1 (.Scall (some (idOf 189)) (.Evar (idOf 161) (tfun inplaceTy tint)) [.Evar (idOf 124) (tptr tschar), .Evar (idOf 85) (tptr tTx), .Evar (idOf 78) tulong, .Evar (idOf 87) tint, .Evar (idOf 122) (tptr tFid), .Evar (idOf 138) tint, .Evar (idOf 139) (tptr tschar), .Evar (idOf 140) tulong]))
      (.Sreturn (some (tmp 189 tint)))))
  (retI 0)

/-- `main`'s variables hold what `file_save` is to be called with. -/
structure ToldAt (a : Arg) (V : ident → block) (m : mem) : Prop where
  path : Mem.load Mptr m (V (idOf 124)) (zOfInt (0 : Nat)) = some (.Vptr a.pb (ofs 0))
  text : Mem.load Mptr m (V (idOf 85)) (zOfInt (0 : Nat)) = some (.Vptr a.xb (ofs 0))
  n : Mem.load .Mint64 m (V (idOf 78)) (zOfInt (0 : Nat)) = some (.Vlong (lr a.n))
  dos : Mem.load .Mint32 m (V (idOf 87)) (zOfInt (0 : Nat)) = some (Val.of_bool a.dos)
  id : Mem.load Mptr m (V (idOf 122)) (zOfInt (0 : Nat)) = some (.Vptr a.ib (ofs 0))
  force : Mem.load .Mint32 m (V (idOf 138)) (zOfInt (0 : Nat)) = some (Val.of_bool a.force)
  kept : Mem.load Mptr m (V (idOf 139)) (zOfInt (0 : Nat)) = some (.Vptr a.kb (ofs 0))
  ksz : Mem.load .Mint64 m (V (idOf 140)) (zOfInt (0 : Nat)) = some (.Vlong (lr a.ksz))

/-- The world: from the program's start (`init`) it asks for the save `a`, and does nothing to the files that the model does not know of. -/
def Told (O : Fs xi ge) (T : FText xi ge) (a : Arg) (init : mem → Prop) : Prop := ∀ V : ident → block, Calls xi ge (idOf 167) toldTy .Tvoid
  { pre := fun args m => args = [.Vptr (V (idOf 124)) (ofs 0), .Vptr (V (idOf 85)) (ofs 0), .Vptr (V (idOf 78)) (ofs 0), .Vptr (V (idOf 87)) (ofs 0), .Vptr (V (idOf 122)) (ofs 0), .Vptr (V (idOf 138)) (ofs 0), .Vptr (V (idOf 139)) (ofs 0), .Vptr (V (idOf 140)) (ofs 0)] ∧
      ∃ m₀ e, init m₀ ∧ Lcl ge m₀ varsM e m V
    post := fun _ m t _ m' => O.acts t = [] ∧ Only (fun _ _ => True) m m' ∧ ToldAt a V m' ∧ Pre O T a m' }

/-- What is so of the whole run: what was done is what one `file_save` did, and the program's answer is its answer. -/
def Saved (O : Fs xi ge) (T : FText xi ge) (a : Arg) (t : trace) (r : Lib.Integers.int) : Prop :=
  ∃ m t' m', O.acts t = O.acts t' ∧ (saveSpec O T a).post (a.vals a.pb) m t' (.Vint r) m'

/-- An answer is a number. -/
theorem saved_int {O : Fs xi ge} {T : FText xi ge} {a : Arg} {args m t v m'} (h : (saveSpec O T a).post args m t v m') : ∃ r, v = .Vint r := by
  rcases h with ⟨_, -, -, -, ⟨_, -, h⟩ | ⟨_, _, _, -, -, -, h⟩⟩ | ⟨-, -, -, -, h, -⟩
  · rcases h with ⟨_, _, _, _, _, -, -, -, -, ⟨-, h⟩ | ⟨-, ⟨-, h⟩ | ⟨-, h⟩⟩⟩ | ⟨-, ⟨-, h⟩ | ⟨-, h⟩⟩ <;> exact ⟨_, h⟩
  · rcases h with ⟨_, _, -, h, -⟩ | ⟨-, ⟨-, h⟩ | ⟨h, -⟩⟩ <;> exact ⟨_, h⟩
  · exact ⟨_, h⟩

theorem mainS_ok (O : Fs xi ge) (T : FText xi ge) (a : Arg) {init : mem → Prop} (told : Told O T a init) (save : Calls xi ge (idOf 161) inplaceTy tint (saveSpec O T a)) :
    Satisfies xi ge (.Internal fl.fn.main) { pre := fun args m => args = [] ∧ init m, post := fun _ _ t v _ => ∃ r, v = .Vint r ∧ Saved O T a t r } := by
  let le0 := create_undef_temps fl.fn.main.fn_temps
  have hnd : (varsM.map Prod.fst).Nodup := by decide
  refine satisfies_internal (Entry := fun _ m₀ e le m => Entered ge m₀ varsM empty_env e m ∧ le = le0) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    obtain ⟨e, m1, ha, h⟩ := enter ge varsM m empty_env hnd
    exact ⟨e, le0, m1, ⟨norepet_of_nodup hnd, norepet_of_nodup (by decide), fun _ _ hx => (by cases hx), ha, rfl⟩, h, rfl⟩
  rintro args m₀ ⟨rfl, hi⟩
  rw [triple_iff_wp]
  rintro e le m₁ ⟨hE, rfl⟩
  obtain ⟨V, L0⟩ := lcl hE hnd
  have ea : ∀ {i : Nat} {t : type} {le m}, (idOf i, t) ∈ varsM → Exec.evalExpr ge e le m (adr i t) = some (.Vptr (V (idOf i)) (ofs 0)) := fun h => eval_addr' (L0.get _ h)
  have ev : ∀ {i : Nat} {t : type} {c : memory_chunk} {v : val} {le m}, (idOf i, t) ∈ varsM → access_mode t = .By_value c → Mem.load c m (V (idOf i)) (zOfInt (0 : Nat)) = some v → Exec.evalExpr ge e le m (.Evar (idOf i) t) = some v := fun h hc hl => by
    simp only [Exec.evalExpr, lval_var (L0.get _ h)]
    simp only [Exec.derefLoc, hc]; exact hl
  rw [fl.fn.main.fn_body_eq, mainS_body]
  apply wp_seq; apply wp_seq
  refine wp_calls (told V) (L0.none _ (by decide)) (argsC (ea (by decide)) rfl (argsC (ea (by decide)) rfl (argsC (ea (by decide)) rfl (argsC (ea (by decide)) rfl (argsC (ea (by decide)) rfl (argsC (ea (by decide)) rfl
    (argsC (ea (by decide)) rfl (args1 (ea (by decide)) rfl)))))))) ⟨rfl, m₀, e, hi, L0⟩ ?_
  rintro t1 v1 m1 ⟨a1, w1, A, P⟩
  apply wp_seq
  refine wp_calls save (L0.none _ (by decide)) (argsC (ev (by decide) rfl A.path) rfl (argsC (ev (by decide) rfl A.text) rfl (argsC (ev (by decide) rfl A.n) rfl (argsC (ev (by decide) rfl A.dos) (by cases a.dos <;> rfl) (argsC (ev (by decide) rfl A.id) rfl
    (argsC (ev (by decide) rfl A.force) (by cases a.force <;> rfl) (argsC (ev (by decide) rfl A.kept) rfl (args1 (ev (by decide) rfl A.ksz) rfl)))))))) ⟨rfl, P⟩ ?_
  rintro t2 v m2 h
  obtain ⟨r, rfl⟩ := saved_int h
  have th : Thru (fun _ => False) (a.W O) m1 m2 := by
    rcases h with ⟨_, h⟩ | h
    · exact h.1
    · exact h.1
  obtain ⟨m3, f, -, -⟩ := L0.leave (W := fun _ _ => True) (m := m2) ((w1.trans ((Thru.only' th).mono fun _ _ _ => trivial)).mono fun _ _ _ => .inr trivial)
  exact wp_return_some (eval_tmp (opt_gss' _ _ _)) rfl f ⟨r, rfl, m1, t2, m2, by simp only [O.app, O.nil, a1, List.append_nil, List.nil_append], h⟩

#print axioms mainS_ok

end Homeros.Reader.Sv
