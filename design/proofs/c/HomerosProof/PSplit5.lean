import HomerosProof.PSplit4

/-! # `sql_split`: the loop's start, and the whole -/

namespace Homeros.Reader.Sp

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source
open Homeros.Split
open Homeros.Reader.Sv (nullP ld8)
open Homeros.Reader.Sq (ev_neg ev_ci Dat vp cp notP)

variable {xi : ExternalCalls} {ge : genv} {A : Sq.Out xi} {tb rb kb gb ob s1 s2 : block} {s : List UInt8} {e : env} {le : temp_env} {m m' m₀ m₁ : mem} {d d₀ : Dat} {cap : Nat} {bs : List Batch}
variable {l l' : List (ident × V)} {x x' : Xs} {t t1 t2 c : statement} {b : expr} {f : function} {N B : temp_env → mem → Prop} {R : val → mem → Prop}
variable {z p q start line n g : Nat} {lead com : Bool} {c : Int} {R0 : List Batch × Nat}



/-- After the loop. -/
def Dn (A : Sq.Out xi) (tb rb kb gb ob s1 s2 : block) (s : List UInt8) (z : Nat) (R0 : List Batch × Nat) (m₁ : mem) (d₀ : Dat) (le : temp_env) (m : mem) : Prop :=
  ∃ start line lead bs, Pos s z R0 z start line lead bs ∧ Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs (Lq z z start line lead) (lk []) le m

theorem loop_ok (S : Sur xi ge A tb rb kb gb ob s1 s2 s e) (F : Fin A tb rb kb gb ob s1 s2 s R0 m₁ d₀ ge e R) (hz : z ≤ s.length) (hsm : s.length < 2 ^ 31) (T : Pos s z R0 p start line lead bs)
    (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs (Lq z p start line lead) (lk []) le m) :
    Go A ge sp.fn.sql_split (snd' (fst' (P 5))) (Dn A tb rb kb gb ob s1 s2 s z R0 m₁ d₀) B R e le m := by
  show Go _ _ _ (.Sloop (.Ssequence (skip1 (.Sifthenelse (.Ebinop .Olt (tmp 69 tulong) (tmp 12 tulong) tint) .Sskip .Sbreak)) (C 0)) (skip1 (.Sset (idOf 69) (tmp 70 tulong)))) _ _ _ _ _ _
  refine go_loop (I := fun n le m => ∃ p start line lead bs, n = z - p ∧ Pos s z R0 p start line lead bs ∧ Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs (Lq z p start line lead) (lk []) le m)
    (J := fun n le m => ∃ p, n = z - p ∧ p < z ∧ Jn A tb rb kb gb ob s1 s2 s z R0 m₁ d₀ p le m) ?_ ?_ ⟨p, start, line, lead, bs, rfl, T, h⟩
  · rintro n le m ⟨p, start, line, lead, bs, rfl, T, h⟩
    refine go_seq (go_s (go_ifb (p := decide (p < z)) (aq_tr S h (by rs [])) (fun hp => go_skip ?_) fun hp => go_break ?_))
    · have hp := of_decide_eq_true hp
      refine up (c0 (B := fun _ _ => False) S F hz hsm T hp h) (fun _ _ _ _ h => ⟨h.1, h.2.1, p, rfl, hp, h.2.2⟩) (fun _ _ _ _ h => h.2.2.elim) (fun _ _ _ _ h => h) (fun _ _ _ h => h)
    · have hp := of_decide_eq_false hp
      obtain rfl : p = z := by have := T.pz; omega
      exact ⟨start, line, lead, bs, T, h⟩
  · rintro n le m ⟨p, rfl, hp, q, start, line, lead, bs, hq, T, h⟩
    exact go_s (aq_set S h (v := .l q) (l' := Lq z q start line lead) rfl trivial (by lks) fun le m h => ⟨z - q, by have := T.pz; omega, q, start, line, lead, bs, rfl, T, h⟩)

theorem end_ok (S : Sur xi ge A tb rb kb gb ob s1 s2 s e) (F : Fin A tb rb kb gb ob s1 s2 s R0 m₁ d₀ ge e R) (hz : z ≤ s.length) (hsm : s.length < 2 ^ 31) (h : Dn A tb rb kb gb ob s1 s2 s z R0 m₁ d₀ le m) :
    Go A ge sp.fn.sql_split (snd' (P 5)) N B R e le m := by
  obtain ⟨start, line, lead, bs, T, h⟩ := h
  have hps := T.ps
  have hnb := T.nb
  have eq := T.eq
  rw [split.eq_def, ite_eq_right (by omega)] at eq
  show Go _ _ _ (.Ssequence (skip1 (.Scall (some (idOf 213)) (.Evar (idOf 85) (tfun [tptr tBs, tptr tRd, tulong, tulong, tsl] tint)) [tmp 91 (tptr tBs), aR, tmp 92 tulong, tmp 12 tulong, ci 1 tint])) (.Sreturn (some (tmp 213 tint)))) _ _ _ _ _ _
  refine go_seq (go_s (add_call (a := start) (z := z) (n := 1) (iz := 12) S hps hz (by omega) (by omega) h rfl rfl rfl ⟨.Vint (ir 1), rfl, rfl⟩ (fun le m h => ?_) fun le m h => ?_))
  · obtain ⟨d, cap, h, t, -⟩ := h.ms S.N
    have t2 : Is (Es rb kb gb ob) (.i 0) _ := t (idOf 213)
    obtain ⟨m', hf, hr⟩ := F (.Vlong (lr (0 : Nat))) _ _ _ _ h (.inr (.inr (by rw [eq]; exact ⟨rfl, rfl, rfl⟩)))
    exact go_ret (v := .Vint (ir 0)) (eval_tmp (t2.elim nofun And.left)) rfl hf hr
  · obtain ⟨d, cap, h, t, -⟩ := h.ms S.N
    have t2 : Is (Es rb kb gb ob) (.i (-1)) _ := t (idOf 213)
    obtain ⟨m', hf, hr⟩ := F (.Vlong (lr (-1))) _ _ _ _ h (.inl rfl)
    exact go_ret (v := .Vint (ir (-1))) (eval_tmp (t2.elim nofun And.left)) rfl hf hr

/-- `sql_split(t, a, z, out)`: the batches of `Split.split`; or the line of a GO it refuses; or memory ran out. -/
def splitSpec (A : Sq.Out xi) (tb ob s1 s2 : block) (s : List UInt8) (d : Dat) (cap : Nat) (bs : List Batch) (a z : Nat) : FunSpec where
  pre args m := args = [.Vptr tb (ofs 0), .Vlong (lr a), .Vlong (lr z), .Vptr ob (ofs 0)] ∧ A.conn m tb ∧ s.length < 2 ^ 31 ∧ a ≤ z ∧ z ≤ s.length ∧ Bat A tb m ob d cap bs ∧
    Lit A tb s1 (ops ++ [0]) m ∧ Lit A tb s2 (bads ++ [0]) m ∧ s1 ≠ ob ∧ s2 ≠ ob ∧ ¬ d.gone s1 ∧ ¬ d.gone s2
  post _ m t v m' := A.acts t = [] ∧ ∃ d' cap' bs', Sq.Moved m d d' ∧ Sq.Step A tb d.gone (Span ob 0 24) m m' ∧ Bat A tb m' ob d' cap' bs' ∧
    (v = .Vlong (lr (-1)) ∨ (split s z a a 1 true).2 ≠ 0 ∧ v = .Vlong (lr (split s z a a 1 true).2) ∨ (split s z a a 1 true).2 = 0 ∧ v = .Vlong (lr (0 : Nat)) ∧ bs' = (split s z a a 1 true).1)

theorem rt_of {E : Env} : ∀ {l : List (ident × V)}, (∀ p ∈ l, Is E p.2 (PTree.get p.1 le)) → Rt E (lk l) le
  | [], _ => fun _ => .u
  | (i, v) :: l, h => fun j => by
    show Is E (if j = i then v else lk l j) _
    split
    · rename_i hj; rw [hj]; exact h (i, v) (.head _)
    · exact rt_of (l := l) (fun p hp => h p (.tail _ hp)) j

/-- `out->n = 0` -/
theorem zero_n (L : LayB ge) (S : Sur xi ge A tb rb kb gb ob s1 s2 s e) (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs l x le m) (hl : lk l (idOf 91) = .r 9)
    (hN : ∀ le m, Aq A tb rb kb gb ob s1 s2 s m₁ d₀ [] l (lk []) le m → N le m) : Go A ge f (.Sassign (.Efield (.Ederef (tmp 91 (tptr tBs)) tBs) (idOf 5) tulong) (ci 0 tint)) N B R e le m := by
  obtain ⟨d, cap, h, t, -⟩ := h.ms S.N
  have t91 : Is (Es rb kb gb ob) (.r 9) _ := hl ▸ t (idOf 91)
  have b := h.bat
  refine wp_num (o := 0) (n := 0) (w := .Vint (ir 0)) L.n rfl (by simp only [Exec.evalExpr, t91.q_r]; rfl) rfl rfl (fun i hi => b.room i ⟨by have := hi.1; omega, by have := hi.2; omega⟩) (by decide) (by decide) rfl rfl fun m' hW hH hL => ⟨A.nil, rfl, ?_⟩
  have hc := h.win.choose_spec.choose_spec.conn
  have st := Sq.Step.wrote hc hW b.mine.ne b.mine.own
  obtain ⟨a, n, w⟩ := h.win
  refine hN _ _ ((h.to (cap' := cap) (bs' := []) S.N st (fun _ => False.elim) (fun _ _ w => .inl ⟨w.1, by have := w.2.1; omega, by have := w.2.2; omega⟩) (.refl d) ?_ ⟨a, n, w.keep st fun _ _ w => S.N.ro w.1.symm⟩).aq S.N t rx0)
  exact {
    p := hW.load (c := .Mint64) (o := 0) b.p (n := 8) rfl fun i hi h => by have := hi.2; have := h.2.1; omega
    n := hL
    cap := hW.load b.cap (n := 8) rfl fun i hi h => by have := hi.1; have := h.2.2; omega
    room := b.room.keep hW
    mine := b.mine.step st
    size := b.size
    le := Nat.zero_le _
    some := fun q c e => by
      obtain ⟨h1, h2, h3, h4⟩ := b.some q c e
      exact ⟨A.keep h1 st.thru (fun q => q.elim h3.own id) fun i w => (h4 w.1).elim, (show Held m' q 0 ([] ++ enc bs) from h3.held st h2 id fun i _ w => h4 w.1).split.1, h3.step st, h4⟩ }

/-- `r.t = t, r.a = r.n = 0;` -/
theorem init_ok (L : LayR ge) (hr : PTree.get (idOf 62) e = some (rb, tRd)) (g : PTree.get (idOf 2) le = some (.Vptr tb (ofs 0))) (hm : Sq.Mine A tb m rb) (rr : Room m rb 0 4128) (hc : A.conn m tb) (hsm : s.length < 2 ^ 31)
    (hN : ∀ m', Win A tb rb s m' 0 0 → Sq.Step A tb (fun _ => False) (fun b _ => b = rb) m m' → N (PTree.set (idOf 192) (.Vlong (lr (0 : Nat))) le) m') : Go A ge f (fst' (P 0)) N B R e le m := by
  simp only [P, sp.body.sql_split, fst']
  have eV : ∀ {le m}, Exec.evalExpr ge e le m (.Evar (idOf 62) tRd) = some (.Vptr rb (ofs 0)) := by intro le m; simp only [Exec.evalExpr, lval_var hr]; rfl
  have cut : ∀ {m b o n t}, t ≥ o + n → Room m b 0 t → Room m b o n := fun h r i hi => r i ⟨by have := hi.1; omega, by have := hi.2; omega⟩
  refine go_seq (go_seq (go_seq (go_s ?_)))
  refine wp_sfld (n := 8) (o := 0) L.t rfl eV rfl rfl rfl (cut (by omega) rr) (by omega) (eval_tmp g) rfl rfl fun m1 w1 l1 => ⟨A.nil, rfl, ?_⟩
  refine go_set (v := .Vlong (lr (0 : Nat))) (eval_cast (v := .Vint (ir 0)) rfl rfl) ?_
  have e1 : ∀ {m}, Exec.evalExpr ge e (PTree.set (idOf 192) (.Vlong (lr (0 : Nat))) le) m (tmp 192 tulong) = some (.Vlong (lr (0 : Nat))) := eval_tmp (temps_gss _ _ _)
  refine wp_num (n := 0) (o := 0) L.n rfl eV rfl rfl (cut (by omega) (rr.keep w1)) (by omega) (by omega) e1 rfl fun m2 w2 _ l2 => ⟨A.nil, rfl, ?_⟩
  refine wp_num (n := 0) (o := 0) L.a rfl eV rfl rfl (cut (by omega) ((rr.keep w1).keep w2)) (by omega) (by omega) e1 rfl fun m3 w3 _ l3 => ⟨A.nil, rfl, ?_⟩
  have st1 := Sq.Step.wrote hc w1 hm.ne hm.own
  have h1 := hm.step st1
  have st2 := Sq.Step.wrote st1.conn w2 h1.ne h1.own
  have h2 := h1.step st2
  have st3 := Sq.Step.wrote st2.conn w3 h2.ne h2.own
  have far : ∀ {o o'}, (o + 8 ≤ o' ∨ o' + 8 ≤ o) → ∀ i, Within o 8 i → ¬ Span rb (0 + o') 8 rb i := fun h i hi hs => by have := hi.1; have := hi.2; have := hs.2.1; have := hs.2.2; omega
  refine hN _ {
    ht := w3.load (c := .Mint64) (o := 0) (w2.load (c := .Mint64) (o := 0) l1 (n := 8) rfl (far (by omega))) (n := 8) rfl (far (by omega))
    ha := l3
    hn := w3.load l2 (n := 8) rfl (far (by omega))
    held := Held.nil _ _ _
    cap := Nat.zero_le _
    le := .inl rfl
    lt := by decide
    room := ((rr.keep w1).keep w2).keep w3
    mine := h2.step st3
    conn := st3.conn
    small := hsm } (((st1.mono (fun _ _ => id) fun _ _ _ h => h.1).trans st2 (fun _ _ => id) fun _ _ _ h => h.1).trans st3 (fun _ _ => id) fun _ _ _ h => h.1)

set_option maxHeartbeats 1000000 in
theorem split_ok (L : LayR ge) (LB : LayB ge) (hsz : sizeof ge.genv_cenv tRd = zOfInt 4128) (ob s1 s2 : block) (d : Dat) (cap : Nat) (bs : List Batch) (a z : Nat)
    (hB : ∀ rb, Has xi ge A tb rb s k0 [] (idOf 64)) (hK : ∀ rb, Has xi ge A tb rb s k0 [] (idOf 82))
    (hT : ∀ rb kb p, Calls xi ge (idOf 76) [tptr tRd, tulong, tptr tint] tulong (tokenSpec A tb rb kb s1 s p))
    (hL : ∀ rb gb p z, Calls xi ge (idOf 90) [tptr tRd, tulong, tulong, tptr tulong] tsl (lineSpec A tb rb gb s2 s p z))
    (hA : ∀ rb d cap bs a z n, Calls xi ge (idOf 85) [tptr tBs, tptr tRd, tulong, tulong, tsl] tint (addSpec A tb rb ob s d cap bs a z n)) :
    Satisfies xi ge (.Internal sp.fn.sql_split) (splitSpec A tb ob s1 s2 s d cap bs a z) := by
  refine funcv (le := PTree.set (idOf 91) (.Vptr ob (ofs 0)) (PTree.set (idOf 12) (.Vlong (lr z)) (PTree.set (idOf 4) (.Vlong (lr a)) (PTree.set (idOf 2) (.Vptr tb (ofs 0)) (create_undef_temps sp.fn.sql_split.fn_temps))))) (by decide) (by decide) (by decide) rfl ?_
  rintro m ⟨hc, hsm, haz, hz, hb, hl1, hl2, h1o, h2o, h1d, h2d⟩ e m₁ V E
  have xr : (idOf 62, tRd) ∈ sp.fn.sql_split.fn_vars := by decide
  have xk : (idOf 72, tint) ∈ sp.fn.sql_split.fn_vars := by decide
  have xg : (idOf 95, tulong) ∈ sp.fn.sql_split.fn_vars := by decide
  have szr : intOfZ (sizeof ge.genv_cenv tRd) = 4128 := by rw [hsz]; rfl
  obtain ⟨s1', hmn⟩ := E.enter hc (by
    intro x hx; have hx : x ∈ [(idOf 62, (tRd : type)), (idOf 72, tint), (idOf 95, tulong)] := hx
    simp only [List.mem_cons, List.not_mem_nil, or_false] at hx; rcases hx with rfl | rfl | rfl
    · show 0 < intOfZ (sizeof ge.genv_cenv tRd); omega
    · exact (by decide : (0 : Int) < 4)
    · exact (by decide : (0 : Int) < 8))
  have N : Ap (V (idOf 62)) (V (idOf 72)) (V (idOf 95)) ob s1 s2 := {
    kr := fun h => absurd (E.inj _ xk _ xr h) (by decide)
    gr := fun h => absurd (E.inj _ xg _ xr h) (by decide)
    kg := fun h => absurd (E.inj _ xk _ xg h) (by decide)
    ro := (E.old hb.mine.valid xr).symm
    ko := (E.old hb.mine.valid xk).symm
    go := (E.old hb.mine.valid xg).symm
    s1r := (E.old hl1.mine.valid xr).symm
    s1k := (E.old hl1.mine.valid xk).symm
    s1g := (E.old hl1.mine.valid xg).symm
    s1o := h1o
    s2r := (E.old hl2.mine.valid xr).symm
    s2k := (E.old hl2.mine.valid xk).symm
    s2g := (E.old hl2.mine.valid xg).symm
    s2o := h2o }
  have ev : Ev (V (idOf 62)) (V (idOf 72)) (V (idOf 95)) e := ⟨E.get _ xr, E.get _ xk, E.get _ xg, fun i hi => E.none _ (by revert i; decide)⟩
  have S : Sur xi ge A tb (V (idOf 62)) (V (idOf 72)) (V (idOf 95)) ob s1 s2 s e := ⟨N, ev, runsS ev (hB _) (hK _), hT _ _, hL _ _, hA _⟩
  have hv2 : ∀ {b}, Mem.valid_block m b → ¬ Sq.Var sp.fn.sql_split.fn_vars V b := fun hb ⟨x, hx, h⟩ => E.old hb hx h
  have dv : ∀ {b}, d.gone b → Mem.valid_block m b := fun ⟨c, e⟩ => (hb.some _ c e).2.2.1.valid
  have nr : ¬ d.gone (V (idOf 62)) := fun g => E.new _ xr (dv g)
  have nk : ¬ d.gone (V (idOf 72)) := fun g => E.new _ xk (dv g)
  have ng : ¬ d.gone (V (idOf 95)) := fun g => E.new _ xg (dv g)
  have b1 := hb.step s1' id (fun _ _ => id) (fun _ _ => id) fun _ _ _ => id
  have F : Fin A tb (V (idOf 62)) (V (idOf 72)) (V (idOf 95)) ob s1 s2 s (split s z a a 1 true) m₁ d ge e (fun v m' => ∃ d' cap' bs', Sq.Moved m d d' ∧ Sq.Step A tb d.gone (Span ob 0 24) m m' ∧ Bat A tb m' ob d' cap' bs' ∧
      (v = .Vlong (lr (-1)) ∨ (split s z a a 1 true).2 ≠ 0 ∧ v = .Vlong (lr (split s z a a 1 true).2) ∨ (split s z a a 1 true).2 = 0 ∧ v = .Vlong (lr (0 : Nat)) ∧ bs' = (split s z a a 1 true).1)) := by
    intro v m' bs' d' cap' M hv
    obtain ⟨m'', hf, st'⟩ := E.exit hmn M.step (fun x hx g => E.new _ hx (dv g))
    have hq : ∀ q, d'.gone q → ¬ Sq.Var sp.fn.sql_split.fn_vars V q := fun q ⟨c, g⟩ hx => (M.mv q c g).elim (fun g => hv2 (dv g) hx) fun nv => by
      obtain ⟨x, hx, e⟩ := hx; exact nv (e ▸ (hmn _ hx).valid)
    refine ⟨m'', hf, d', cap', bs', (Sq.Moved.refl d).trans M.mv fun _ => s1'.valid, ?_, M.bat.step st' (hv2 hb.mine.valid) hq (fun _ _ => id) fun _ _ _ => id, hv⟩
    exact ((s1'.mono (F' := d.gone) (fun _ _ => False.elim) fun _ _ _ => False.elim).trans M.step (fun _ _ => id) fun b i hb h => h.elim id fun h => by
      rcases h with h | h | h
      · exact (E.old hb xr h.symm).elim
      · exact (E.old hb xk h.symm).elim
      · exact (E.old hb xg h.symm).elim).trans st' (fun b hb h => (hv2 hb h).elim) fun _ _ _ => False.elim
  rw [sp.fn.sql_split.fn_body_eq]
  show Go _ _ _ (.Ssequence (fst' (P 0)) (P 1)) _ _ _ _ _ _
  refine go_seq (init_ok L ev.r (by rw [temps_gso _ _ (by decide), temps_gso _ _ (by decide), temps_gso _ _ (by decide), temps_gss]) (hmn _ xr) ((E.own _ xr).room (n := 4128) szr) s1'.conn hsm fun m2 w st => ?_)
  have M : Ms A tb (V (idOf 62)) (V (idOf 72)) (V (idOf 95)) ob s1 s2 s m₁ d d cap bs m2 := {
    win := ⟨0, 0, w⟩
    bat := b1.step st id (fun _ _ => id) (fun _ _ h => N.ro h) fun q _ g h => nr (h ▸ g)
    mv := .refl d
    step := st.mono (fun _ _ => False.elim) fun _ _ _ h => .inr (.inl h)
    kM := (hmn _ xk).step st
    gM := (hmn _ xg).step st
    kR := (hmn _ xk).room st ((E.own _ xk).room (n := 4) rfl) id
    gR := (hmn _ xg).room st ((E.own _ xg).room (n := 8) rfl) id
    l1 := ⟨(hl1.mine.step s1').held st (hl1.mine.held s1' hl1.held id fun _ _ => id) id fun _ _ h => N.s1r h, (hl1.mine.step s1').step st⟩
    l2 := ⟨(hl2.mine.step s1').held st (hl2.mine.held s1' hl2.held id fun _ _ => id) id fun _ _ h => N.s2r h, (hl2.mine.step s1').step st⟩
    nr := nr
    nk := nk
    ng := ng
    n1 := h1d
    n2 := h2d }
  have h := M.aq (l := [(idOf 4, .l a), (idOf 12, .l z), (idOf 91, .r 9)]) (le := PTree.set (idOf 192) (.Vlong (lr (0 : Nat))) (PTree.set (idOf 91) (.Vptr ob (ofs 0)) (PTree.set (idOf 12) (.Vlong (lr z)) (PTree.set (idOf 4) (.Vlong (lr a)) (PTree.set (idOf 2) (.Vptr tb (ofs 0)) (create_undef_temps sp.fn.sql_split.fn_temps)))))) N (rt_of (by
      simp only [List.forall_mem_cons]
      refine ⟨?_, ?_, ?_, nofun⟩
      · rw [temps_gso _ _ (by decide), temps_gso _ _ (by decide), temps_gso _ _ (by decide), temps_gss]; exact is_l rfl (by omega)
      · rw [temps_gso _ _ (by decide), temps_gso _ _ (by decide), temps_gss]; exact is_l rfl (by omega)
      · rw [temps_gso _ _ (by decide), temps_gss]; exact .inr ⟨rfl, show (0 : Nat) < 2 ^ 32 by decide⟩)) rx0
  show Go _ _ _ (.Ssequence (skip1 (.Sset (idOf 92) (tmp 4 tulong))) (P 2)) _ _ _ _ _ _
  refine go_seq (go_s (aq_set S h (v := .l a) (l' := [(idOf 92, .l a), (idOf 4, .l a), (idOf 12, .l z), (idOf 91, .r 9)]) rfl trivial (by lks) fun le m h => ?_))
  show Go _ _ _ (.Ssequence (skip1 (.Sset (idOf 93) (.Ecast (ci 1 tint) tulong))) (P 3)) _ _ _ _ _ _
  refine go_seq (go_s (aq_set S h (v := .l 1) (l' := [(idOf 93, .l 1), (idOf 92, .l a), (idOf 4, .l a), (idOf 12, .l z), (idOf 91, .r 9)]) (by rs []) trivial (by lks) fun le m h => ?_))
  show Go _ _ _ (.Ssequence (skip1 (.Sset (idOf 94) (ci 1 tint))) (P 4)) _ _ _ _ _ _
  refine go_seq (go_s (aq_set S h (v := .i 1) (l' := [(idOf 94, .i 1), (idOf 93, .l 1), (idOf 92, .l a), (idOf 4, .l a), (idOf 12, .l z), (idOf 91, .r 9)]) (by rs []) trivial (by lks) fun le m h => ?_))
  show Go _ _ _ (.Ssequence (skip1 (.Sassign (.Efield (.Ederef (tmp 91 (tptr tBs)) tBs) (idOf 5) tulong) (ci 0 tint))) (P 5)) _ _ _ _ _ _
  refine go_seq (go_s (zero_n LB S h rfl fun le m h => ?_))
  show Go _ _ _ (.Ssequence (.Ssequence (skip1 (.Sset (idOf 69) (tmp 4 tulong))) (snd' (fst' (P 5)))) (snd' (P 5))) _ _ _ _ _ _
  refine go_seq (go_seq (go_s (aq_set S h (v := .l a) (l' := Lq z a a 1 true) rfl trivial (by lks) fun le m h => ?_)))
  have hnil : ([] : List Batch).length = 0 := rfl
  exact up (loop_ok (B := fun _ _ => False) S F hz hsm ⟨Nat.le_refl _, haz, Nat.le_refl _, by omega, by omega, rfl⟩ h) (fun _ _ _ _ h => ⟨h.1, h.2.1, end_ok S F hz hsm h.2.2⟩) (fun _ _ _ _ h => h.2.2.elim) (fun _ _ _ _ h => h) (fun _ _ _ h => h)

end Homeros.Reader.Sp
