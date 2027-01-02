import HomerosProof.SMain
import HomerosProof.JFinal

/-! # Saving, from its specification to x86-64 assembly

`save_correct`: whatever assembly the compiler makes of src/file/eol.c and src/file/file.c, with a `main` that saves once as it is
told, all it can do is what one `file_save` of the model does; so (`save_asm`) at every moment, between any two calls to the
system, killed there or after a power cut there, the disk holds the new text, or one that was there, or a copy that has one.
For every world that is `Fixed` and as `Outside` says. -/

namespace Homeros.Reader.Sv

open CompCert4Lean CompCert4Lean.Common.Smallstep CompCert4Lean.Common.Behaviors CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Values CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memory CompCert4Lean.Common.AST
open CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Ctypes CompCert4Lean.Lib.Integers
open CompCert4Lean.Foundation.Numbers.Rocq.Coq
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source
open Homeros.Disk

/-- The program's functions and variables. -/
def fge : genv := Cfrontend.Clight.globalenv fl.locals

theorem fbackward (xi : ExternalCalls) (tp : X86.Asm.program) (hc : Build.compile fl.fresh fl.program = .ok tp) : backward_simulation (Homeros.LX xi fl.locals) (X86.Asm.semantics Build.config xi tp) := by
  have hcomp : Driver.Compiler.transf_c_program false Build.config (Prototype.selectionFor Build.config)
      Build.inlining (Allocator.regalloc Build.config .empty) Prototype.enumeration (Source.freshContext fl.fresh) fl.program = .OK tp := by
    unfold Build.compile at hc
    split at hc
    · cases hc; assumption
    · cases hc
  exact Driver.Compiler.transf_c_program_clight_correct false Build.config _ _ _ _ _ xi _ _ _ tp hcomp
    fl.clight_eq (fl.locals_eq Build.config.options Build.config.x86_64ABI Build.config.relocation)

kernel_rfl fsz : sizeof fge.genv_cenv tFid = zOfInt 40
kernel_rfl ssz : sizeof fge.genv_cenv tSt = zOfInt 144
kernel_rfl fal : alignof_blockcopy fge.genv_cenv tFid = zOfInt 8
set_option maxRecDepth 100000 in
theorem slay : SLayout fge := ⟨fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, fsz, ssz⟩
set_option maxRecDepth 100000 in
theorem slay2 : SLayout2 fge := ⟨fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, fal⟩

kernel_rfl f1 : Genv.find_symbol fge.genv_genv (idOf 102) = some (bl 80)
kernel_rfl g1 : Genv.find_funct fge.genv_genv (.Vptr (bl 80) Ptrofs.zero) = some (.Internal fl.fn.file_text_read)
kernel_rfl f2 : Genv.find_symbol fge.genv_genv (idOf 133) = some (bl 109)
kernel_rfl g2 : Genv.find_funct fge.genv_genv (.Vptr (bl 109) Ptrofs.zero) = some (.Internal fl.fn.ident)
kernel_rfl f3 : Genv.find_symbol fge.genv_genv (idOf 140) = some (bl 112)
kernel_rfl g3 : Genv.find_funct fge.genv_genv (.Vptr (bl 112) Ptrofs.zero) = some (.Internal fl.fn.file_move)
kernel_rfl f4 : Genv.find_symbol fge.genv_genv (idOf 142) = some (bl 123)
kernel_rfl g4 : Genv.find_funct fge.genv_genv (.Vptr (bl 123) Ptrofs.zero) = some (.Internal fl.fn.file_write_all)
kernel_rfl f5 : Genv.find_symbol fge.genv_genv (idOf 143) = some (bl 113)
kernel_rfl g5 : Genv.find_funct fge.genv_genv (.Vptr (bl 113) Ptrofs.zero) = some (.Internal fl.fn.write_text)
kernel_rfl f6 : Genv.find_symbol fge.genv_genv (idOf 146) = some (bl 114)
kernel_rfl g6 : Genv.find_funct fge.genv_genv (.Vptr (bl 114) Ptrofs.zero) = some (.Internal fl.fn.copy_fd)
kernel_rfl f7 : Genv.find_symbol fge.genv_genv (idOf 159) = some (bl 115)
kernel_rfl g7 : Genv.find_funct fge.genv_genv (.Vptr (bl 115) Ptrofs.zero) = some (.Internal fl.fn.save_in_place)
kernel_rfl f8 : Genv.find_symbol fge.genv_genv (idOf 164) = some (bl 116)
kernel_rfl g8 : Genv.find_funct fge.genv_genv (.Vptr (bl 116) Ptrofs.zero) = some (.Internal fl.fn.target)
kernel_rfl f9 : Genv.find_symbol fge.genv_genv (idOf 171) = some (bl 117)
kernel_rfl g9 : Genv.find_funct fge.genv_genv (.Vptr (bl 117) Ptrofs.zero) = some (.Internal fl.fn.file_save)
kernel_rfl f10 : Genv.find_symbol fge.genv_genv fl.locals.prog_main = some (bl 132)
kernel_rfl g10 : Genv.find_funct_ptr fge.genv_genv (bl 132) = some (.Internal fl.fn.main)

/-- What file.c asks of the functions outside it, and of the system. -/
structure Outside (xi : ExternalCalls) where
  O : Fs xi fge
  T : FText xi fge
  A : Ask O
  S : AskS O
  N : AskT O

/-- Every call inside file.c is to a function that keeps its promise. -/
theorem save_fn {xi} (E : Outside xi) (a : Arg) : Calls xi fge (idOf 171) inplaceTy tint (saveSpec E.O E.T a) := by
  have hr : treadFn E.T := fun xb tx pb n p dos b cap => ⟨_, _, f1, g1, rfl, tread_ok E.T xb tx pb n p dos b cap⟩
  have hw : writeFn E.O := fun fd i o b p s => ⟨_, _, f4, g4, rfl, write_ok E.O fd i o b p s⟩
  have N : Fns E.O E.T := ⟨fun fa i oa fb j o => ⟨_, _, f6, g6, rfl, copy_ok' E.O E.A.pread hw fa i oa fb j o⟩,
    fun fd i o xb tx n dos wb => ⟨_, _, f5, g5, rfl, wtext_ok E.O E.T hr hw fd i o xb tx n dos wb⟩, fun sb ib x => ⟨_, _, f2, g2, rfl, ident_ok slay sb ib x⟩⟩
  exact ⟨_, _, f9, g9, rfl, save_ok E.O E.T E.A E.S slay slay2 N (fun tb pb t p => ⟨_, _, f3, g3, rfl, move_ok E.O E.S slay tb pb t p⟩)
    (fun a' => ⟨_, _, f7, g7, rfl, inplace_ok E.O E.T E.A slay N a'⟩) (fun pb rb p => ⟨_, _, f8, g8, rfl, target_ok E.O E.N pb rb p⟩) a⟩

/-- The memory the program starts from. -/
def Start (m : mem) : Prop := Genv.init_mem (program_of_program fl.locals) = some m

kernel_rfl finit : (Genv.init_mem (program_of_program fl.locals)).isSome = true
kernel_rfl fvols : (fl.locals.prog_defs.all fun d => match d.2 with | .Gfun _ => true | .Gvar v => !v.gvar_volatile) = true

theorem fcalm : Homeros.Calm fl.locals := by
  intro b
  unfold Genv.block_is_volatile
  split
  · rfl
  · rename_i gv h
    obtain ⟨id, hm⟩ := Genv.find_def_inversion _ _ _ _ _ ((Genv.find_var_info_iff _ _ _ _ _).1 h)
    have := List.all_eq_true.1 fvols _ hm
    simpa using this

theorem fstar {xi : ExternalCalls} {s s' : state} {t : trace} (h : Steps xi fge s t s') : Homeros.XStar xi fl.locals s t s' := by
  induction h with
  | refl s => exact .star_refl s
  | step hs _ ih => exact .star_step _ _ _ _ _ _ hs ih rfl

theorem save_correct {xi : ExternalCalls} (hF : Homeros.Fixed xi) (E : Outside xi) {a : Arg} (D : Told E.O E.T a Start) (tp : X86.Asm.program) (ht : Build.compile fl.fresh fl.program = .ok tp) :
    ∃ t r, Saved E.O E.T a t r ∧ ∀ beh, program_behaves (X86.Asm.semantics Build.config xi tp) beh → beh = .Terminates t r := by
  obtain ⟨m₀, hm⟩ := Option.isSome_iff_exists.1 finit
  obtain ⟨t, v, m', hst, r, rfl, hs⟩ := mainS_ok E.O E.T a D (save_fn E a) [] m₀ ⟨rfl, hm⟩ .Kstop trivial
  exact ⟨t, r, hs, Homeros.binary_one hF fcalm (fbackward xi tp ht) (.intro _ _ m₀ hm f10 g10 rfl) (fstar hst) (.intro _ m')⟩

/-- **Saving's promise, of the machine code.**  The program ends with an answer.  Either it did nothing and says that it failed (3), or for the file `rl` that the name
leads to, whatever the disk `w` held and whatever other programs do to it in between: stop it after any of its calls (`l1`), and what is on the disk then, killed or
after a power cut, is `Safe`, and of the files that lost their name to it each is the one the editor had loaded (unless the file system cannot exchange
two names); and its answer is true (`Tells`): saved (0, or 2 with a copy kept) is there, also after a power cut; 4 is there, but its directory did not
sync; changed (1), what is there was never this program's. -/
theorem save_asm {xi : ExternalCalls} (hF : Homeros.Fixed xi) (E : Outside xi) {a : Arg} (D : Told E.O E.T a Start) (tp : X86.Asm.program) (ht : Build.compile fl.fresh fl.program = .ok tp) :
    ∀ beh, program_behaves (X86.Asm.semantics Build.config xi tp) beh → ∃ t r, beh = .Terminates t r ∧ (E.O.acts t = [] ∧ r = ir 3 ∨ ∃ rl, ∀ w, Begins rl w →
      (∀ l1 w1, l1 <+: E.O.acts t → Did rl w l1 w1 → a.force = false → Safe rl a.new w1 ∧ (w1.blind = false → ∀ g ∈ w1.gone, a.seen = some g.id)) ∧
      ∀ w1, Did rl w (E.O.acts t) w1 → Tells rl a.new (E.O.acts t) (.Vint r) w1) := by
  obtain ⟨t, r, ⟨m, t', m', e, h⟩, hb⟩ := save_correct hF E D tp ht
  refine fun beh hbeh => ⟨t, r, hb beh hbeh, ?_⟩
  have := save_safe E.O E.T a h
  simp only [Common.Values.val.Vint.injEq] at this
  rw [e]; exact this

#print axioms save_correct
#print axioms save_asm

end Homeros.Reader.Sv
