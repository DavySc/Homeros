import HomerosProof.PSplit5
import HomerosProof.Fixed

/-! # A script cut at GO, from its specification to x86-64 assembly

`main` (at the end of c/sp.c) is told a text and a part of it, cuts it with `sql_split`, and hands on what it got.  `split_asm`: whatever assembly the compiler makes
of src/sql/run.c with src/syntax/tsql_lex.h and that `main`, what is handed on is what Split.lean's `split` says, or "out of memory". -/


namespace Homeros.Reader.Sp

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open CompCert4Lean.Common.Smallstep CompCert4Lean.Common.Behaviors
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source
open Homeros.Split
open Homeros.Reader.Sv (nullP ld8)
open Homeros.Reader.Sq (ev_neg ev_ci Dat vp cp notP)

variable {xi : ExternalCalls} {ge : genv} {A : Sq.Out xi} {tb rb kb gb ob s1 s2 : block} {s : List UInt8} {e : env} {le : temp_env} {m m' m₀ m₁ : mem} {d d₀ : Dat} {cap : Nat} {bs : List Batch}

abbrev varsP : List (ident × type) := sp.fn.main.fn_vars
kernel_rfl mainP_body : sp.body.main = .Ssequence (.Ssequence
  (skip1 (.Scall none (.Evar (idOf 170) (tfun [tptr (tptr tTx), tptr tulong, tptr tulong, tptr (tptr tBs)] .Tvoid))
    [.Eaddrof (.Evar (idOf 2) (tptr tTx)) (tptr (tptr tTx)), .Eaddrof (.Evar (idOf 4) tulong) (tptr tulong), .Eaddrof (.Evar (idOf 12) tulong) (tptr tulong), .Eaddrof (.Evar (idOf 91) (tptr tBs)) (tptr (tptr tBs))]))
  (.Ssequence (.Ssequence
    (skip1 (.Scall (some (idOf 192)) (.Evar (idOf 99) (tfun [tptr tTx, tulong, tulong, tptr tBs] tsl)) [.Evar (idOf 2) (tptr tTx), .Evar (idOf 4) tulong, .Evar (idOf 12) tulong, .Evar (idOf 91) (tptr tBs)]))
    (.Scall none (.Evar (idOf 171) (tfun [tptr tBs, tsl] .Tvoid)) [.Evar (idOf 91) (tptr tBs), tmp 192 tsl])) (Homeros.Reader.Sv.retI 0))) (Homeros.Reader.Sv.retI 0)

/-- The blocks of the two string literals. -/
abbrev lit1 : block := bl 21
abbrev lit2 : block := bl 32

/-- The world: from the program's start (`init`) it gives a text `s` in `tb`, a part `a` to `z` of it, and batches of before (`bs`, in `d`) at `ob`.  It leaves the program's literals alone. -/
def ToldP (A : Sq.Out xi) (ge : genv) (tb ob : block) (s : List UInt8) (d : Dat) (cap : Nat) (bs : List Batch) (a z : Nat) (init : mem → Prop) : Prop := ∀ V : ident → block,
  Calls xi ge (idOf 170) [tptr (tptr tTx), tptr tulong, tptr tulong, tptr (tptr tBs)] .Tvoid
  { pre := fun args m => args = [.Vptr (V (idOf 2)) (ofs 0), .Vptr (V (idOf 4)) (ofs 0), .Vptr (V (idOf 12)) (ofs 0), .Vptr (V (idOf 91)) (ofs 0)] ∧ ∃ m₀ e, init m₀ ∧ Lcl ge m₀ varsP e m V
    post := fun _ m _ _ m' => Only (fun b _ => b ≠ lit1 ∧ b ≠ lit2) m m' ∧ ld8 m' (V (idOf 2)) (.Vptr tb (ofs 0)) ∧ ld8 m' (V (idOf 4)) (.Vlong (lr a)) ∧ ld8 m' (V (idOf 12)) (.Vlong (lr z)) ∧ ld8 m' (V (idOf 91)) (.Vptr ob (ofs 0)) ∧
      (∀ x ∈ varsP, Sq.Mine A tb m' (V x.1) ∧ V x.1 ≠ ob ∧ ¬ d.gone (V x.1)) ∧
      A.conn m' tb ∧ s.length < 2 ^ 31 ∧ a ≤ z ∧ z ≤ s.length ∧ Bat A tb m' ob d cap bs ∧ ∀ b, b = lit1 ∨ b = lit2 → Sq.Mine A tb m' b ∧ b ≠ ob ∧ ¬ d.gone b }

/-- What `sql_split` answers: no memory, the line of a GO it refuses, or the batches. -/
inductive Ans
  | memory
  | refused (line : Nat)
  | batches (bs : List Batch)
def Ans.val : Ans → val
  | .memory => .Vlong (lr (-1))
  | .refused n => .Vlong (lr n)
  | .batches _ => .Vlong (lr (0 : Nat))

/-- `got`, outside, is handed the answer, and the batches where they are; `G` says what it then does. -/
def GotP (A : Sq.Out xi) (ge : genv) (tb ob : block) (G : Ans → trace → Prop) : Prop := ∀ (r : Ans) d cap bs, Calls xi ge (idOf 171) [tptr tBs, tsl] .Tvoid
  { pre := fun args m => args = [.Vptr ob (ofs 0), r.val] ∧ Bat A tb m ob d cap bs ∧ ∀ bs', r = .batches bs' → bs = bs'
    post := fun _ m t _ m' => Only (fun _ _ => True) m m' ∧ G r t }

/-- The right answer for the bytes `a` to `z` of `s`. -/
def Right (s : List UInt8) (a z : Nat) (r : Ans) : Prop :=
  r = .memory ∨ r = if (split s z a a 1 true).2 = 0 then .batches (split s z a a 1 true).1 else .refused (split s z a a 1 true).2

theorem mainP_ok {G : Ans → trace → Prop} {a z : Nat} {init : mem → Prop} (hl : ∀ m, init m → Held m lit1 0 (ops ++ [0]) ∧ Held m lit2 0 (bads ++ [0])) (told : ToldP A ge tb ob s d cap bs a z init)
    (S : Calls xi ge (idOf 99) [tptr tTx, tulong, tulong, tptr tBs] tsl (splitSpec A tb ob lit1 lit2 s d cap bs a z)) (got : GotP A ge tb ob G) :
    Satisfies xi ge (.Internal sp.fn.main) { pre := fun args m => args = [] ∧ init m, post := fun _ _ t v _ => v = .Vint (ir 0) ∧ ∃ t1 t2 r, t = t1 ++ t2 ∧ Right s a z r ∧ G r t2 } := by
  refine Homeros.Reader.Sq.framed (by decide) (by decide) (by decide) ?_
  rintro args m₀ ⟨rfl, hi⟩
  refine ⟨_, rfl, fun e m₁ V L0 => ?_⟩
  have h1 : (idOf 2, tptr tTx) ∈ varsP := by decide
  have h2 : (idOf 4, tulong) ∈ varsP := by decide
  have h3 : (idOf 12, tulong) ∈ varsP := by decide
  have h4 : (idOf 91, tptr tBs) ∈ varsP := by decide
  have ev : ∀ {i : Nat} {t : type} {v : val} {le m}, (idOf i, t) ∈ varsP → access_mode t = .By_value .Mint64 → ld8 m (V (idOf i)) v → Exec.evalExpr ge e le m (.Evar (idOf i) t) = some v := fun h hc hl => by
    simp only [Exec.evalExpr, Homeros.Reader.lval_var (L0.get _ h)]
    simp only [Exec.derefLoc, hc]; exact hl
  rw [sp.fn.main.fn_body_eq, mainP_body]
  apply wp_seq; apply wp_seq
  refine wp_calls (told V) (L0.none _ (by decide)) (argsC (Homeros.Reader.eval_addr (L0.get _ h1)) rfl (argsC (Homeros.Reader.eval_addr (L0.get _ h2)) rfl (argsC (Homeros.Reader.eval_addr (L0.get _ h3)) rfl (args1 (Homeros.Reader.eval_addr (L0.get _ h4)) rfl)))) ⟨rfl, m₀, e, hi, L0⟩ ?_
  rintro t1 v1 m1 ⟨w1, l1, l2, l3, l4, hv, hc, hsm, haz, hz, hb, hlit⟩
  have lit : ∀ {b l}, b = lit1 ∨ b = lit2 → Held m₀ b 0 l → Lit A tb b l m1 := fun hb h =>
    ⟨(h.only L0.ent.only fun _ _ => id).only w1 fun _ _ q => hb.elim q.1 q.2, (hlit _ hb).1⟩
  apply wp_seq; apply wp_seq
  refine wp_calls S (L0.none _ (by decide)) (argsC (ev h1 rfl l1) rfl (argsC (ev h2 rfl l2) rfl (argsC (ev h3 rfl l3) rfl (args1 (ev h4 rfl l4) rfl))))
    ⟨rfl, hc, hsm, haz, hz, hb, lit (.inl rfl) (hl _ hi).1, lit (.inr rfl) (hl _ hi).2, (hlit _ (.inl rfl)).2.1, (hlit _ (.inr rfl)).2.1, (hlit _ (.inl rfl)).2.2, (hlit _ (.inr rfl)).2.2⟩ ?_
  rintro t2 v m2 ⟨-, d', cap', bs', -, st, hb', hr⟩
  have l4' : ld8 m2 (V (idOf 91)) (.Vptr ob (ofs 0)) := (hv _ h4).1.load (n := 8) st l4 rfl (hv _ h4).2.2 fun _ _ q => (hv _ h4).2.1 q.1
  obtain ⟨r, hrv, hR, hB⟩ : ∃ r : Ans, v = r.val ∧ Right s a z r ∧ ∀ b, r = .batches b → bs' = b := by
    rcases hr with rfl | ⟨h, rfl⟩ | ⟨h, rfl, rfl⟩
    · exact ⟨.memory, rfl, .inl rfl, nofun⟩
    · exact ⟨.refused _, rfl, .inr (by rw [ite_eq_right h]), nofun⟩
    · exact ⟨.batches _, rfl, .inr (by rw [ite_eq_left h]), fun _ q => by cases q; rfl⟩
  have hcast : sem_cast v tsl tsl m2 = some v := by subst hrv; cases r <;> rfl
  refine wp_calls' (got r d' cap' bs') (L0.none _ (by decide)) (argsC (ev h4 rfl l4') rfl (args1 (eval_tmp (Homeros.Reader.Sv.opt_gss' _ _ _)) hcast)) ⟨by rw [hrv], hb', hB⟩ ?_
  rintro t3 v3 m3 ⟨w3, hG⟩
  obtain ⟨m4, hf, -, -⟩ := Homeros.leave' L0.ent m3 fun i b t hi => by
    obtain ⟨x, hx, rfl, rfl⟩ : ∃ x ∈ varsP, V x.1 = b ∧ x.2 = t := by
      by_cases hx : i ∈ varsP.map Prod.fst
      · obtain ⟨x, hx', rfl⟩ := List.mem_map.1 hx
        rw [L0.get x hx'] at hi; cases hi; exact ⟨x, hx', rfl, rfl⟩
      · rw [L0.none i hx] at hi; cases hi
    intro o ho
    have hp := w1.perm _ _ _ _ (L0.own x hx o ho)
    exact w3.perm _ _ _ _ (st.thru.perm _ _ _ _ (hv x hx).1.valid (fun q => q.elim (hv x hx).1.own (hv x hx).2.2) hp)
  exact Homeros.Reader.Sv.wp_retI rfl ⟨m4, hf, rfl, t1 ++ t2, t3, r, by show t1 ++ (t2 ++ t3 ++ E0) = _; rw [append_E0]; exact (List.append_assoc t1 t2 t3).symm, hR, hG⟩

/-! ## The functions of the unit, each as the others take it -/

/-- What run.c and the lexer ask of the functions outside them. -/
structure OutsideP (xi : ExternalCalls) where
  A : Sq.Out xi
  read : ∀ tb s b o i n, Calls xi spge (idOf 61) [tptr tTx, tulong, tptr tschar, tulong] tulong (readSpec A tb s b o i n)
  chr : ∀ b l c, Calls xi spge (idOf 57) [tptr tschar, tint] (tptr tschar) (chrSpec A b l c)
  num : ∀ tb vb db l, Calls xi spge (idOf 81) [tptr (tptr tschar), tptr tschar] tsl (numSpec A tb vb db l)
  realloc : ∀ tb d s n, Calls xi spge (idOf 79) [vp, tulong] vp (growSpec A tb d s n)

kernel_rfl s64 : Genv.find_symbol spge.genv_genv (idOf 64) = some (bl 106)
kernel_rfl f64 : Genv.find_funct spge.genv_genv (.Vptr (bl 106) Ptrofs.zero) = some (.Internal sp.fn.tsql_byte)
kernel_rfl s66 : Genv.find_symbol spge.genv_genv (idOf 66) = some (bl 107)
kernel_rfl f66 : Genv.find_funct spge.genv_genv (.Vptr (bl 107) Ptrofs.zero) = some (.Internal sp.fn.is_space)
kernel_rfl s67 : Genv.find_symbol spge.genv_genv (idOf 67) = some (bl 108)
kernel_rfl f67 : Genv.find_funct spge.genv_genv (.Vptr (bl 108) Ptrofs.zero) = some (.Internal sp.fn.is_digit)
kernel_rfl s68 : Genv.find_symbol spge.genv_genv (idOf 68) = some (bl 109)
kernel_rfl f68 : Genv.find_funct spge.genv_genv (.Vptr (bl 109) Ptrofs.zero) = some (.Internal sp.fn.is_id)
kernel_rfl s71 : Genv.find_symbol spge.genv_genv (idOf 71) = some (bl 110)
kernel_rfl f71 : Genv.find_funct spge.genv_genv (.Vptr (bl 110) Ptrofs.zero) = some (.Internal sp.fn.number)
kernel_rfl s76 : Genv.find_symbol spge.genv_genv (idOf 76) = some (bl 111)
kernel_rfl f76 : Genv.find_funct spge.genv_genv (.Vptr (bl 111) Ptrofs.zero) = some (.Internal sp.fn.tsql_token)
kernel_rfl s82 : Genv.find_symbol spge.genv_genv (idOf 82) = some (bl 117)
kernel_rfl f82 : Genv.find_funct spge.genv_genv (.Vptr (bl 117) Ptrofs.zero) = some (.Internal sp.fn.blank)
kernel_rfl s85 : Genv.find_symbol spge.genv_genv (idOf 85) = some (bl 118)
kernel_rfl f85 : Genv.find_funct spge.genv_genv (.Vptr (bl 118) Ptrofs.zero) = some (.Internal sp.fn.add)
kernel_rfl s90 : Genv.find_symbol spge.genv_genv (idOf 90) = some (bl 119)
kernel_rfl f90 : Genv.find_funct spge.genv_genv (.Vptr (bl 119) Ptrofs.zero) = some (.Internal sp.fn.go_line)
kernel_rfl s99 : Genv.find_symbol spge.genv_genv (idOf 99) = some (bl 120)
kernel_rfl f99 : Genv.find_funct spge.genv_genv (.Vptr (bl 120) Ptrofs.zero) = some (.Internal sp.fn.sql_split)
kernel_rfl s75 : Genv.find_symbol spge.genv_genv (idOf 75) = some lit1
kernel_rfl s89 : Genv.find_symbol spge.genv_genv (idOf 89) = some lit2
kernel_rfl sM : Genv.find_symbol spge.genv_genv sp.locals.prog_main = some (bl 134)
kernel_rfl fM : Genv.find_funct_ptr spge.genv_genv (bl 134) = some (.Internal sp.fn.main)
kernel_rfl zR : sizeof spge.genv_cenv tRd = zOfInt 4128

theorem split_fn (E : OutsideP xi) (tb ob : block) (s : List UInt8) (d : Dat) (cap : Nat) (bs : List Batch) (a z : Nat) :
    Calls xi spge (idOf 99) [tptr tTx, tulong, tulong, tptr tBs] tsl (splitSpec E.A tb ob lit1 lit2 s d cap bs a z) :=
  have byte : ∀ {rb sb sl}, Has xi spge E.A tb rb s sb sl (idOf 64) := .byte fun i => ⟨_, _, s64, f64, rfl, byte_ok rlay (E.read tb s) i⟩
  have dig : ∀ c, Calls xi spge (idOf 67) [tint] tint (isSpec E.A isDigit c) := fun c => ⟨_, _, s67, f67, rfl, digit_ok c⟩
  have bla : ∀ {rb sb sl}, Has xi spge E.A tb rb s sb sl (idOf 82) := .blank fun c => ⟨_, _, s82, f82, rfl, blank_ok c⟩
  have tok : ∀ rb kb p, Calls xi spge (idOf 76) [tptr tRd, tulong, tptr tint] tulong (tokenSpec E.A tb rb kb lit1 s p) := fun rb kb p => ⟨_, _, s76, f76, rfl, token_ok (fun m₀ hm hr hk hs =>
    lexRuns (E := Et rb kb lit1) (fitsT rlay s75) rfl (fun _ _ q => .inl ⟨q.1, by have := q.2; unfold Within at *; omega⟩) (fun _ _ => PTree.gempty _ _) (by
      simp only [List.forall_mem_cons]
      exact ⟨byte, .space fun c => ⟨_, _, s66, f66, rfl, space_ok c⟩, .digit dig, .ident fun c => ⟨_, _, s68, f68, rfl, id_ok dig c⟩, .number fun p => ⟨_, _, s71, f71, rfl, number_ok byte (.digit dig) p⟩,
        .chr ops rfl (by decide) (E.chr lit1 ops), nofun⟩)
      fun hw ho h hn => h.put hk hs hm hr hw ho hn) p⟩
  have line : ∀ rb gb p z, Calls xi spge (idOf 90) [tptr tRd, tulong, tulong, tptr tulong] tsl (lineSpec E.A tb rb gb lit2 s p z) := fun rb gb p z => ⟨_, _, s90, f90, rfl, line_ok s89 byte bla (E.num tb) p z⟩
  have add : ∀ rb d cap bs a z n, Calls xi spge (idOf 85) [tptr tBs, tptr tRd, tulong, tulong, tsl] tint (addSpec E.A tb rb ob s d cap bs a z n) := fun rb d cap bs a z n => ⟨_, _, s85, f85, rfl, add_ok blay byte (E.realloc tb) d cap bs a z n⟩
  ⟨_, _, s99, f99, rfl, split_ok rlay blay zR ob lit1 lit2 d cap bs a z (fun _ => byte) (fun _ => bla) tok line add⟩

/-! ## The machine code -/

theorem pbackward (xi : ExternalCalls) (tp : X86.Asm.program) (hc : Build.compile sp.fresh sp.program = .ok tp) : backward_simulation (Homeros.LX xi sp.locals) (X86.Asm.semantics Build.config xi tp) := by
  have hcomp : Driver.Compiler.transf_c_program false Build.config (Prototype.selectionFor Build.config)
      Build.inlining (Allocator.regalloc Build.config .empty) Prototype.enumeration (Source.freshContext sp.fresh) sp.program = .OK tp := by
    unfold Build.compile at hc
    split at hc
    · cases hc; assumption
    · cases hc
  exact Driver.Compiler.transf_c_program_clight_correct false Build.config _ _ _ _ _ xi _ _ _ tp hcomp
    sp.clight_eq (sp.locals_eq Build.config.options Build.config.x86_64ABI Build.config.relocation)

def StartP (m : mem) : Prop := Genv.init_mem (program_of_program sp.locals) = some m
kernel_rfl pinit : (Genv.init_mem (program_of_program sp.locals)).isSome = true
kernel_rfl pvols : (sp.locals.prog_defs.all fun d => match d.2 with | .Gfun _ => true | .Gvar v => !v.gvar_volatile) = true
kernel_rfl held1 : ((Genv.init_mem (program_of_program sp.locals)).bind fun m => Mem.loadbytes m lit1 (zOfInt (0 : Nat)) (zOfInt ((ops ++ [0]).length : Nat))) = some ((ops ++ [0]).map mv)
kernel_rfl held2 : ((Genv.init_mem (program_of_program sp.locals)).bind fun m => Mem.loadbytes m lit2 (zOfInt (0 : Nat)) (zOfInt ((bads ++ [0]).length : Nat))) = some ((bads ++ [0]).map mv)

/-- The literals are what the program starts with. -/
theorem literals (m : mem) (h : StartP m) : Held m lit1 0 (ops ++ [0]) ∧ Held m lit2 0 (bads ++ [0]) := by
  have h1 := held1; have h2 := held2
  rw [show Genv.init_mem (program_of_program sp.locals) = some m from h] at h1 h2
  exact ⟨h1, h2⟩

theorem pcalm : Homeros.Calm sp.locals := by
  intro b
  unfold Genv.block_is_volatile
  split
  · rfl
  · rename_i gv h
    obtain ⟨id, hm⟩ := Genv.find_def_inversion _ _ _ _ _ ((Genv.find_var_info_iff _ _ _ _ _).1 h)
    have := List.all_eq_true.1 pvols _ hm
    simpa using this

theorem pstar {xi : ExternalCalls} {s s' : state} {t : trace} (h : Steps xi spge s t s') : Homeros.XStar xi sp.locals s t s' := by
  induction h with
  | refl s => exact .star_refl s
  | step hs _ ih => exact .star_step _ _ _ _ _ _ hs ih rfl

/-- **The cut at GO, of the machine code.**  Whatever text and part of it the program is told: it ends, and what it hands on is `Right`: the batches that Split.lean's `split` makes of it,
or the line of the GO that it refuses, or that there is no memory.  `cut_right` and its neighbours in Split.lean say what those batches are. -/
theorem split_asm {xi : ExternalCalls} (hF : Homeros.Fixed xi) (E : OutsideP xi) {tb ob : block} {s : List UInt8} {d : Dat} {cap : Nat} {bs : List Batch} {a z : Nat} {G : Ans → trace → Prop}
    (T : ToldP E.A spge tb ob s d cap bs a z StartP) (K : GotP E.A spge tb ob G) (tp : X86.Asm.program) (ht : Build.compile sp.fresh sp.program = .ok tp) :
    ∃ t t1 t2 r, t = t1 ++ t2 ∧ Right s a z r ∧ G r t2 ∧ ∀ beh, program_behaves (X86.Asm.semantics Build.config xi tp) beh → beh = .Terminates t (ir 0) := by
  obtain ⟨m₀, hm⟩ := Option.isSome_iff_exists.1 pinit
  obtain ⟨t, v, m', hst, rfl, t1, t2, r, rfl, hr, hg⟩ := mainP_ok literals T (split_fn E tb ob s d cap bs a z) K [] m₀ ⟨rfl, hm⟩ .Kstop trivial
  exact ⟨_, t1, t2, r, rfl, hr, hg, Homeros.binary_one hF pcalm (pbackward xi tp ht) (.intro _ _ m₀ hm sM fM rfl) (pstar hst) (.intro _ m')⟩

#print axioms split_asm

end Homeros.Reader.Sp
