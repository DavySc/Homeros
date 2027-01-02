import HomerosProof.PGo

/-! # `go_line`, from its start -/

namespace Homeros.Reader.Sp

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source
open Homeros.Split
open Homeros.Reader.Sv (nullP ld8)

variable {xi : ExternalCalls} {ge : genv} {A : Sq.Out xi} {tb rb eb sb db vb : block} {s : List UInt8} {e : env} {le : temp_env} {m m' m₀ m₁ : mem}

variable {p z : Nat} {r : Homeros.Split.Go} {RR : val → mem → Prop} {c d : Int}

/-- What follows GO, at `p`, when it may be a separator. -/
def sep (s : List UInt8) (z p : Nat) : Homeros.Split.Go :=
  let p1 := upto isBlank s z p
  let p2 := upto isDigit s z p1
  let p3 := upto isBlank s z p2
  let p4 := if p3 + 1 < z ∧ ch s p3 = 45 ∧ ch s (p3 + 1) = 45 then upto (fun c => c ≠ 10) s z p3 else p3
  if p4 < z ∧ ch s p4 ≠ 10 then .refused
  else .cut (if p1 = p2 then 1 else Split.num ((s.drop p1).take (min 24 (p2 - p1)))) (if p4 < z then p4 + 1 else z)

theorem go_sep (s : List UInt8) (p z : Nat) : goLine s p z = if ¬ ((if p < z then ch s p else 10) = 45 ∧ (if p + 1 < z then ch s (p + 1) else 10) = 45) ∧ (if p < z then ch s p else 10) ≠ 10 ∧ (if p < z then ch s p else 10) ≠ 45 ∧ ¬ isBlank (if p < z then ch s p else 10)
    then if (if p < z then ch s p else 10) ∈ own then .refused else .sql else sep s z p := rfl

set_option maxRecDepth 100000 in
theorem g4 (H : RunG xi ge A tb rb eb sb s e) (F : Rg ge A tb rb eb db vb s e m₁ r RR) (L : Lv A tb rb sb db vb e m₁) (hM : ∀ l, Calls xi ge (idOf 81) [tptr (tptr tschar), tptr tschar] tsl (numSpec A tb vb db l))
    (hz : z ≤ s.length) (hs : s.length < 2 ^ 31) (hp : p ≤ z) (d : Dg A tb rb db vb s m₁ m₀)
    (k : K (Eg rb eb sb) (Jg A tb rb eb sb s m₀) (Lg p z) (lk []) le m) (T : r = sep s z p) : Tg xi ge A RR e 4 le m := by
  gtm 4 5
  refine go_seq (go_scanw (H m₀) (s := s) (z := z) hp (P := isBlank) (L := fun j => Lg j z) (M := fun j => (idOf 203, bi (decide (j < z) && isBlank (ch s j))) :: Lg j z) k (fun j h1 h2 => ⟨?_, ?_⟩) (fun j h1 h2 => ?_) fun le m k => ?_)
  · tg []
  · rg []
  · tg []
  gtm 5 6
  refine go_seq (go_to (H m₀) k (l' := (idOf 5, .l 0) :: Lg (upto isBlank s z p) z) (x' := lk []) ?_ fun le m k => g6 H F L hM hz hs (upto_le hp) d k T)
  tg []

theorem own_bads {c : Int} : c ∈ own ↔ ∃ i, ∃ h : i < 8, ((bads[i]'h).toNat : Int) = c := by
  rw [show own = bads.map fun b => (b.toNat : Int) from rfl, List.mem_iff_getElem]
  simp only [List.length_map, List.getElem_map]; rfl
theorem sb0 : (if 0 < (bads ++ [0]).length then V.s 0 else V.u) = V.s 0 := rfl
theorem bads_ok : ∀ i, ∀ h : i < 8, 0 < (bads[i]'h).toNat ∧ (bads[i]'h).toNat < 128 := by decide

set_option maxRecDepth 100000 in
set_option maxHeartbeats 2000000 in
theorem g3 (H : RunG xi ge A tb rb eb sb s e) (F : Rg ge A tb rb eb db vb s e m₁ r RR) (L : Lv A tb rb sb db vb e m₁) (hM : ∀ l, Calls xi ge (idOf 81) [tptr (tptr tschar), tptr tschar] tsl (numSpec A tb vb db l))
    (hz : z ≤ s.length) (hs : s.length < 2 ^ 31) (hp : p ≤ z) (dd : Dg A tb rb db vb s m₁ m₀)
    (k : K (Eg rb eb sb) (Jg A tb rb eb sb s m₀) ((idOf 86, bi (decide (c = 45) && decide (d = 45))) :: (idOf 65, .i c) :: Lg p z) (lk []) le m)
    (T : r = if ¬ (c = 45 ∧ d = 45) ∧ c ≠ 10 ∧ c ≠ 45 ∧ ¬ isBlank c then if c ∈ own then .refused else .sql else sep s z p) : Tg xi ge A RR e 3 le m := by
  gtm 3 4
  refine go_seq (go_cnd (H m₀) k (l' := (idOf 201, bi (!(decide (c = 45) && decide (d = 45)) && decide (c ≠ 10) && decide (c ≠ 45) && !isBlank c)) :: (idOf 65, .i c) :: Lg p z) (x' := lk []) (p := !(decide (c = 45) && decide (d = 45)) && decide (c ≠ 10) && decide (c ≠ 45) && !isBlank c) ?_ ?_ (fun h le m' k => ?_) fun h le m' k => go_skip ?_)
  · tg []
  · rg []
  · rw [ite_eq_left (by simp at h ⊢; grind)] at T
    refine go_seq (go_to (H m₀) k (l' := (idOf 87, .s 0) :: (idOf 65, .i c) :: Lg p z) (x' := lk []) ?_ fun le m k => ?_)
    · tg [sb0, c_as]
    refine go_seq (go_loop (I := fun n le m => ∃ i, n = 8 - i ∧ i ≤ 8 ∧ (∀ j (h : j < 8), j < i → ((bads[j]'h).toNat : Int) ≠ c) ∧ K (Eg rb eb sb) (Jg A tb rb eb sb s m₀) ((idOf 87, .s i) :: (idOf 65, .i c) :: Lg p z) (lk []) le m)
      (J := fun n le m => ∃ i, 8 - i < n ∧ i ≤ 8 ∧ (∀ j (h : j < 8), j < i → ((bads[j]'h).toNat : Int) ≠ c) ∧ K (Eg rb eb sb) (Jg A tb rb eb sb s m₀) ((idOf 87, .s i) :: (idOf 65, .i c) :: Lg p z) (lk []) le m) ?_ ?_
      ⟨0, rfl, by decide, fun _ _ h => (nomatch h), k⟩)
    · rintro n le m ⟨i, rfl, h1, h2, k⟩
      by_cases h8 : i < 8
      · obtain ⟨b1, b2⟩ := bads_ok i h8
        have hb : (bads ++ [0])[i]? = some (bads[i]'h8) := by rw [List.getElem?_append_left h8]; exact List.getElem?_eq_getElem h8
        have hv : sval (bads[i]'h8) = ((bads[i]'h8).toNat : Int) := ite_eq_left b2
        have hlen : i + 1 < (bads ++ [0]).length := Nat.succ_lt_succ h8
        have hm : c = ((bads[i]'h8).toNat : Int) → c ∈ own := fun h => own_bads.2 ⟨i, h8, h.symm⟩
        by_cases he : ((bads[i]'h8).toNat : Int) = c
        · rw [ite_eq_left (hm he.symm)] at T
          have hc0 : ¬ c = 0 := by omega
          rw [he] at hv
          refine go_seq (go_seq (go_to (H m₀) k (l' := (idOf 197, bi false) :: (idOf 87, .s i) :: (idOf 65, .i c) :: Lg p z) (x' := lk []) ?_ fun le m k => go_ifb (p := false) (tr_ok (ev_ok (H m₀).fits ((H m₀).rx k.i) k.t _) ?_) (fun h => nomatch h) fun _ => go_break ?_))
          · tg [hb, hv, hc0]
          · rg []
          · refine go_seq (go_to (H m₀) k (l' := (idOf 198, .i (-1)) :: (idOf 65, .i c) :: Lg p z) (x' := lk []) ?_ fun le m k => go_rve (H m₀) k (v := .q (-1)) (by rg [show sp.fn.go_line.fn_return = tsl from rfl]) trivial (F.refused T _ (dd.go k.i)))
            tg [hb, hv, hc0]
        · have hc0 : ¬ ((bads[i]'h8).toNat : Int) = 0 := by omega
          refine go_seq (go_seq (go_to (H m₀) k (l' := (idOf 197, bi true) :: (idOf 87, .s i) :: (idOf 65, .i c) :: Lg p z) (x' := lk []) ?_ fun le m k => go_ifb (p := true) (tr_ok (ev_ok (H m₀).fits ((H m₀).rx k.i) k.t _) ?_) (fun _ => go_skip ?_) fun h => nomatch h))
          · tg [hb, hv, hc0, he]
          · rg []
          · refine go_to (H m₀) k (l' := (idOf 87, .s (i + 1)) :: (idOf 65, .i c) :: Lg p z) (x' := lk []) ?_ fun le m k => ⟨i + 1, by omega, h8, fun j hj hji => ?_, k⟩
            · tg [hlen]
            · rcases Nat.lt_succ_iff_lt_or_eq.1 hji with h | rfl
              · exact h2 j hj h
              · exact he
      · have : i = 8 := by omega
        subst this
        have hb : (bads ++ [0])[8]? = some 0 := rfl
        have hv : sval 0 = 0 := rfl
        have hc' : c ∉ own := fun h => by obtain ⟨j, hj, h⟩ := own_bads.1 h; exact h2 j hj hj h
        rw [ite_eq_right hc'] at T
        refine go_seq (go_seq (go_to (H m₀) k (l' := (idOf 197, bi false) :: (idOf 87, .s 8) :: (idOf 65, .i c) :: Lg p z) (x' := lk []) ?_ fun le m k => go_ifb (p := false) (tr_ok (ev_ok (H m₀).fits ((H m₀).rx k.i) k.t _) ?_) (fun h => nomatch h) fun _ => go_break ?_))
        · tg [hb, hv]
        · rg []
        · refine go_seq (go_to (H m₀) k (l' := (idOf 198, .i 0) :: (idOf 65, .i c) :: Lg p z) (x' := lk []) ?_ fun le m k => go_rve (H m₀) k (v := .q 0) (by rg [show sp.fn.go_line.fn_return = tsl from rfl]) trivial (F.sql T _ (dd.go k.i)))
          tg [hb, hv]
    · rintro n le m ⟨i, h0, h⟩
      exact go_skip ⟨_, h0, i, rfl, h⟩
  · rw [ite_eq_right (by simp at h ⊢; grind)] at T
    exact g4 H F L hM hz hs hp dd ⟨k.t.keep (by rg []), k.i⟩ T

set_option maxRecDepth 100000 in
theorem g0 (H : RunG xi ge A tb rb eb sb s e) (F : Rg ge A tb rb eb db vb s e m₁ (goLine s p z) RR) (L : Lv A tb rb sb db vb e m₁) (hM : ∀ l, Calls xi ge (idOf 81) [tptr (tptr tschar), tptr tschar] tsl (numSpec A tb vb db l))
    (hz : z ≤ s.length) (hs : s.length < 2 ^ 31) (hp : p ≤ z) (d : Dg A tb rb db vb s m₁ m₀)
    (k : K (Eg rb eb sb) (Jg A tb rb eb sb s m₀) (Lg p z) (lk []) le m) : Tg xi ge A RR e 0 le m := by
  have T := go_sep s p z
  have ci : ∀ i, InInt (if i < z then ch s i else 10) := fun i => by split; exact ch_in; exact ⟨by decide, by decide⟩
  have hc := ci p
  have h0 : 0 ≤ if p < z then ch s p else 10 := by split; exact ch_nn (by omega); decide
  generalize hcv : (if p < z then ch s p else 10) = c at T hc h0
  generalize hdv : (if p + 1 < z then ch s (p + 1) else 10) = d at T
  gtm 0 1
  refine go_seq (go_to (H m₀) k (l' := (idOf 65, .i c) :: Lg p z) (x' := lk []) ?_ fun le m k => ?_)
  · tg [← hcv]
    all_goals simp
  gtm 1 2
  refine go_seq (go_to (H m₀) k (l' := (idOf 73, .i d) :: (idOf 65, .i c) :: Lg p z) (x' := lk []) ?_ fun le m k => ?_)
  · tg [← hdv]
    all_goals simp
  gtm 2 3
  refine go_seq (go_to (H m₀) k (l' := (idOf 86, bi (decide (c = 45) && decide (d = 45))) :: (idOf 65, .i c) :: Lg p z) (x' := lk []) ?_ fun le m k => ?_)
  · tg []
  exact g3 H F L hM hz hs hp ‹_› k T

/-! ## The function -/

/-- `func` for a function with variables in memory. -/
theorem funcv {fn : function} {args : List val} {P : mem → Prop} {R : mem → val → mem → Prop} (hv : (fn.fn_vars.map Prod.fst).Nodup) (hp : (fn.fn_params.map Prod.fst).Nodup) (hd : ∀ x ∈ fn.fn_params.map Prod.fst, ∀ y ∈ fn.fn_temps.map Prod.fst, x ≠ y)
    {le : temp_env} (hb : bind_parameter_temps fn.fn_params args (create_undef_temps fn.fn_temps) = some le)
    (h : ∀ m, P m → ∀ e m₁ V, Lcl ge m fn.fn_vars e m₁ V → Go A ge fn fn.fn_body (fun _ _ => False) (fun _ _ => False) (R m) e le m₁) :
    Satisfies xi ge (.Internal fn) { pre := fun a m => a = args ∧ P m, post := fun _ m t v m' => A.acts t = [] ∧ R m v m' } := by
  refine Homeros.Reader.Sq.framed hv hp hd ?_
  rintro _ m ⟨rfl, hm⟩
  exact ⟨le, hb, fun e m₁ V L => up (h m hm e m₁ V L) (fun _ _ _ _ h => h.2.2.elim) (fun _ _ _ _ h => h.2.2.elim) (fun _ _ _ _ h => h.elim) (fun _ _ _ h => h)⟩

def lineSpec (A : Sq.Out xi) (tb rb eb sb : block) (s : List UInt8) (p z : Nat) : FunSpec where
  pre args m := args = [.Vptr rb (ofs 0), .Vlong (lr p), .Vlong (lr z), .Vptr eb (ofs 0)] ∧ (∃ a n, Win A tb rb s m a n) ∧ p ≤ z ∧ z ≤ s.length ∧ Room m eb 0 8 ∧ Sq.Mine A tb m eb ∧ eb ≠ rb ∧ Lit A tb sb (bads ++ [0]) m ∧ sb ≠ rb ∧ sb ≠ eb
  post _ m t v m' := A.acts t = [] ∧ (∃ a n, Win A tb rb s m' a n) ∧ match goLine s p z with
    | .sql => v = .Vlong (lr (0 : Nat)) ∧ Sq.Step A tb (fun _ => False) (Span rb 8 4112) m m'
    | .refused => v = .Vlong (lr (-1)) ∧ Sq.Step A tb (fun _ => False) (Span rb 8 4112) m m'
    | .cut n g => v = .Vlong (lr n) ∧ Mem.load .Mint64 m' eb (zOfInt (0 : Nat)) = some (.Vlong (lr g)) ∧ Sq.Step A tb (fun _ => False) (fun b i => Span rb 8 4112 b i ∨ Span eb 0 8 b i) m m'

set_option maxRecDepth 100000 in
theorem line_ok (hs : Genv.find_symbol ge.genv_genv (idOf 89) = some sb) (hB : Has xi ge A tb rb s sb (bads ++ [0]) (idOf 64)) (hK : Has xi ge A tb rb s sb (bads ++ [0]) (idOf 82))
    (hM : ∀ vb db l, Calls xi ge (idOf 81) [tptr (tptr tschar), tptr tschar] tsl (numSpec A tb vb db l)) (p z : Nat) : Satisfies xi ge (.Internal sp.fn.go_line) (lineSpec A tb rb eb sb s p z) := by
  refine funcv (le := PTree.set (idOf 70) (.Vptr eb (ofs 0)) (PTree.set (idOf 12) (.Vlong (lr z)) (PTree.set (idOf 69) (.Vlong (lr p)) (PTree.set (idOf 62) (.Vptr rb (ofs 0)) (create_undef_temps sp.fn.go_line.fn_temps))))) (by decide) (by decide) (by decide) rfl ?_
  rintro m ⟨⟨a, n, w⟩, hp, hz, hr, hm, her, lt, hsr, hse⟩ e m₁ V E
  have hsm := w.small
  have ix : (idOf 88, .Tarray tschar (zOfInt 24) at0) ∈ sp.fn.go_line.fn_vars := .head _
  have iv : (idOf 9, tptr tschar) ∈ sp.fn.go_line.fn_vars := .tail _ (.head _)
  obtain ⟨s1, hmn⟩ := E.enter w.conn (by
    intro x hx; have hx : x ∈ [(idOf 88, (.Tarray tschar (zOfInt 24) at0 : type)), (idOf 9, tptr tschar)] := hx
    simp only [List.mem_cons, List.not_mem_nil, or_false] at hx; rcases hx with rfl | rfl
    · exact (by decide : (0 : Int) < 24)
    · exact (by decide : (0 : Int) < 8))
  have w1 := w.keep s1 (fun _ _ => False.elim)
  have L : Lv A tb rb sb (V (idOf 88)) (V (idOf 9)) e m₁ := {
    gd := E.get _ ix
    gv := E.get _ iv
    n81 := E.none _ (by decide)
    md := hmn _ ix
    mv := hmn _ iv
    rd := (E.own _ ix).room (n := 24) rfl
    rv := (E.own _ iv).room (n := 8) rfl
    dr := E.old w.mine.valid ix
    vr := E.old w.mine.valid iv
    ds := E.old lt.mine.valid ix
    vs := E.old lt.mine.valid iv
    dv := fun h => absurd (E.inj _ iv _ ix h) (by decide) }
  have H : RunG xi ge A tb rb eb sb s e := runsG (fitsG (E.none _ (by decide)) hs) (E.none _ (by decide)) (E.none _ (by decide)) hB hK
  have d : Dg A tb rb (V (idOf 88)) (V (idOf 9)) s m₁ m₁ := ⟨.refl s1.conn, a, n, w1⟩
  have k : K (Eg rb eb sb) (Jg A tb rb eb sb s m₁) (Lg p z) (lk []) (PTree.set (idOf 70) (.Vptr eb (ofs 0)) (PTree.set (idOf 12) (.Vlong (lr z)) (PTree.set (idOf 69) (.Vlong (lr p)) (PTree.set (idOf 62) (.Vptr rb (ofs 0)) (create_undef_temps sp.fn.go_line.fn_temps))))) m₁ := by
    refine ⟨fun i => ?_, ⟨⟨fun _ _ _ h => (nomatch h), lt.mine.held s1 lt.held (fun h => h) fun _ _ h => h⟩, .refl s1.conn, ⟨a, n, w1⟩, fun _ _ _ h => (nomatch h), fun _ => ⟨lt.mine.step s1, hsr⟩⟩⟩
    show Is _ (if i = idOf 62 then _ else if i = idOf 69 then _ else if i = idOf 12 then _ else if i = idOf 70 then _ else _) _
    split
    · subst_vars; rw [temps_gso _ _ (by decide), temps_gso _ _ (by decide), temps_gso _ _ (by decide), temps_gss]; exact .inr ⟨rfl, show (0 : Nat) < 2 ^ 32 by decide⟩
    · split
      · subst_vars; rw [temps_gso _ _ (by decide), temps_gso _ _ (by decide), temps_gss]; exact is_l rfl (by omega)
      · split
        · subst_vars; rw [temps_gso _ _ (by decide), temps_gss]; exact is_l rfl (by omega)
        · split
          · subst_vars; rw [temps_gss]; exact .inr ⟨rfl, show (0 : Nat) < 2 ^ 32 by decide⟩
          · exact .u
  rw [sp.fn.go_line.fn_body_eq]
  refine g0 (m₁ := m₁) (db := V (idOf 88)) (vb := V (idOf 9)) H ?_ L (hM _ _) hz hsm hp d k
  have hv2 : ∀ {b}, Mem.valid_block m b → ¬ Sq.Var sp.fn.go_line.fn_vars V b := fun hb ⟨x, hx, h⟩ => E.old hb hx h
  -- leaving
  have out : ∀ {m'} {W : block → Z → Prop}, Sq.Step A tb (fun _ => False) (fun b i => W b i ∨ b = V (idOf 88) ∨ b = V (idOf 9)) m₁ m' → (∃ a n, Win A tb rb s m' a n) →
      ∃ m'', Mem.free_list m' (blocks_of_env ge e) = some m'' ∧ Sq.Step A tb (fun _ => False) W m m'' ∧ Sq.Step A tb (Sq.Var sp.fn.go_line.fn_vars V) (fun _ _ => False) m' m'' ∧ ∃ a n, Win A tb rb s m'' a n := by
    rintro m' W st ⟨a, n, w'⟩
    obtain ⟨m'', hf, st'⟩ := E.exit hmn st (fun _ _ => False.elim)
    have h1 : Sq.Step A tb (fun _ => False) W m m' := (s1.mono (fun _ _ => False.elim) fun _ _ _ => False.elim).trans st (fun _ _ => False.elim) fun b i hb h => h.elim (fun h => h) fun h => h.elim (fun h => (E.old hb ix h.symm).elim) fun h => (E.old hb iv h.symm).elim
    exact ⟨m'', hf, h1.trans st' (fun b hb h => (hv2 hb h).elim) fun _ _ _ => False.elim, st', a, n, w'.keep st' (fun _ _ => False.elim) (hv2 w.mine.valid)⟩
  refine ⟨fun h m' d => ?_, fun h m' d => ?_, fun n g h m' m'' d hw hl => ?_, fun m' d => ?_⟩
  · obtain ⟨m'', hf, h1, -, h2⟩ := out d.step d.win
    exact ⟨m'', hf, h2, by rw [h]; exact ⟨rfl, h1⟩⟩
  · obtain ⟨m'', hf, h1, -, h2⟩ := out d.step d.win
    exact ⟨m'', hf, h2, by rw [h]; exact ⟨rfl, h1⟩⟩
  · have me := (hm.step s1).step d.step
    have st := Sq.Step.wrote d.step.conn hw me.ne me.own
    obtain ⟨a, c, w'⟩ := d.win
    obtain ⟨m3, hf, h1, h3, h2⟩ := out (W := fun b i => Span rb 8 4112 b i ∨ Span eb 0 8 b i) ((d.step.mono (fun _ _ => False.elim) fun b i _ h => h.elim (fun h => .inl (.inl h)) .inr).trans st (fun _ _ => False.elim) fun b i _ h => .inl (.inr h)) ⟨a, c, w'.keep st fun i _ h => her h.1.symm⟩
    exact ⟨m3, hf, h2, by rw [h]; exact ⟨rfl, (me.step st).load h3 hl rfl (hv2 hm.valid) fun _ _ => False.elim, h1⟩⟩
  · exact (hm.step s1).room d.step (hm.room s1 hr False.elim) False.elim

end Homeros.Reader.Sp
