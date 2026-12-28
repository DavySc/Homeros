import NautyVerified.Statement.Compose

/-! # In a world that answers the same question the same way, a proved run is the binary's only one

`Statement/Compose.lean` does this for the one world of `nv_read` and `nv_write`.  Here the world is any `xi` in
which each call has one outcome for each memory and arguments: what differs between two evenings at the
keyboard is then `xi`, and a theorem for every such `xi` speaks of all of them. -/

namespace Homeros

open CompCert4Lean CompCert4Lean.Common.Smallstep CompCert4Lean.Common.Behaviors CompCert4Lean.Common.Events
open CompCert4Lean.Common.Values CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Cfrontend.Clight CompCert4Lean.Foundation.Numbers.Rocq.Coq
open NautyVerified NautyVerified.Statement

def OneTrace (s : extcall_sem) : Prop := ∀ ge a m t v m' t' v' m'', s ge a m t v m' → s ge a m t' v' m'' → t = t'

/-- One outcome for each call (its value and memory follow from the trace: `extcall_properties`). -/
structure Fixed (xi : ExternalCalls) : Prop where
  ext : ∀ name sg, OneTrace (xi.external.sem name sg)
  asm : ∀ text sg, OneTrace (xi.inlineAssembly.sem text sg)

variable {xi : ExternalCalls} {P : Cfrontend.Clight.program}

abbrev LX (xi : ExternalCalls) (P : Cfrontend.Clight.program) : semantics := semantics2 xi P
abbrev XStar (xi : ExternalCalls) (P : Cfrontend.Clight.program) := star (LX xi P).step (LX xi P).globalenv

/-- The program has no `volatile` variable. -/
def Calm (P : Cfrontend.Clight.program) : Prop := ∀ b, Genv.block_is_volatile (globalenv P).genv_genv b = false

theorem call_one (hF : Fixed xi) {ge : Senv.t} (hv : ∀ b, Senv.block_is_volatile ge b = false) {ef a m t v m' t' v' m''} (h : external_call xi ef ge a m t v m') (h' : external_call xi ef ge a m t' v' m'') : t = t' := by
  have hm := (external_call_determ_proof xi _ _ _ _ _ _ _ _ _ _ h h').1
  have b : ∀ {name sg}, builtin_or_external_sem xi name sg ge a m t v m' → builtin_or_external_sem xi name sg ge a m t' v' m'' → t = t' := by
    intro name sg h h'
    unfold builtin_or_external_sem at h h'
    cases hl : Common.Builtins.lookup_builtin_function name sg with
    | some bf => simp only [hl] at h h'; cases h; cases h'; rfl
    | none => simp only [hl] at h h'; exact hF.ext _ _ _ _ _ _ _ _ _ _ _ h h'
  cases ef with
  | EF_external name sg => exact hF.ext _ _ _ _ _ _ _ _ _ _ _ h h'
  | EF_builtin name sg => exact b h h'
  | EF_runtime name sg => exact b h h'
  | EF_inline_asm text sg _ => exact hF.asm _ _ _ _ _ _ _ _ _ _ _ h h'
  | EF_vload c =>
    cases h with | volatile_load_sem_intro _ _ _ _ _ hl =>
    cases h' with | volatile_load_sem_intro _ _ _ _ _ hl' =>
    cases hl with
    | volatile_load_vol _ _ _ h => rw [hv] at h; cases h
    | volatile_load_nonvol => cases hl' with
      | volatile_load_vol _ _ _ h => rw [hv] at h; cases h
      | volatile_load_nonvol => rfl
  | EF_vstore c =>
    cases h with | volatile_store_sem_intro _ _ _ _ _ _ hs => cases hs <;> cases hm <;> rfl
  | _ => cases h <;> cases hm <;> rfl

theorem step_one (hF : Fixed xi) (hC : Calm P) {s s₁ s₂ : (LX xi P).state} {t₁ t₂ : trace} (h₁ : (LX xi P).step (LX xi P).globalenv s t₁ s₁)
    (h₂ : (LX xi P).step (LX xi P).globalenv s t₂ s₂) : t₁ = t₂ ∧ s₁ = s₂ := by
  obtain ⟨hm, he⟩ := (semantics2_determinate xi P).sd_determ s _ _ _ _ h₁ h₂
  suffices h : t₁ = t₂ from ⟨h, he h⟩
  have h1 := h₁
  have h2 := h₂
  cases h1 <;> first
    | (cases hm <;> rfl)
    | (cases h2 <;> first
        | (cases hm <;> rfl)
        | (rename_i ha hc _ _ _ ha' hc'; cases eval_exprlist_determ ha ha'; exact call_one hF (ge := Genv.to_senv (globalenv P).genv_genv) (fun b => hC b) hc hc')
        | (rename_i hc _ _ hc'; exact call_one hF (ge := Genv.to_senv (globalenv P).genv_genv) (fun b => hC b) hc hc')
        | (rename_i hc hc'; exact call_one hF (ge := Genv.to_senv (globalenv P).genv_genv) (fun b => hC b) hc hc'))

theorem follow_one (hF : Fixed xi) (hC : Calm P) {s s' : (LX xi P).state} {t : trace} (h : XStar xi P s t s') :
    ∀ {t₀ sF r}, XStar xi P s t₀ sF → (LX xi P).final_state sF r → ∃ b, t₀ = Eapp t b ∧ XStar xi P s' b sF := by
  induction h with
  | star_refl s => intro t₀ sF r href _; exact ⟨t₀, rfl, href⟩
  | star_step s1 t1 s2 t2 s3 t hstep hstar htrace ih =>
    intro t₀ sF r href hfin
    cases href with
    | star_refl => exact absurd hstep ((semantics2_determinate xi P).sd_final_nostep _ r hfin t1 s2)
    | star_step _ u1 r2 u2 _ _ hstep' hstar' htrace' =>
      subst htrace htrace'
      obtain ⟨rfl, rfl⟩ := step_one hF hC hstep hstep'
      obtain ⟨b, rfl, hst⟩ := ih hstar' hfin
      exact ⟨b, (eapp_assoc _ _ _).symm, hst⟩

theorem not_silent' (hF : Fixed xi) (hC : Calm P) {s sF : (LX xi P).state} {t : trace} {r} (h : XStar xi P s t sF)
    (hfin : (LX xi P).final_state sF r) (hs : forever_silent (LX xi P).step (LX xi P).globalenv s) : False := by
  induction h with
  | star_refl s =>
    refine forever_silent_casesOn (motive := fun x => x = s → False) ?_ hs rfl
    intro x s2 hstep _ hx
    subst hx
    exact (semantics2_determinate xi P).sd_final_nostep _ r hfin _ _ hstep
  | star_step s1 u1 r2 u2 s3 _ hstep hstar _ ih =>
    refine forever_silent_casesOn (motive := fun x => x = s1 → False) ?_ hs rfl
    intro x s2 hstep2 hrest hx
    subst hx
    obtain ⟨-, rfl⟩ := step_one hF hC hstep2 hstep
    exact ih hfin hrest

/-- A reactive run has fronts of every length. -/
theorem reacts_front : ∀ (k : Nat) {s : (LX xi P).state} {T : traceinf}, forever_reactive (LX xi P).step (LX xi P).globalenv s T → ∃ t s', XStar xi P s t s' ∧ k ≤ t.length
  | 0, s, T, _ => ⟨E0, s, star.star_refl _, Nat.le_refl _⟩
  | k + 1, s, T, h => by
    refine forever_reactive_casesOn (motive := fun s T => ∃ t s', XStar xi P s t s' ∧ k + 1 ≤ t.length) ?_ h
    intro s1 s2 t1 T' hst hne hrest
    obtain ⟨t2, s3, hst2, hk⟩ := reacts_front k hrest
    refine ⟨Eapp t1 t2, s3, trans hst hst2, ?_⟩
    have : t1.length ≠ 0 := fun h => hne (List.eq_nil_of_length_eq_zero h)
    rw [length_eapp]; omega
where
  trans {a b c : (LX xi P).state} {t u : trace} (h₁ : XStar xi P a t b) (h₂ : XStar xi P b u c) : XStar xi P a (Eapp t u) c := by
    induction h₁ with
    | star_refl => exact h₂
    | star_step s1 t1 s2 t2 s3 t hstep _ htr ih => exact star.star_step s1 t1 s2 (Eapp t2 u) c _ hstep (ih h₂) (by rw [htr, eapp_assoc])

/-- The proved run is all the program does. -/
theorem behaves_one (hF : Fixed xi) (hC : Calm P) {s₀ sF : (LX xi P).state} {t₀ : trace} {r₀} (hinit : (LX xi P).initial_state s₀) (hstar : XStar xi P s₀ t₀ sF)
    (hfin : (LX xi P).final_state sF r₀) {beh : program_behavior} (hbeh : program_behaves (LX xi P) beh) : beh = .Terminates t₀ r₀ := by
  cases hbeh with
  | program_goes_initially_wrong hno => exact absurd hinit (hno s₀)
  | program_runs s _ hinit' hb =>
    obtain rfl : s = s₀ := (semantics2_determinate xi P).sd_initial_determ _ _ hinit' hinit
    cases hb with
    | state_terminates t s' r hst hf =>
      obtain ⟨b, rfl, hrest⟩ := follow_one hF hC hst hstar hfin
      cases hrest with
      | star_refl =>
        obtain rfl : r = r₀ := (semantics2_determinate xi P).sd_final_determ _ _ _ hf hfin
        exact congrArg (program_behavior.Terminates · r) (List.append_nil (as := (t : List event))).symm
      | star_step _ _ _ _ _ _ hstep _ _ => exact absurd hstep ((semantics2_determinate xi P).sd_final_nostep _ r hf _ _)
    | state_diverges t s' hst hs =>
      obtain ⟨b, _, hrest⟩ := follow_one hF hC hst hstar hfin
      exact (not_silent' hF hC hrest hfin hs).elim
    | state_reacts T hr =>
      obtain ⟨t, s', hst, hk⟩ := reacts_front (t₀.length + 1) hr
      obtain ⟨b, ht, _⟩ := follow_one hF hC hst hstar hfin
      have h2 : t₀.length = t.length + b.length := by rw [ht]; exact length_eapp t b
      omega
    | state_goes_wrong t s' hst hno hnf =>
      obtain ⟨b, _, hrest⟩ := follow_one hF hC hst hstar hfin
      cases hrest with
      | star_refl => exact (hnf r₀ hfin).elim
      | star_step _ _ _ _ _ _ hstep _ _ => exact (hno _ _ hstep).elim

/-- And all that a binary does whose behaviours are the program's. -/
theorem binary_one {tp : X86.Asm.program} (hF : Fixed xi) (hC : Calm P) (hsim : backward_simulation (LX xi P) (X86.Asm.semantics Build.config xi tp))
    {s₀ sF t₀ r₀} (hinit : (LX xi P).initial_state s₀) (hstar : XStar xi P s₀ t₀ sF) (hfin : (LX xi P).final_state sF r₀) :
    ∀ beh, program_behaves (X86.Asm.semantics Build.config xi tp) beh → beh = .Terminates t₀ r₀ := by
  intro beh hbeh
  obtain ⟨beh₁, hbeh₁, himp⟩ := backward_simulation_behavior_improves _ _ hsim beh hbeh
  have h := behaves_one hF hC hinit hstar hfin hbeh₁
  rcases himp with rfl | ⟨t, rfl, _⟩
  · exact h
  · cases h

#print axioms binary_one

end Homeros
