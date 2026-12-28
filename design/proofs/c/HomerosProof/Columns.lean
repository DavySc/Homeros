import HomerosProof.Step

/-! # `lsp_u16` and `lsp_u16_byte`

Both walk `s` one `step` at a time; what they return is `units` and `byteOf`
of the specification. -/

namespace Homeros

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

open Homeros.U16 (len units byteOf width)

/-! ## The specification, one step on -/

theorem lenAt_le (s : List UInt8) (i : Nat) (h : i < s.length) : 1 ≤ lenAt s i ∧ i + lenAt s i ≤ s.length := by
  have hl : (s.drop i).length = s.length - i := by simp
  unfold lenAt
  split
  · rename_i h'; rw [h'] at hl; simp at hl; omega
  · rename_i a r h'; rw [h'] at hl; simp at hl
    have := U16.len_le a r; have := U16.len_pos a r; omega

theorem units_drop (s : List UInt8) (i : Nat) (h : i < s.length) :
    units (s.drop i) = width (lenAt s i) + units (s.drop (i + lenAt s i)) := by
  have hl : (s.drop i).length = s.length - i := by simp
  rw [← List.drop_drop]
  unfold lenAt
  split
  · rename_i h'; rw [h'] at hl; simp at hl; omega
  · rename_i a r h'
    have := U16.len_pos a r
    rw [h', units]; congr 2
    rw [show len a r = (len a r - 1) + 1 by omega, List.drop_succ_cons]; rfl

theorem byteOf_drop (s : List UInt8) (i c : Nat) (h : i < s.length) :
    byteOf (s.drop i) c = if c < width (lenAt s i) then 0
      else lenAt s i + byteOf (s.drop (i + lenAt s i)) (c - width (lenAt s i)) := by
  have hl : (s.drop i).length = s.length - i := by simp
  rw [← List.drop_drop]
  unfold lenAt
  split
  · rename_i h'; rw [h'] at hl; simp at hl; omega
  · rename_i a r h'
    have := U16.len_pos a r
    rw [h', byteOf]; congr 3
    rw [show len a r = (len a r - 1) + 1 by omega, List.drop_succ_cons]; rfl

theorem width_le (s : List UInt8) (i : Nat) (h : i < s.length) : 1 ≤ width (lenAt s i) ∧ width (lenAt s i) ≤ lenAt s i := by
  have := lenAt_le s i h; unfold width; split <;> omega

/-! ## The bodies -/

abbrev U := prog.id.u
abbrev K := prog.id.k
abbrev W := prog.id.w
abbrev T1 := idOf 72
abbrev T2 := idOf 73

abbrev condS : statement :=
  .Ssequence .Sskip (.Sifthenelse (.Ebinop .Olt (.Etempvar I tulong) (.Etempvar N tulong) tint) .Sskip .Sbreak)
abbrev callS : statement :=
  .Ssequence (.Ssequence .Sskip (.Scall (some T1) (.Evar prog.id.«u16:step» (tfun [tptr tuchar, tulong, tulong] tulong))
    [.Etempvar S (tptr tuchar), .Etempvar N tulong, .Etempvar I tulong])) (.Sset K (.Etempvar T1 tulong))
abbrev widthS : statement :=
  .Ssequence .Sskip (.Sifthenelse (.Ebinop .Oeq (.Etempvar K tulong) (ci 4 tint) tint)
    (.Ssequence .Sskip (.Sset T2 (.Ecast (ci 2 tint) tint))) (.Ssequence .Sskip (.Sset T2 (.Ecast (ci 1 tint) tint))))
abbrev zeroS (x : ident) : statement := .Ssequence .Sskip (.Sset x (.Ecast (ci 0 tint) tulong))
abbrev nextS : statement := .Ssequence .Sskip (.Sset I (.Ebinop .Oadd (.Etempvar I tulong) (.Etempvar K tulong) tulong))
abbrev giveS (x : ident) : statement := .Ssequence .Sskip (.Sreturn (some (.Etempvar x tulong)))

abbrev u16Loop : statement :=
  .Ssequence condS (.Ssequence callS (.Ssequence
    (.Ssequence widthS (.Sset U (.Ebinop .Oadd (.Etempvar U tulong) (.Etempvar T2 tint) tulong))) nextS))
abbrev byteLoop : statement :=
  .Ssequence condS (.Ssequence callS (.Ssequence
    (.Ssequence widthS (.Sset W (.Ecast (.Etempvar T2 tint) tulong)))
    (.Ssequence
      (.Ssequence .Sskip (.Sifthenelse (.Ebinop .Olt (.Etempvar C tulong)
        (.Ebinop .Oadd (.Etempvar U tulong) (.Etempvar W tulong) tulong) tint) (giveS I) .Sskip))
      (.Ssequence (.Ssequence .Sskip (.Sset U (.Ebinop .Oadd (.Etempvar U tulong) (.Etempvar W tulong) tulong))) nextS))))

kernel_rfl u16_body : prog.body.lsp_u16 =
  .Ssequence (zeroS I) (.Ssequence (zeroS U) (.Ssequence (.Sloop u16Loop .Sskip) (giveS U)))
kernel_rfl byte_body : prog.body.lsp_u16_byte =
  .Ssequence (zeroS I) (.Ssequence (zeroS U) (.Ssequence (.Sloop byteLoop .Sskip) (giveS I)))

/-! ## The pieces both loops share -/

variable {xi : ExternalCalls} {ge : genv}

/-- `step` can be called. -/
def HasStep (ge : genv) : Prop := ∃ b, Genv.find_symbol ge.genv_genv prog.id.«u16:step» = some b ∧
  Genv.find_funct ge.genv_genv (.Vptr b Ptrofs.zero) = some (.Internal prog.fn.«u16:step»)

/-- The temporaries at the top of a loop: `i` and `u`, and `c` as it came. -/
structure At (b : block) (ofs : ptrofs) (s : List UInt8) (vc : Option val) (i u : Nat) (le : temp_env) : Prop where
  gs : PTree.get S le = some (.Vptr b ofs)
  gn : PTree.get N le = some (.Vlong (lr s.length))
  gc : PTree.get C le = vc
  gi : PTree.get I le = some (.Vlong (lr i))
  gu : PTree.get U le = some (.Vlong (lr u))

abbrev Apart (t : ident) : Prop := S ≠ t ∧ N ≠ t ∧ C ≠ t ∧ I ≠ t ∧ U ≠ t

theorem At.set {b ofs s vc i u le} (h : At b ofs s vc i u le) {t : ident} (ht : Apart t) (v : val) :
    At b ofs s vc i u (PTree.set t v le) :=
  ⟨by rw [temps_gso _ _ ht.1]; exact h.gs, by rw [temps_gso _ _ ht.2.1]; exact h.gn,
   by rw [temps_gso _ _ ht.2.2.1]; exact h.gc, by rw [temps_gso _ _ ht.2.2.2.1]; exact h.gi,
   by rw [temps_gso _ _ ht.2.2.2.2]; exact h.gu⟩

theorem At.setU {b ofs s vc i u le} (h : At b ofs s vc i u le) (u' : Nat) :
    At b ofs s vc i u' (PTree.set U (.Vlong (lr u')) le) :=
  ⟨by rw [temps_gso _ _ (by decide)]; exact h.gs, by rw [temps_gso _ _ (by decide)]; exact h.gn,
   by rw [temps_gso _ _ (by decide)]; exact h.gc, by rw [temps_gso _ _ (by decide)]; exact h.gi, temps_gss _ _ _⟩

theorem At.setI {b ofs s vc i u le} (h : At b ofs s vc i u le) (i' : Nat) :
    At b ofs s vc i' u (PTree.set I (.Vlong (lr i')) le) :=
  ⟨by rw [temps_gso _ _ (by decide)]; exact h.gs, by rw [temps_gso _ _ (by decide)]; exact h.gn,
   by rw [temps_gso _ _ (by decide)]; exact h.gc, temps_gss _ _ _, by rw [temps_gso _ _ (by decide)]; exact h.gu⟩

section
variable {f : function} {m : mem} {b : block} {ofs : ptrofs} {s : List UInt8} {vc : Option val} {i u : Nat} {Q : Post}
  {le : temp_env}

theorem wp_cond (hn : s.length < 2 ^ 64) (hi : i ≤ s.length) (gi : PTree.get I le = some (.Vlong (lr i)))
    (gn : PTree.get N le = some (.Vlong (lr s.length)))
    (h1 : i < s.length → Q.normal E0 empty_env le m) (h2 : i = s.length → Q.brk E0 empty_env le m) :
    Wp xi ge f condS Q empty_env le m := by
  apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool (decide (i < s.length))) (b := decide (i < s.length)) ?_ (by simp [typeof]) ?_
  · simp only [Exec.evalExpr, gi, gn, typeof, Exec.lt_ll, lr_ltu (show i < 2 ^ 64 by omega) hn]
  · by_cases hlt : i < s.length
    · rw [decide_eq_true hlt]; exact wp_skip (h1 hlt)
    · rw [decide_eq_false hlt]; exact wp_break (h2 (by omega))

theorem wp_callS (hge : HasStep ge) (hm : Bytes m b ofs s) (hn : s.length < 2 ^ 64) (hi : i < s.length)
    (h : At b ofs s vc i u le)
    (hq : ∀ le', At b ofs s vc i u le' → PTree.get K le' = some (.Vlong (lr (lenAt s i))) → Q.normal E0 empty_env le' m) :
    Wp xi ge f callS Q empty_env le m := by
  obtain ⟨bl, hsym, hfun⟩ := hge
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_call (vf := .Vptr bl Ptrofs.zero) (vargs := [.Vptr b ofs, .Vlong (lr s.length), .Vlong (lr i)])
    _ _ (step_ok b ofs s i) rfl ?_ ?_ hfun rfl ⟨rfl, hm, hn, hi⟩ ?_
  · simp only [Exec.evalExpr, Exec.lvalOfVar, show PTree.get prog.id.«u16:step» empty_env = none from PTree.gempty _ _, hsym]
    rfl
  · simp only [Exec.evalExprlist, Exec.evalExpr, h.gs, h.gn, h.gi]; rfl
  · rintro t v m' ⟨rfl, rfl, rfl⟩
    refine wp_set (v := .Vlong (lr (lenAt s i))) (by simp only [Exec.evalExpr, set_opttemp]; exact temps_gss _ _ _) ?_
    exact hq _ ((h.set (by decide) _).set (by decide) _) (temps_gss _ _ _)

theorem wp_widthS (hi : i < s.length) (hn : s.length < 2 ^ 64) (h : At b ofs s vc i u le)
    (hk : PTree.get K le = some (.Vlong (lr (lenAt s i))))
    (hq : ∀ le', At b ofs s vc i u le' → PTree.get K le' = some (.Vlong (lr (lenAt s i))) →
      PTree.get T2 le' = some (.Vint (ir (width (lenAt s i)))) → Q.normal E0 empty_env le' m) :
    Wp xi ge f widthS Q empty_env le m := by
  have hl := lenAt_le s i hi
  apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool (decide (lenAt s i = 4))) (b := decide (lenAt s i = 4)) ?_ (by simp [typeof]) ?_
  · simp only [Exec.evalExpr, hk, typeof, Exec.eq_li, cast_int_long_ir (show InInt 4 by omega)]
    rw [show (4 : Int) = ((4 : Nat) : Int) from rfl, lr_eq (by omega) (by omega)]
  · by_cases h4 : lenAt s i = 4
    · rw [decide_eq_true h4]
      apply wp_seq; apply wp_skip
      refine wp_set (v := .Vint (ir 2)) rfl (hq _ (h.set (by decide) _) (by rw [temps_gso _ _ (by decide)]; exact hk) ?_)
      rw [h4]; exact temps_gss _ _ _
    · rw [decide_eq_false h4]
      apply wp_seq; apply wp_skip
      refine wp_set (v := .Vint (ir 1)) rfl (hq _ (h.set (by decide) _) (by rw [temps_gso _ _ (by decide)]; exact hk) ?_)
      rw [show width (lenAt s i) = 1 by simp [width, h4]]; exact temps_gss _ _ _

theorem wp_next (h : At b ofs s vc i u le) {k : Nat} (hk : PTree.get K le = some (.Vlong (lr k)))
    (hq : ∀ le', At b ofs s vc (i + k) u le' → Q.normal E0 empty_env le' m) :
    Wp xi ge f nextS Q empty_env le m := by
  apply wp_seq; apply wp_skip
  refine wp_set (v := .Vlong (lr ((i + k : Nat) : Int))) ?_ (hq _ (h.setI _))
  simp only [Exec.evalExpr, h.gi, hk, typeof, Exec.add_ll, lr_add]; rfl

theorem wp_give {x : ident} {v : Nat} (hf : f.fn_return = tulong) (hx : PTree.get x le = some (.Vlong (lr v)))
    (h : Q.ret E0 (.Vlong (lr v)) m) : Wp xi ge f (giveS x) Q empty_env le m := by
  apply wp_seq; apply wp_skip; apply wp_return_some_eval
  simp only [Exec.evalExpr, hx, typeof, hf, Exec.cast_ll, free_empty]
  exact h

theorem wp_zero {x : ident} (hq : Q.normal E0 empty_env (PTree.set x (.Vlong (lr (0 : Nat))) le) m) :
    Wp xi ge f (zeroS x) Q empty_env le m := by
  apply wp_seq; apply wp_skip
  refine wp_set ?_ hq
  simp only [Exec.evalExpr, typeof, Exec.cast_il, cast_int_long_ir (show InInt 0 by omega)]; rfl

end

/-! ## `lsp_u16` -/

/-- `lsp_u16(s, n)` returns `units s`. -/
def u16Spec (b : block) (ofs : ptrofs) (s : List UInt8) : FunSpec where
  pre args m := args = [.Vptr b ofs, .Vlong (lr s.length)] ∧ Bytes m b ofs s ∧ s.length < 2 ^ 64
  post _ m t v m' := t = E0 ∧ m' = m ∧ v = .Vlong (lr (units s))

theorem u16_ok (hge : HasStep ge) (b : block) (ofs : ptrofs) (s : List UInt8) :
    Satisfies xi ge (.Internal prog.fn.lsp_u16) (u16Spec b ofs s) := by
  let le0 := PTree.set N (.Vlong (lr s.length)) (PTree.set S (.Vptr b ofs) (create_undef_temps prog.fn.lsp_u16.fn_temps))
  refine satisfies_internal (Entry := fun _ m₀ e le m => e = empty_env ∧ le = le0 ∧ m = m₀) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    exact ⟨empty_env, le0, m, ⟨.nil _, norepet_of_nodup (by decide),
      fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, .nil _ _, rfl⟩, rfl, rfl, rfl⟩
  · rintro args m₀ ⟨rfl, hm, hn⟩
    rw [triple_iff_wp]
    rintro e le m ⟨rfl, rfl, rfl⟩
    rw [prog.fn.lsp_u16.fn_body_eq, u16_body]
    apply wp_seq; apply wp_zero
    apply wp_seq; apply wp_zero
    have h0 : At b ofs s (PTree.get C le0) 0 0 (PTree.set U (.Vlong (lr (0 : Nat))) (PTree.set I (.Vlong (lr (0 : Nat))) le0)) := by
      constructor <;> simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
    apply wp_seq
    refine wp_loop
      (I := fun v t e' le' m' => t = E0 ∧ e' = empty_env ∧ m' = m ∧ ∃ i u, v = s.length - i ∧ i ≤ s.length ∧ u ≤ i ∧
        units s = u + units (s.drop i) ∧ At b ofs s (PTree.get C le0) i u le')
      (J := fun v t e' le' m' => t = E0 ∧ e' = empty_env ∧ m' = m ∧ ∃ i u, s.length - i < v ∧ i ≤ s.length ∧ u ≤ i ∧
        units s = u + units (s.drop i) ∧ At b ofs s (PTree.get C le0) i u le') ?_ ?_
      (n := s.length) ⟨rfl, rfl, rfl, 0, 0, by simp, by simp, by simp, by simp, h0⟩
    · rintro v t e' le' m' ⟨rfl, rfl, rfl, i, u, rfl, hi, hu, hs, ha⟩
      apply wp_seq
      refine wp_cond hn hi ha.gi ha.gn (fun hlt => ?_) (fun he => ?_)
      · have hl := lenAt_le s i hlt
        have hw := width_le s i hlt
        apply wp_seq
        refine wp_callS hge hm hn hlt ha fun le1 ha hk => ?_
        apply wp_seq; apply wp_seq
        refine wp_widthS hlt hn ha hk fun le2 ha hk ht => ?_
        refine wp_set (v := .Vlong (lr ((u + width (lenAt s i) : Nat) : Int))) ?_ ?_
        · simp only [Exec.evalExpr, ha.gu, ht, typeof, Exec.add_li, signed_ir (show InInt (width (lenAt s i) : Int) by
            unfold width; split <;> omega), lr_add]; rfl
        refine wp_next (k := lenAt s i) (ha.setU _) (by rw [temps_gso _ _ (by decide)]; exact hk) fun le3 ha => ?_
        refine ⟨rfl, rfl, rfl, _, _, ?_, ?_, ?_, ?_, ha⟩
        · omega
        · omega
        · omega
        · rw [hs, units_drop s i hlt]; omega
      · refine wp_give rfl (v := units s) ?_ ⟨rfl, rfl, rfl⟩
        rw [ha.gu, hs, he]; simp [units]
    · rintro v t e' le' m' ⟨rfl, rfl, rfl, i, u, hv, hi, hu, hs, ha⟩
      exact wp_skip ⟨_, hv, rfl, rfl, rfl, i, u, rfl, hi, hu, hs, ha⟩

/-! ## `lsp_u16_byte` -/

/-- `lsp_u16_byte(s, n, c)` returns `byteOf s c`. -/
def byteSpec (b : block) (ofs : ptrofs) (s : List UInt8) (c : Nat) : FunSpec where
  pre args m := args = [.Vptr b ofs, .Vlong (lr s.length), .Vlong (lr c)] ∧ Bytes m b ofs s ∧ s.length < 2 ^ 64 ∧ c < 2 ^ 64
  post _ m t v m' := t = E0 ∧ m' = m ∧ v = .Vlong (lr (byteOf s c))

theorem byte_ok (hge : HasStep ge) (b : block) (ofs : ptrofs) (s : List UInt8) (c : Nat) :
    Satisfies xi ge (.Internal prog.fn.lsp_u16_byte) (byteSpec b ofs s c) := by
  let le0 := PTree.set C (.Vlong (lr c)) (PTree.set N (.Vlong (lr s.length))
    (PTree.set S (.Vptr b ofs) (create_undef_temps prog.fn.lsp_u16_byte.fn_temps)))
  refine satisfies_internal (Entry := fun _ m₀ e le m => e = empty_env ∧ le = le0 ∧ m = m₀) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    exact ⟨empty_env, le0, m, ⟨.nil _, norepet_of_nodup (by decide),
      fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, .nil _ _, rfl⟩, rfl, rfl, rfl⟩
  · rintro args m₀ ⟨rfl, hm, hn, hc⟩
    rw [triple_iff_wp]
    rintro e le m ⟨rfl, rfl, rfl⟩
    rw [prog.fn.lsp_u16_byte.fn_body_eq, byte_body]
    apply wp_seq; apply wp_zero
    apply wp_seq; apply wp_zero
    have h0 : At b ofs s (some (.Vlong (lr c))) 0 0 (PTree.set U (.Vlong (lr (0 : Nat))) (PTree.set I (.Vlong (lr (0 : Nat))) le0)) := by
      constructor <;> simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
    apply wp_seq
    refine wp_loop
      (I := fun v t e' le' m' => t = E0 ∧ e' = empty_env ∧ m' = m ∧ ∃ i u, v = s.length - i ∧ i ≤ s.length ∧ u ≤ i ∧ u ≤ c ∧
        byteOf s c = i + byteOf (s.drop i) (c - u) ∧ At b ofs s (some (.Vlong (lr c))) i u le')
      (J := fun v t e' le' m' => t = E0 ∧ e' = empty_env ∧ m' = m ∧ ∃ i u, s.length - i < v ∧ i ≤ s.length ∧ u ≤ i ∧ u ≤ c ∧
        byteOf s c = i + byteOf (s.drop i) (c - u) ∧ At b ofs s (some (.Vlong (lr c))) i u le') ?_ ?_
      (n := s.length) ⟨rfl, rfl, rfl, 0, 0, by simp, by simp, by simp, by simp, by simp, h0⟩
    · rintro v t e' le' m' ⟨rfl, rfl, rfl, i, u, rfl, hi, hu, huc, hs, ha⟩
      apply wp_seq
      refine wp_cond hn hi ha.gi ha.gn (fun hlt => ?_) (fun he => ?_)
      · have hl := lenAt_le s i hlt
        have hw := width_le s i hlt
        rw [byteOf_drop s i _ hlt] at hs
        apply wp_seq
        refine wp_callS hge hm hn hlt ha fun le1 ha hk => ?_
        apply wp_seq; apply wp_seq
        refine wp_widthS hlt hn ha hk fun le2 ha hk ht => ?_
        refine wp_set (v := .Vlong (lr (width (lenAt s i)))) ?_ ?_
        · simp only [Exec.evalExpr, ht, typeof, Exec.cast_il, cast_int_long_ir (show InInt (width (lenAt s i) : Int) by
            unfold width; split <;> omega)]
        have hk' := hk
        rw [← temps_gso (.Vlong (lr (width (lenAt s i)))) le2 (show K ≠ W by decide)] at hk'
        have ha' := ha.set (t := W) (by decide) (.Vlong (lr (width (lenAt s i))))
        have hW : PTree.get W (PTree.set W (.Vlong (lr (width (lenAt s i)))) le2) = _ := temps_gss _ _ _
        generalize PTree.set W (.Vlong (lr (width (lenAt s i)))) le2 = le3 at ha' hk' hW ⊢
        apply wp_seq; apply wp_seq; apply wp_skip
        refine wp_if (v := Val.of_bool (decide (c < u + width (lenAt s i)))) (b := decide (c < u + width (lenAt s i))) ?_ (by simp [typeof]) ?_
        · simp only [Exec.evalExpr, ha'.gc, ha'.gu, hW, typeof, Exec.add_ll, lr_add, Exec.lt_ll]
          rw [← Int.natCast_add, lr_ltu hc (by omega)]
        by_cases hlt' : c < u + width (lenAt s i)
        · rw [decide_eq_true hlt']
          refine wp_give rfl (v := byteOf s c) ?_ ⟨rfl, rfl, rfl⟩
          rw [ha'.gi, hs, ite_eq_left (by omega)]; rfl
        · rw [decide_eq_false hlt']
          apply wp_skip
          rw [ite_eq_right (by omega)] at hs
          apply wp_seq; apply wp_seq; apply wp_skip
          refine wp_set (v := .Vlong (lr ((u + width (lenAt s i) : Nat) : Int))) ?_ ?_
          · simp only [Exec.evalExpr, ha'.gu, hW, typeof, Exec.add_ll, lr_add]; rfl
          refine wp_next (k := lenAt s i) (ha'.setU _) (by rw [temps_gso _ _ (by decide)]; exact hk') fun le4 ha => ?_
          refine ⟨rfl, rfl, rfl, _, _, ?_, ?_, ?_, ?_, ?_, ha⟩
          · omega
          · omega
          · omega
          · omega
          · rw [hs, show c - u - width (lenAt s i) = c - (u + width (lenAt s i)) by omega]; omega
      · refine wp_give rfl (v := byteOf s c) ?_ ⟨rfl, rfl, rfl⟩
        rw [ha.gi, hs, he]; simp [byteOf]
    · rintro v t e' le' m' ⟨rfl, rfl, rfl, i, u, hv, hi, hu, huc, hs, ha⟩
      exact wp_skip ⟨_, hv, rfl, rfl, rfl, i, u, rfl, hi, hu, huc, hs, ha⟩

end Homeros
