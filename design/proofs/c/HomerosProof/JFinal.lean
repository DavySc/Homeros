import HomerosProof.JMain
import HomerosProof.Fixed
import CompCert4Lean.Driver.ClightCompiler

/-! # The crash journal, from its specification to x86-64 assembly

`journal_correct`: whatever assembly the compiler makes of src/str/str.c and src/file/journal.c, with a `main` that calls the
journal as it is told, all it can do is an `Evening`: at every moment, between any two bytes written, the file is one from
which the journal gives back the text (`journal_kill`).  For every world that is `Fixed` and as `Outside` says. -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Common.Smallstep CompCert4Lean.Common.Behaviors CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Values CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memory CompCert4Lean.Common.AST
open CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Ctypes CompCert4Lean.Lib.Integers
open CompCert4Lean.Foundation.Numbers.Rocq.Coq
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

/-- The program's functions and variables. -/
def jge : genv := Cfrontend.Clight.globalenv jr.locals

/-! ## The compiler's proof, for this program -/

theorem jbackward (xi : ExternalCalls) (tp : X86.Asm.program) (hc : Build.compile jr.fresh jr.program = .ok tp) : backward_simulation (Homeros.LX xi jr.locals) (X86.Asm.semantics Build.config xi tp) := by
  have hcomp : Driver.Compiler.transf_c_program false Build.config (Prototype.selectionFor Build.config)
      Build.inlining (Allocator.regalloc Build.config .empty) Prototype.enumeration (Source.freshContext jr.fresh) jr.program = .OK tp := by
    unfold Build.compile at hc
    split at hc
    · cases hc; assumption
    · cases hc
  exact Driver.Compiler.transf_c_program_clight_correct false Build.config _ _ _ _ _ xi _ _ _ tp hcomp
    jr.clight_eq (jr.locals_eq Build.config.options Build.config.x86_64ABI Build.config.relocation)

/-! ## The layouts, the calls and the start -/

abbrev bl (n : Nat) : block := PArith.BinPos.Pos.of_nat n

kernel_rfl vsize : sizeof jge.genv_cenv tV = zOfInt 16
theorem vlay : VLayout jge := ⟨fun _ _ => rfl, fun _ _ => rfl, vsize⟩
theorem jlay : JLayout jge := ⟨fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl⟩
theorem ilay : IdLayout jge := ⟨fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, rfl, rfl⟩
kernel_rfl tsize : sizeof jge.genv_cenv tTold = zOfInt 96
set_option maxRecDepth 100000 in
theorem tlay : TLayout jge := ⟨fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, tsize⟩

kernel_rfl f1 : Genv.find_symbol jge.genv_genv jr.id.str_hash = some (bl 86)
kernel_rfl g1 : Genv.find_funct jge.genv_genv (.Vptr (bl 86) Ptrofs.zero) = some (.Internal jr.fn.str_hash)
kernel_rfl f2 : Genv.find_symbol jge.genv_genv jr.id.sum_text = some (bl 113)
kernel_rfl g2 : Genv.find_funct jge.genv_genv (.Vptr (bl 113) Ptrofs.zero) = some (.Internal jr.fn.sum_text)
kernel_rfl f3 : Genv.find_symbol jge.genv_genv jr.id.sums = some (bl 112)
kernel_rfl g3 : Genv.find_funct jge.genv_genv (.Vptr (bl 112) Ptrofs.zero) = some (.Internal jr.fn.sums)
kernel_rfl f4 : Genv.find_symbol jge.genv_genv jr.id.append = some (bl 114)
kernel_rfl g4 : Genv.find_funct jge.genv_genv (.Vptr (bl 114) Ptrofs.zero) = some (.Internal jr.fn.append)
kernel_rfl f5 : Genv.find_symbol jge.genv_genv jr.id.journal_base = some (bl 125)
kernel_rfl g5 : Genv.find_funct jge.genv_genv (.Vptr (bl 125) Ptrofs.zero) = some (.Internal jr.fn.journal_base)
kernel_rfl f6 : Genv.find_symbol jge.genv_genv jr.id.journal_edit = some (bl 126)
kernel_rfl g6 : Genv.find_funct jge.genv_genv (.Vptr (bl 126) Ptrofs.zero) = some (.Internal jr.fn.journal_edit)
kernel_rfl f7 : Genv.find_symbol jge.genv_genv jr.id.journal_saved = some (bl 127)
kernel_rfl g7 : Genv.find_funct jge.genv_genv (.Vptr (bl 127) Ptrofs.zero) = some (.Internal jr.fn.journal_saved)
kernel_rfl f8 : Genv.find_symbol jge.genv_genv jr.id.journal_sync = some (bl 129)
kernel_rfl g8 : Genv.find_funct jge.genv_genv (.Vptr (bl 129) Ptrofs.zero) = some (.Internal jr.fn.journal_sync)
kernel_rfl f9 : Genv.find_symbol jge.genv_genv jr.locals.prog_main = some (bl 135)
kernel_rfl g9 : Genv.find_funct_ptr jge.genv_genv (bl 135) = some (.Internal jr.fn.main)

/-- What journal.c asks of the functions outside it, and of the system. -/
structure Outside (xi : ExternalCalls) where
  O : Sys xi jge
  T : TextLib xi jge
  copies : Copies xi jge
  strlen : lenFn xi jge
  read : readFn T

set_option maxRecDepth 100000 in
theorem funs {xi} (E : Outside xi) : Funs E.O E.T := by
  have hh : hashFn xi jge := fun b o s h => ⟨_, _, f1, g1, rfl, Hash.hash_ok b o s h⟩
  have h0 : hash0Fn xi jge := fun v h => ⟨_, _, f1, g1, rfl, hash0_ok v h⟩
  have ht : sumFn xi jge := fun hb ho sb so H s => ⟨_, _, f2, g2, rfl, sum_ok E.copies hb ho sb so H s⟩
  have hs : sumsFn xi jge := fun vb vo ps qs h => ⟨_, _, f3, g3, rfl, sums_ok vlay hh h0 vb vo ps qs h⟩
  have ha : appendFn E.O.toOs := fun jb x vb vo ps => ⟨_, _, f4, g4, rfl, append_ok E.O.toOs vlay jlay jb x vb vo ps⟩
  exact ⟨tlay, fun jb x ip ins pos ndel st => ⟨_, _, f6, g6, rfl, jedit_ok E.O.toOs vlay jlay ha hs jb x ip ins pos ndel st⟩,
    fun jb x g xb ib io p y tx d st => ⟨_, _, f5, g5, rfl, jbase_ok E.O E.T vlay jlay ilay ha hs E.read ht hh E.strlen jb x g xb ib io p y tx d st⟩,
    fun jb x => ⟨_, _, f7, g7, rfl, saved_ok E.O jlay jb x⟩, fun jb x name => ⟨_, _, f8, g8, rfl, sync_ok E.O jlay (fun _ _ => rfl) jb x name⟩⟩

/-- The memory `main` starts from: the program's own, and `main`'s variable. -/
def Start (cb : block) (m : mem) : Prop := ∃ m₀, Genv.init_mem (program_of_program jr.locals) = some m₀ ∧ Mem.alloc m₀ .Z0 (zOfInt 96) = (m, cb)

kernel_rfl init_some : (Genv.init_mem (program_of_program jr.locals)).isSome = true
kernel_rfl vols : (jr.locals.prog_defs.all fun d => match d.2 with | .Gfun _ => true | .Gvar v => !v.gvar_volatile) = true

theorem calm : Homeros.Calm jr.locals := by
  intro b
  unfold Genv.block_is_volatile
  split
  · rfl
  · rename_i gv h
    obtain ⟨id, hm⟩ := Genv.find_def_inversion _ _ _ _ _ ((Genv.find_var_info_iff _ _ _ _ _).1 h)
    have := List.all_eq_true.1 vols _ hm
    simpa using this

theorem star_of_steps' {xi : ExternalCalls} {s s' : state} {t : trace} (h : Steps xi jge s t s') : Homeros.XStar xi jr.locals s t s' := by
  induction h with
  | refl s => exact .star_refl s
  | step hs _ ih => exact .star_step _ _ _ _ _ _ hs ih rfl

theorem journal_correct {xi : ExternalCalls} (hF : Homeros.Fixed xi) (E : Outside xi) {file : List UInt8} {w₀ : Now} {cmds : List Cmd} (D : World E.O E.T file w₀ cmds Start)
    (hw : w₀.Ok file) (hc : Can file cmds w₀) (tp : X86.Asm.program) (ht : Build.compile jr.fresh jr.program = .ok tp) :
    ∃ t, Evening E.O file w₀ cmds D.x₀.fd t ∧ ∀ beh, program_behaves (X86.Asm.semantics Build.config xi tp) beh → beh = .Terminates t (Lib.Integers.Int.repr .Z0) := by
  obtain ⟨m₀, hm⟩ := Option.isSome_iff_exists.1 init_some
  obtain ⟨t, v, m', hst, rfl, he⟩ := main_ok (funs E) D hw hc [] m₀ ⟨rfl, fun cb m₁ h1 => ⟨m₀, hm, h1⟩⟩ .Kstop trivial
  exact ⟨t, he, Homeros.binary_one hF calm (jbackward xi tp ht) (.intro _ _ m₀ hm f9 g9 rfl) (star_of_steps' hst) (.intro _ m')⟩

/-- **The journal's promise, of the machine code.**  Kill the program at any moment: what is then in the journal's file (`d`),
read by the journal's own reader, or else the file itself, gives a text the editor had since the last save or good sync;
and if no sync failed, nor a cut after a save while a change was missing, it is the last text recorded or saved. -/
theorem journal_kill {xi : ExternalCalls} (hF : Homeros.Fixed xi) (E : Outside xi) {file : List UInt8} {w₀ : Now} {cmds : List Cmd} (D : World E.O E.T file w₀ cmds Start)
    (hw : w₀.Ok file) (hc : Can file cmds w₀) (tp : X86.Asm.program) (ht : Build.compile jr.fresh jr.program = .ok tp) :
    ∀ beh, program_behaves (X86.Asm.semantics Build.config xi tp) beh → ∃ t, beh = .Terminates t (Lib.Integers.Int.repr .Z0) ∧ ∀ d, Seen [] (E.O.ops D.x₀.fd t) d →
      ∃ cs w P ok Q, cs <+: cmds ∧ Goes file w₀ cs w P ok ∧ Maybe file P Q ∧ Q.s.disk = d ∧
        (Q.s.file ∈ Q.since ∨ ∃ g, Journal.given ckB ckE d = some (some g) ∧ g.text ∈ Q.since) ∧ (ok = true → Journal.found ckB ckE Q.s = some Q.s.last) := by
  obtain ⟨t, he, h⟩ := journal_correct hF E D hw hc tp ht
  exact fun beh hb => ⟨t, h beh hb, fun d hd => (he.moments d hd).kill hw⟩

#print axioms journal_correct
#print axioms journal_kill

end Homeros.Reader
