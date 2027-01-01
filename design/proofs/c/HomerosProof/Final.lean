import HomerosProof.Main
import CompCert4Lean.Driver.ClightCompiler

/-! # u16.c, from its specification to x86-64 assembly

`u16_correct`: whatever assembly the compiler makes of `c/u16.c` with
`c/main.c`, on every line of bytes and every column it ends, returns 0 and
writes `units` and `byteOf`, the UTF-16 length and the byte of that column. -/

namespace Homeros

open CompCert4Lean CompCert4Lean.Common.Smallstep CompCert4Lean.Common.Behaviors CompCert4Lean.Common.Events
open CompCert4Lean.Common.Values CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memory CompCert4Lean.Common.AST
open CompCert4Lean.Cfrontend.Clight CompCert4Lean.Lib.Integers
open CompCert4Lean.Foundation.Numbers.Rocq.Coq
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Source
open NautyVerified.Statement (xi writes Consistent)

/-- The compiler's proof, for this program. -/
theorem backward (tp : X86.Asm.program) (hc : Build.compile prog.fresh prog.program = .ok tp) :
    backward_simulation (Cfrontend.Clight.semantics2 xi prog.locals) (X86.Asm.semantics Build.config xi tp) := by
  have hcomp : Driver.Compiler.transf_c_program false Build.config (Prototype.selectionFor Build.config)
      Build.inlining (Allocator.regalloc Build.config .empty) Prototype.enumeration
      (Source.freshContext prog.fresh) prog.program = .OK tp := by
    unfold Build.compile at hc
    split at hc
    · cases hc; assumption
    · cases hc
  exact Driver.Compiler.transf_c_program_clight_correct false Build.config _ _ _ _ _ xi _ _ _ tp hcomp
    prog.clight_eq (prog.locals_eq Build.config.options Build.config.x86_64ABI Build.config.relocation)

/-- No global variable has an initial value the loader could not place. -/
def noVars (p : Cfrontend.Clight.program) : Bool := p.prog_defs.all fun d => match d.2 with | .Gfun _ => true | .Gvar _ => false
kernel_rfl noVars_prog : noVars prog.locals = true

theorem init_mem : ∃ m, Genv.init_mem (Cfrontend.Ctypes.program_of_program prog.locals) = some m := by
  refine Genv.init_mem_exists _ _ _ fun id v hm => ?_
  have := List.all_eq_true.1 noVars_prog _ hm
  exact absurd this (by simp)

theorem star_of_steps {s s' : state} {t : trace} (h : Steps xi pge s t s') :
    star (Statement.LP prog.locals).step (Statement.LP prog.locals).globalenv s t s' := by
  induction h with
  | refl s => exact .star_refl s
  | step hs _ ih => exact .star_step _ _ _ _ _ _ hs ih rfl

/-- What the program is given: the line's length, its bytes, the column. -/
def input (s : List UInt8) (c : Nat) : List Int := (s.length : Int) :: ints s ++ [(c : Int)]

theorem u16_correct (tp : X86.Asm.program) (hc : Build.compile prog.fresh prog.program = .ok tp)
    (s : List UInt8) (c : Nat) (hs : s.length < 2 ^ 63) (hcol : c < 2 ^ 63) :
    ∀ beh, program_behaves (X86.Asm.semantics Build.config xi tp) beh → Consistent (input s c) beh →
      ∃ t, beh = .Terminates t (Lib.Integers.Int.repr .Z0) ∧ writes t = [(U16.units s : Int), (U16.byteOf s c : Int)] := by
  refine Statement.binary_of_backward (backward tp hc) ?_
  obtain ⟨m₀, hm⟩ := init_mem
  obtain ⟨t, v, m', hst, rfl, hio⟩ := main_ok s c [] m₀ ⟨rfl, hs, hcol⟩ .Kstop trivial
  exact ⟨.Callstate (.Internal prog.fn.main) [] .Kstop m₀, _, t, .intro _ _ m₀ hm sym_main fun_main rfl,
    star_of_steps hst, .intro _ m', hio.reads, hio.quiet, hio.writes⟩

/-- For a real string: its UTF-16 length, as Lean's own language server counts it. -/
theorem u16_string (tp : X86.Asm.program) (hc : Build.compile prog.fresh prog.program = .ok tp)
    (s : String) (c : Nat) (hs : s.utf8ByteSize < 2 ^ 63) (hcol : c < 2 ^ 63) :
    ∀ beh, program_behaves (X86.Asm.semantics Build.config xi tp) beh → Consistent (input s.toByteArray.data.toList c) beh →
      ∃ t, beh = .Terminates t (Lib.Integers.Int.repr .Z0) ∧
        writes t = [(Lean.String.utf16Length s : Int), (U16.byteOf s.toByteArray.data.toList c : Int)] := by
  rw [← U16.units_string]
  exact u16_correct tp hc _ c (by simpa using hs) hcol

end Homeros
