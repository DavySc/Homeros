import HomerosProof.JFinal

/-! # `file_same` (src/file/journal.c): the same file, unchanged

`save_asm` and the other theorems about saving assume what it answers (`AskS.same`); this is its C. -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls}

abbrev sameF (x i : Nat) (t : type) : expr := .Efield (.Ederef (tmp x (tptr tId)) tId) (idOf i) t
abbrev sameQ (i : Nat) (t : type) : expr := .Ebinop .Oeq (sameF 150 i t) (sameF 114 i t) tint
abbrev boolT (x : Nat) (a : expr) : statement := .Sset (idOf x) (.Ecast a tbool)

abbrev sameS2 : statement := .Sifthenelse (tmp 225 tint) (skip1 (boolT 226 (sameQ 12 tulong))) (.Sset (idOf 226) (ci 0 tint))
abbrev sameS3 : statement := .Sifthenelse (tmp 226 tint) (.Ssequence (.Ssequence (skip1 (boolT 224 (sameQ 13 tlong))) (boolT 224 (tmp 224 tint))) (boolT 224 (tmp 224 tint)))
  (.Ssequence (skip1 (boolT 224 (ci 0 tint))) (boolT 224 (tmp 224 tint)))

kernel_rfl same_body : jr.body.file_same = .Ssequence
  (skip1 (.Sifthenelse (sameQ 9 tint)
    (skip1 (.Sifthenelse (.Eunop .Onotbool (sameF 150 9 tint) tint) (skip1 (boolT 224 (ci 1 tint)))
      (.Ssequence (.Ssequence (skip1 (.Sifthenelse (sameQ 10 tulong) (skip1 (boolT 225 (sameQ 11 tulong))) (.Sset (idOf 225) (ci 0 tint)))) sameS2) sameS3)))
    (.Sset (idOf 224) (ci 0 tint))))
  (.Sreturn (some (tmp 224 tint)))

/-- The identity at `b`: no file, or its device, number, size and time. -/
def SeenAt (m : mem) (b : block) : Option (Nat × Nat × Nat × Nat) → Prop
  | none => Mem.load .Mint32 m b (zOfInt (0 : Nat)) = some (.Vint (ir (0 : Nat)))
  | some (d, i, s, t) => Mem.load .Mint32 m b (zOfInt (0 : Nat)) = some (.Vint (ir (1 : Nat))) ∧ Mem.load .Mint64 m b (zOfInt (8 : Nat)) = some (.Vlong (lr d)) ∧
      Mem.load .Mint64 m b (zOfInt (16 : Nat)) = some (.Vlong (lr i)) ∧ Mem.load .Mint64 m b (zOfInt (24 : Nat)) = some (.Vlong (lr s)) ∧
      Mem.load .Mint64 m b (zOfInt (32 : Nat)) = some (.Vlong (lr t)) ∧ d < 2 ^ 64 ∧ i < 2 ^ 64 ∧ s < 2 ^ 64 ∧ t < 2 ^ 64

def sameSpec (a b : block) (x y : Option (Nat × Nat × Nat × Nat)) : FunSpec where
  pre args m := args = [.Vptr a (ofs 0), .Vptr b (ofs 0)] ∧ SeenAt m a x ∧ SeenAt m b y
  post _ m t v m' := t = E0 ∧ m' = m ∧ v = Val.of_bool (decide (x = y))

theorem fileSame_ok (a b : block) (x y : Option (Nat × Nat × Nat × Nat)) : Satisfies xi jge (.Internal jr.fn.file_same) (sameSpec a b x y) := by
  have hi := ilay
  let ge := jge
  let le0 := PTree.set (idOf 114) (.Vptr b (ofs 0)) (PTree.set (idOf 150) (.Vptr a (ofs 0)) (create_undef_temps jr.fn.file_same.fn_temps))
  refine satisfies_internal (Entry := fun _ m₀ e le m => e = empty_env ∧ m = m₀ ∧ le = le0) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    exact ⟨empty_env, le0, m, ⟨.nil _, norepet_of_nodup (by decide), fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, .nil _ _, rfl⟩, rfl, rfl, rfl⟩
  rintro args m ⟨rfl, hx, hy⟩
  rw [triple_iff_wp]
  rintro e le m ⟨rfl, rfl, rfl⟩
  let K : temp_env → Prop := fun le => PTree.get (idOf 150) le = some (.Vptr a (ofs 0)) ∧ PTree.get (idOf 114) le = some (.Vptr b (ofs 0))
  have K0 : K le0 := ⟨by simp (config := {decide := true}) only [le0, temps_gso, temps_gss], temps_gss _ _ _⟩
  have Ks : ∀ {le i v}, K le → i ≠ idOf 150 → i ≠ idOf 114 → K (PTree.set i v le) := fun h h1 h2 => ⟨(temps_gso _ _ h1.symm).trans h.1, (temps_gso _ _ h2.symm).trans h.2⟩
  have ea : ∀ {le}, K le → Exec.evalExpr ge empty_env le m (.Ederef (tmp 150 (tptr tId)) tId) = some (.Vptr a (ofs 0)) := fun h => by simp only [Exec.evalExpr, h.1]; rfl
  have eb : ∀ {le}, K le → Exec.evalExpr ge empty_env le m (.Ederef (tmp 114 (tptr tId)) tId) = some (.Vptr b (ofs 0)) := fun h => by simp only [Exec.evalExpr, h.2]; rfl
  -- one comparison of two numbers
  have eq : ∀ {le i o t} {u v : Nat}, Fld ge tId (idOf i) o → access_mode t = .By_value .Mint64 → o + 0 < 2 ^ 63 → K le → u < 2 ^ 64 → v < 2 ^ 64 →
      (∀ u v, sem_binary_operation ge.genv_cenv .Oeq (.Vlong u) t (.Vlong v) t m = some (Val.of_bool (Int64.eq u v))) →
      Mem.load .Mint64 m a (zOfInt (o : Nat)) = some (.Vlong (lr u)) → Mem.load .Mint64 m b (zOfInt (o : Nat)) = some (.Vlong (lr v)) →
      Exec.evalExpr ge empty_env le m (sameQ i t) = some (Val.of_bool (decide (u = v))) := fun {le i o t u v} hF ht ho h hu hv hs la lb =>
    eval_bin ((eval_fld hF rfl (ea h) ht (by omega)).trans (by rw [Nat.zero_add]; exact la)) ((eval_fld hF rfl (eb h) ht (by omega)).trans (by rw [Nat.zero_add]; exact lb))
      ((hs _ _).trans (by rw [lr_eq hu hv]))
  have one : ∀ {le} {v : Nat}, K le → Mem.load .Mint32 m a (zOfInt (0 : Nat)) = some (.Vint (ir v)) → Exec.evalExpr ge empty_env le m (sameF 150 9 tint) = some (.Vint (ir v)) :=
    fun h l => (eval_fld hi.f0 rfl (ea h) rfl (by omega)).trans l
  have two : ∀ {le} {v : Nat}, K le → Mem.load .Mint32 m b (zOfInt (0 : Nat)) = some (.Vint (ir v)) → Exec.evalExpr ge empty_env le m (sameF 114 9 tint) = some (.Vint (ir v)) :=
    fun h l => (eval_fld hi.f0 rfl (eb h) rfl (by omega)).trans l
  have ret : ∀ {Q : Post}, (∀ r, r = decide (x = y) → Q.ret E0 (Val.of_bool r) m) → ∀ {le} {r : Bool}, PTree.get (idOf 224) le = some (Val.of_bool r) → r = decide (x = y) →
      Wp xi ge jr.fn.file_same (.Sreturn (some (tmp 224 tint))) Q empty_env le m := fun {Q} hq {le r} g h => by
    cases r <;> exact wp_return_some (eval_tmp g) rfl rfl (hq _ h)
  rw [jr.fn.file_same.fn_body_eq, same_body]
  apply wp_seq; apply wp_seq; apply wp_skip
  match x, y, hx, hy, @ret with
  | none, none, hx, hy, ret =>
    refine wp_if (v := Val.of_bool true) (b := true) (eval_bin (one K0 hx) (two K0 hy) rfl) rfl ?_
    apply wp_seq; apply wp_skip
    refine wp_if (v := Val.of_bool true) (b := true) (eval_un (one K0 hx) rfl) rfl ?_
    apply wp_seq; apply wp_skip
    exact wp_set (v := Val.of_bool true) rfl (ret (by rintro _ rfl; exact ⟨rfl, rfl, rfl⟩) (temps_gss _ _ _) rfl)
  | none, some (_, _, _, _), hx, hy, ret =>
    refine wp_if (v := Val.of_bool false) (b := false) (eval_bin (one K0 hx) (two K0 hy.1) rfl) rfl ?_
    exact wp_set (v := Val.of_bool false) rfl (ret (by rintro _ rfl; exact ⟨rfl, rfl, rfl⟩) (temps_gss _ _ _) rfl)
  | some (_, _, _, _), none, hx, hy, ret =>
    refine wp_if (v := Val.of_bool false) (b := false) (eval_bin (one K0 hx.1) (two K0 hy) rfl) rfl ?_
    exact wp_set (v := Val.of_bool false) rfl (ret (by rintro _ rfl; exact ⟨rfl, rfl, rfl⟩) (temps_gss _ _ _) rfl)
  | some (d, i, s, t), some (d', i', s', t'), ⟨h0, h1, h2, h3, h4, o1, o2, o3, o4⟩, ⟨h0', h1', h2', h3', h4', o1', o2', o3', o4'⟩, ret =>
    refine wp_if (v := Val.of_bool true) (b := true) (eval_bin (one K0 h0) (two K0 h0') rfl) rfl ?_
    apply wp_seq; apply wp_skip
    refine wp_if (v := Val.of_bool false) (b := false) (eval_un (one K0 h0) rfl) rfl ?_
    have hd : decide (some (d, i, s, t) = some (d', i', s', t')) = (decide (d = d') && (decide (i = i') && (decide (s = s') && decide (t = t')))) := by
      simp only [Option.some.injEq, Prod.mk.injEq, Bool.decide_and]
    have set : ∀ {le k a} {r : Bool} {Q : Post}, Exec.evalExpr ge empty_env le m a = some (Val.of_bool r) → typeof a = tint → Q.normal E0 empty_env (PTree.set (idOf k) (Val.of_bool r) le) m →
        Wp xi ge jr.fn.file_same (boolT k a) Q empty_env le m := fun h ht g => wp_set (eval_cast h (by rw [ht]; exact of_boolT _)) g
    -- device, number and size compared, then the time
    have last : ∀ {le} {r : Bool} {Q : Post}, (∀ {le} {r : Bool}, PTree.get (idOf 224) le = some (Val.of_bool r) → r = decide (some (d, i, s, t) = some (d', i', s', t')) → Q.normal E0 empty_env le m) →
        K le → PTree.get (idOf 226) le = some (Val.of_bool r) → r = (decide (d = d') && (decide (i = i') && decide (s = s'))) → Wp xi ge jr.fn.file_same sameS3 Q empty_env le m := fun {le r Q} ret k g h => by
      refine wp_if (v := Val.of_bool r) (b := r) (eval_tmp g) (by cases r <;> rfl) ?_
      cases r with
      | true =>
        apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
        refine set (eq hi.f4 rfl (by omega) k o4 o4' (fun _ _ => rfl) h4 h4') rfl ?_
        refine set (eval_tmp (temps_gss _ _ _)) rfl (set (eval_tmp (temps_gss _ _ _)) rfl (ret (temps_gss _ _ _) ?_))
        rw [hd]; revert h; cases decide (d = d') <;> cases decide (i = i') <;> cases decide (s = s') <;> simp
      | false =>
        apply wp_seq; apply wp_seq; apply wp_skip
        refine set (r := false) rfl rfl (set (eval_tmp (temps_gss _ _ _)) rfl (ret (temps_gss _ _ _) ?_))
        rw [hd]; revert h; cases decide (d = d') <;> cases decide (i = i') <;> cases decide (s = s') <;> simp
    apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
    have snd : ∀ {le} {r : Bool} {Q : Post}, (∀ {le} {r : Bool}, K le → PTree.get (idOf 226) le = some (Val.of_bool r) → r = (decide (d = d') && (decide (i = i') && decide (s = s'))) → Q.normal E0 empty_env le m) →
        K le → PTree.get (idOf 225) le = some (Val.of_bool r) → r = (decide (d = d') && decide (i = i')) → Wp xi ge jr.fn.file_same sameS2 Q empty_env le m := fun {le r Q} last k g h => by
      refine wp_if (v := Val.of_bool r) (b := r) (eval_tmp g) (by cases r <;> rfl) ?_
      cases r with
      | true =>
        apply wp_seq; apply wp_skip
        exact set (eq hi.f3 rfl (by omega) k o3 o3' (fun _ _ => rfl) h3 h3') rfl (last (Ks k (by decide) (by decide)) (temps_gss _ _ _) (by rw [← Bool.and_assoc, ← h, Bool.true_and]))
      | false => exact wp_set (v := Val.of_bool false) rfl (last (Ks k (by decide) (by decide)) (temps_gss _ _ _) (by rw [← Bool.and_assoc, ← h, Bool.false_and]))
    refine wp_if (v := Val.of_bool (decide (d = d'))) (b := decide (d = d')) (eq hi.f1 rfl (by omega) K0 o1 o1' (fun _ _ => rfl) h1 h1') (by cases decide (d = d') <;> rfl) ?_
    cases e : decide (d = d') with
    | true =>
      apply wp_seq; apply wp_skip
      exact set (eq hi.f2 rfl (by omega) K0 o2 o2' (fun _ _ => rfl) h2 h2') rfl (snd (last (ret (by rintro _ rfl; exact ⟨rfl, rfl, rfl⟩))) (Ks K0 (by decide) (by decide)) (temps_gss _ _ _) (by rw [e, Bool.true_and]))
    | false => exact wp_set (v := Val.of_bool false) rfl (snd (last (ret (by rintro _ rfl; exact ⟨rfl, rfl, rfl⟩))) (Ks K0 (by decide) (by decide)) (temps_gss _ _ _) (by rw [e, Bool.false_and]))

end Homeros.Reader
