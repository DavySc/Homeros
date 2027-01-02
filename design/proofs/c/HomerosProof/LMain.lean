import HomerosProof.SFinal
import HomerosProof.Fresh

/-! # Reading a file whole, from its specification to x86-64 assembly

`main` (at the end of rl.c) is told a name, loads that file once with `file_load` and says what it got.  `load_asm`: whatever assembly the
compiler makes of src/file/load.c with that `main`, what it says is what `load_fresh` allows. -/

namespace Homeros.Reader.Sv

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Smallstep CompCert4Lean.Common.Behaviors
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {gf ge : genv}

abbrev varsL : List (ident × type) := rl.fn.main.fn_vars
abbrev loadTy : List type := [cpT, tptr cpT, tptr tulong, tptr tFid]
abbrev givenTy : List type := [tint, cpT, tulong, tptr tFid]
abbrev vPath : ident × type := (idOf 73, cpT)
abbrev vData : ident × type := (idOf 74, cpT)
abbrev vN : ident × type := (idOf 67, tulong)
abbrev vId : ident × type := (idOf 75, tFid)
kernel_rfl mainL_body : rl.body.main = .Ssequence (.Ssequence (skip1 (.Scall none (.Evar (idOf 96) (tfun [tptr cpT] .Tvoid)) [adr 73 cpT]))
  (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 120)) (.Evar (idOf 80) (tfun loadTy tint)) [.Evar (idOf 73) cpT, adr 74 cpT, adr 67 tulong, adr 75 tFid])) (.Sset (idOf 68) (tmp 120 tint)))
    (.Ssequence (skip1 (.Scall none (.Evar (idOf 97) (tfun givenTy .Tvoid)) [tmp 68 tint, .Evar (idOf 74) cpT, .Evar (idOf 67) tulong, adr 75 tFid])) (retI 0)))) (retI 0)

/-- The world: from the program's start (`init`) it asks for the file `p`, and does nothing to the files that the model does not know of. -/
def ToldL (O : Fs xi gf) (ge : genv) (pb : block) (p : FPath) (init : mem → Prop) : Prop := ∀ V : ident → block, Calls xi ge (idOf 96) [tptr cpT] .Tvoid
  { pre := fun args m => args = [.Vptr (V (idOf 73)) (ofs 0)] ∧ ∃ m₀ e, init m₀ ∧ Lcl ge m₀ varsL e m V
    post := fun _ m t _ m' => O.acts t = [] ∧ Only (fun _ _ => True) m m' ∧ ld8 m' (V (idOf 73)) (.Vptr pb (ofs 0)) ∧ Str m' pb p ∧ (pb ≠ O.sig ∧ pb ≠ O.err) ∧ Around O m' ∧
      ∀ x ∈ varsL, V x.1 ≠ pb ∧ V x.1 ≠ O.sig ∧ V x.1 ≠ O.err }

/-- And it is said what was loaded: `says t r x s`, the answer, the identity and the bytes. -/
def GivenL (O : Fs xi gf) (ge : genv) (says : trace → Lib.Integers.int → Option Fid → List UInt8 → Prop) : Prop := ∀ (r : Lib.Integers.int) (dv : val) (ib : block) (x : Option Fid) (s : List UInt8), Calls xi ge (idOf 97) givenTy .Tvoid
  { pre := fun args m => args = [.Vint r, dv, .Vlong (lr s.length), .Vptr ib (ofs 0)] ∧ IdAt m ib x ∧ (s ≠ [] → ∃ b, dv = .Vptr b (ofs 0) ∧ Held m b 0 s)
    post := fun _ m t _ m' => O.acts t = [] ∧ Only (fun _ _ => True) m m' ∧ says t r x s }

/-- What the whole run did: it asked the system for `O.acts t`, and said `r`, `x` and `s`. -/
def Loaded (O : Fs xi gf) (p : FPath) (says : trace → Lib.Integers.int → Option Fid → List UInt8 → Prop) (t : trace) : Prop :=
  ∃ t1 t2 r x s, t = t1 ++ t2 ∧ says t2 r x s ∧ (r = ir (-1) ∧ x = none ∧ s = [] ∨ r = ir 0 ∧ ∀ w w1, Fine w → Did p w (O.acts t) w1 →
    (x = none → s = [] ∧ ∃ w2, Did p w [] w2 ∧ World.at w2 p = none) ∧ Reload.Run (Reload.start x s (World.at w1 p) w1.used))

theorem mainL_ok (O : Fs xi gf) (H : Heap O) (pb : block) (p : FPath) {says} {init : mem → Prop} (hs : sizeof ge.genv_cenv tFid = zOfInt 40) (told : ToldL O ge pb p init) (given : GivenL O ge says)
    (load : ∀ dp np xb, Calls xi ge (idOf 80) loadTy tint (loadSpec O H pb p dp np xb)) :
    Satisfies xi ge (.Internal rl.fn.main) { pre := fun args m => args = [] ∧ init m, post := fun _ _ t v _ => v = .Vint (ir 0) ∧ Loaded O p says t } := by
  let le0 := create_undef_temps rl.fn.main.fn_temps
  have hnd : (varsL.map Prod.fst).Nodup := by decide
  refine satisfies_internal (Entry := fun _ m₀ e le m => Entered ge m₀ varsL empty_env e m ∧ le = le0) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    obtain ⟨e, m1, ha, h⟩ := enter ge varsL m empty_env hnd
    exact ⟨e, le0, m1, ⟨norepet_of_nodup hnd, norepet_of_nodup (by decide), fun _ _ hx => (by cases hx), ha, rfl⟩, h, rfl⟩
  rintro args m₀ ⟨rfl, hi⟩
  rw [triple_iff_wp]
  rintro e le m₁ ⟨hE, rfl⟩
  obtain ⟨V, L0⟩ := lcl hE hnd
  have h1 : vPath ∈ varsL := by decide
  have h2 : vData ∈ varsL := by decide
  have h3 : vN ∈ varsL := by decide
  have h4 : vId ∈ varsL := by decide
  have ea : ∀ {i : Nat} {t : type} {le m}, (idOf i, t) ∈ varsL → Exec.evalExpr ge e le m (adr i t) = some (.Vptr (V (idOf i)) (ofs 0)) := fun h => eval_addr' (L0.get _ h)
  have ev : ∀ {i : Nat} {t : type} {v : val} {le m}, (idOf i, t) ∈ varsL → access_mode t = .By_value .Mint64 → ld8 m (V (idOf i)) v → Exec.evalExpr ge e le m (.Evar (idOf i) t) = some v := fun h hc hl => by
    simp only [Exec.evalExpr, lval_var (L0.get _ h)]
    simp only [Exec.derefLoc, hc]; exact hl
  have ne : ∀ {x y}, x ∈ varsL → y ∈ varsL → x.1 ≠ y.1 → V x.1 ≠ V y.1 := fun hx hy h q => h (L0.inj _ hx _ hy q)
  rw [rl.fn.main.fn_body_eq, mainL_body]
  apply wp_seq; apply wp_seq
  refine wp_calls (told V) (L0.none _ (by decide)) (args1 (ea h1) rfl) ⟨rfl, m₀, e, hi, L0⟩ ?_
  rintro t1 v1 m1 ⟨a1, w1, l1, hP, hps, hA, hv⟩
  have rm : ∀ {x : ident × type} {n : Nat}, x ∈ varsL → intOfZ (sizeof ge.genv_cenv x.2) = n → Room m1 (V x.1) 0 n := fun hx hn => L0.room w1 hx hn
  apply wp_seq; apply wp_seq
  refine wp_calls (load (V (idOf 74)) (V (idOf 67)) (V (idOf 75))) (L0.none _ (by decide)) (argsC (ev h1 rfl l1) rfl (argsC (ea h2) rfl (argsC (ea h3) rfl (args1 (ea h4) rfl))))
    ⟨rfl, hP, hps, ⟨rm h4 (congrArg intOfZ hs), rm h2 rfl, rm h3 rfl⟩,
      ⟨(hv _ h4).1, (hv _ h2).1, (hv _ h3).1, ne h2 h4 (by decide), ne h3 h4 (by decide), ne h3 h2 (by decide)⟩, (hv _ h4).2, (hv _ h2).2, (hv _ h3).2, hA⟩ ?_
  rintro t2 v m2 R
  have G := load_fresh (pb := pb) R
  obtain ⟨r, x, s, rfl, g, hr⟩ : ∃ r x s, v = .Vint r ∧ Gave (V (idOf 74)) (V (idOf 67)) (V (idOf 75)) m2 x s ∧ (r = ir (-1) ∧ x = none ∧ s = [] ∨ r = ir 0 ∧ ∀ w w1, Fine w → Did p w (O.acts t2) w1 →
      (x = none → s = [] ∧ ∃ w2, Did p w [] w2 ∧ World.at w2 p = none) ∧ Reload.Run (Reload.start x s (World.at w1 p) w1.used)) := by
    rcases G with ⟨hv, g⟩ | ⟨hv, x, s, g, h⟩
    · exact ⟨_, none, [], hv, g, .inl ⟨rfl, rfl, rfl⟩⟩
    · exact ⟨_, x, s, hv, g, .inr ⟨rfl, h⟩⟩
  refine wp_set (eval_tmp (opt_gss' _ _ _)) ?_
  obtain ⟨dv, hd, hd'⟩ : ∃ dv, ld8 m2 (V (idOf 74)) dv ∧ (∃ d', sem_cast dv cpT cpT m2 = some d' ∧ (s ≠ [] → ∃ b, d' = .Vptr b (ofs 0) ∧ Held m2 b 0 s)) := by
    rcases g.data with ⟨rfl, h⟩ | ⟨b, h, hH⟩
    · exact ⟨_, h, _, rfl, fun q => absurd rfl q⟩
    · exact ⟨_, h, _, rfl, fun _ => ⟨b, rfl, hH⟩⟩
  obtain ⟨d', hc, hd'⟩ := hd'
  apply wp_seq
  refine wp_calls (given r d' (V (idOf 75)) x s) (L0.none _ (by decide)) (argsC (eval_tmp (temps_gss _ _ _)) rfl (argsC (ev h2 rfl hd) hc (argsC (ev h3 rfl g.n) rfl (args1 (ea h4) rfl)))) ⟨rfl, g.id, hd'⟩ ?_
  rintro t3 v3 m3 ⟨a3, w3, hsay⟩
  obtain ⟨m4, f, -, -⟩ := L0.leave (W := fun _ _ => True) (m := m3) (((w1.trans ((Thru.only' R.1.thru).mono fun _ _ _ => trivial)).trans w3).mono fun _ _ _ => .inr trivial)
  have ho : ∀ {t' : trace}, O.acts t' = O.acts t2 → (r = ir (-1) ∧ x = none ∧ s = [] ∨ r = ir 0 ∧ ∀ w w1, Fine w → Did p w (O.acts t') w1 →
      (x = none → s = [] ∧ ∃ w2, Did p w [] w2 ∧ World.at w2 p = none) ∧ Reload.Run (Reload.start x s (World.at w1 p) w1.used)) := fun h => by rw [h]; exact hr
  exact wp_retI rfl ⟨m4, f, rfl, t1 ++ t2, t3, r, x, s, by flat, hsay, ho (by simp only [O.app, O.nil, a1, a3, List.append_nil, List.nil_append])⟩

#print axioms mainL_ok

/-! ## The machine code -/

/-- load.c's functions and variables. -/
def lge : genv := Cfrontend.Clight.globalenv rl.locals

theorem lbackward (xi : ExternalCalls) (tp : X86.Asm.program) (hc : Build.compile rl.fresh rl.program = .ok tp) : backward_simulation (Homeros.LX xi rl.locals) (X86.Asm.semantics Build.config xi tp) := by
  have hcomp : Driver.Compiler.transf_c_program false Build.config (Prototype.selectionFor Build.config)
      Build.inlining (Allocator.regalloc Build.config .empty) Prototype.enumeration (Source.freshContext rl.fresh) rl.program = .OK tp := by
    unfold Build.compile at hc
    split at hc
    · cases hc; assumption
    · cases hc
  exact Driver.Compiler.transf_c_program_clight_correct false Build.config _ _ _ _ _ xi _ _ _ tp hcomp
    rl.clight_eq (rl.locals_eq Build.config.options Build.config.x86_64ABI Build.config.relocation)

kernel_rfl lsz : sizeof lge.genv_cenv tFid = zOfInt 40
set_option maxRecDepth 100000 in
theorem lsize : Fld lge tFid (idOf 5) 24 := fun _ _ => rfl

/-- What load.c asks of the functions outside it, and of the system.  `file_open` is file.c's, and `fileOpen_ok` proves that it does so. -/
structure OutsideL (xi : ExternalCalls) (gf : genv) where
  O : Fs xi gf
  H : Heap O
  A : AskL O H lge
  opens : ∀ pb p xb, Calls xi lge (idOf 64) [cpT, tptr tFid] tint (openSpec O pb p xb)

def StartL (m : mem) : Prop := Genv.init_mem (program_of_program rl.locals) = some m
kernel_rfl linit : (Genv.init_mem (program_of_program rl.locals)).isSome = true
kernel_rfl lvols : (rl.locals.prog_defs.all fun d => match d.2 with | .Gfun _ => true | .Gvar v => !v.gvar_volatile) = true
kernel_rfl h1 : Genv.find_symbol lge.genv_genv (idOf 69) = some (bl 78)
kernel_rfl k1 : Genv.find_funct lge.genv_genv (.Vptr (bl 78) Ptrofs.zero) = some (.Internal rl.fn.file_read)
kernel_rfl h2 : Genv.find_symbol lge.genv_genv (idOf 80) = some (bl 80)
kernel_rfl k2 : Genv.find_funct lge.genv_genv (.Vptr (bl 80) Ptrofs.zero) = some (.Internal rl.fn.file_load)
kernel_rfl h3 : Genv.find_symbol lge.genv_genv rl.locals.prog_main = some (bl 89)
kernel_rfl k3 : Genv.find_funct_ptr lge.genv_genv (bl 89) = some (.Internal rl.fn.main)

theorem load_fn {xi : ExternalCalls} {gf : genv} (E : OutsideL xi gf) (pb : block) (p : FPath) (dp np xb : block) : Calls xi lge (idOf 80) loadTy tint (loadSpec E.O E.H pb p dp np xb) :=
  ⟨_, _, h2, k2, rfl, load_ok E.O E.H E.A (fun fd i o b q n => ⟨_, _, h1, k1, rfl, read_ok E.O E.A.toAskR fd i o b q n⟩) lsz lsize E.opens pb p dp np xb⟩

theorem lcalm : Homeros.Calm rl.locals := by
  intro b
  unfold Genv.block_is_volatile
  split
  · rfl
  · rename_i gv h
    obtain ⟨id, hm⟩ := Genv.find_def_inversion _ _ _ _ _ ((Genv.find_var_info_iff _ _ _ _ _).1 h)
    have := List.all_eq_true.1 lvols _ hm
    simpa using this

theorem lstar {xi : ExternalCalls} {s s' : state} {t : trace} (h : Steps xi lge s t s') : Homeros.XStar xi rl.locals s t s' := by
  induction h with
  | refl s => exact .star_refl s
  | step hs _ ih => exact .star_step _ _ _ _ _ _ hs ih rfl

/-- **Loading's promise, of the machine code.**  The program ends, and what it said is an answer `r`, an identity `x` (or that there is no file) and a text `s`.
Either `r` is -1, with nothing; or 0, and then for whatever the disk `w` held and whatever other programs do to it while it reads: with no identity there was a moment
without the file; and as long as the file has the identity `x`, `s` is all of its bytes, so that a buffer that takes them starts as Reload.lean says, where a file that
is not what the buffer shows is always noticed. -/
theorem load_asm {xi : ExternalCalls} {gf : genv} (hF : Homeros.Fixed xi) (E : OutsideL xi gf) {pb : block} {p : FPath} {says : trace → Lib.Integers.int → Option Fid → List UInt8 → Prop} (T : ToldL E.O lge pb p StartL) (G : GivenL E.O lge says)
    (tp : X86.Asm.program) (ht : Build.compile rl.fresh rl.program = .ok tp) :
    ∃ t, Loaded E.O p says t ∧ ∀ beh, program_behaves (X86.Asm.semantics Build.config xi tp) beh → beh = .Terminates t (ir 0) := by
  obtain ⟨m₀, hm⟩ := Option.isSome_iff_exists.1 linit
  obtain ⟨t, v, m', hst, rfl, hs⟩ := mainL_ok E.O E.H pb p lsz T G (load_fn E pb p) [] m₀ ⟨rfl, hm⟩ .Kstop trivial
  exact ⟨t, hs, Homeros.binary_one hF lcalm (lbackward xi tp ht) (.intro _ _ m₀ hm h3 k3 rfl) (lstar hst) (.intro _ m')⟩

#print axioms load_asm

end Homeros.Reader.Sv
