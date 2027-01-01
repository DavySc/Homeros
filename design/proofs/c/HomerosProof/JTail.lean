import HomerosProof.JFail

/-! # `journal_base`: what a part still owes, and its last part -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv} {f : function} {Q : Post} {e : env} {le : temp_env} {m m' : mem}

/-- `x = PIECE(a, n);` for one piece. -/
abbrev slot1 (v : ident) (a n : expr) (rest : statement) : statement :=
  .Ssequence (skip1 (.Sassign (.Efield (.Evar v tV) IB (tptr .Tvoid)) a)) (.Ssequence (skip1 (.Sassign (.Efield (.Evar v tV) IL tulong) n)) rest)

theorem wp_slot1 (hl : VLayout ge) {v : ident} {vb : block} {a n : expr} {rest : statement} {p : Pc} {w1 w2 : val} (hv : PTree.get v e = some (vb, tV))
    (hr : Room m vb 0 16) (hp : (∃ b o, p.v = .Vptr b (ofs o)) ∨ ∃ n, p.v = .Vlong n)
    (ha : Exec.evalExpr ge e le m a = some w1) (hac : sem_cast w1 (typeof a) (tptr .Tvoid) m = some p.v)
    (hn : ∀ m', Wrote vb 0 16 m m' → Exec.evalExpr ge e le m' n = some w2 ∧ sem_cast w2 (typeof n) tulong m' = some (.Vlong (lr p.s.length)))
    (hq : ∀ m', Wrote vb 0 16 m m' → Slots m' vb [p] → Wp xi ge f rest Q e le m') : Wp xi ge f (slot1 v a n rest) Q e le m := by
  have ev : ∀ {m}, Exec.evalExpr ge e le m (.Evar v tV) = some (.Vptr vb (ofs 0)) := fun {m} => by simp only [Exec.evalExpr, Exec.lvalOfVar, hv]; rfl
  have sub : ∀ {d b i}, d + 8 ≤ 16 → Span vb (0 + d) 8 b i → Span vb 0 16 b i := fun hd hs => ⟨hs.1, by have := hs.2.1; omega, by have := hs.2.2; omega⟩
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_sfld (n := 8) hl.base rfl ev rfl rfl rfl (fun j hj => hr j ⟨by have := hj.1; omega, by have := hj.2; omega⟩) (by omega) ha hac
    (by rcases hp with ⟨b, o, hp⟩ | ⟨n, hp⟩ <;> rw [hp] <;> rfl) fun m1 w1' l1 => ?_
  obtain ⟨hn1, hn2⟩ := hn m1 (w1'.mono fun _ _ => sub (d := 0) (by omega))
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_sfld (n := 8) hl.len rfl ev rfl rfl rfl (fun j hj => hr.keep w1' j ⟨by have := hj.1; omega, by have := hj.2; omega⟩) (by omega) hn1 hn2 rfl fun m2 w2' l2 => ?_
  exact hq m2 ((w1'.mono fun _ _ => sub (d := 0) (by omega)).trans (w2'.mono fun _ _ => sub (d := 8) (by omega)))
    ((Slots.nil m2 vb).snoc (p := p) (w2'.load l1 (n := 8) rfl fun i hi hs => by have := hi.2; have := hs.2.1; simp only [List.length_nil] at *; omega) l2)

abbrev bvs := jr.fn.journal_base.fn_vars

/-- What holds all through `journal_base`. -/
structure BE (O : Sys xi ge) (T : TextLib xi ge) (f : function) (jb xb : block) (tx : List UInt8) (m₀ : mem) (e : env) (m₁ : mem) (V : ident → block) : Prop where
  L : Lcl ge m₀ bvs e m₁ V
  vj : Mem.valid_block m₀ jb
  vs : Mem.valid_block m₀ O.sig
  ve : Mem.valid_block m₀ O.err
  is_ : T.Is m₀ xb tx
  foot : ∀ b, T.foot m₀ xb b → Mem.valid_block m₀ b ∧ b ≠ O.sig ∧ b ≠ O.err ∧ b ≠ jb
  ret : f.fn_return = tint
  lab : ∀ k, find_label FAIL f.fn_body k = some (failJ, .Kseq failR k)
  hj : JLayout ge
  hl : VLayout ge
  ha : appendFn O.toOs

abbrev BW (O : Os xi ge) (jb : block) (V : ident → block) := Loc bvs V (JW O jb)

/-- The bytes `r` are still to be written, of a record that makes the journal `N` long: when they are there the
function gives 0, and when they do not fit it gives back the room. -/
structure Owe (O : Os xi ge) (jb : block) (x : Jr) (N : Nat) (m₁ : mem) (V : ident → block) (e : env) (r : List UInt8) (R : trace → val → mem → Prop) : Prop where
  done : ∀ t m' d ms, Only (BW O jb V) m₁ m' → Jown O m' jb { x with based := true, len := N, dirty := d, ms := ms } → Put O x.fd t r → d = true →
    ∃ m3, Mem.free_list m' (blocks_of_env ge e) = some m3 ∧ R t (.Vint (ir 0)) m3
  undo : ∀ t m' d ms, Only (BW O jb V) m₁ m' → Jown O m' jb { x with dirty := d, ms := ms } → (x.dirty = true → d = true) →
    (∃ ws : List (List UInt8), ws.flatten <+: r ∧ ws.flatten.length < r.length ∧ (O.ops x.fd t = ws.map .write ++ [.cut x.len] ∨ O.ops x.fd t = ws.map .write)) →
    ∃ m3, Mem.free_list m' (blocks_of_env ge e) = some m3 ∧ R t (.Vint (ir (-1))) m3

theorem Owe.next {O : Os xi ge} {jb x N m₁ V} {a r : List UInt8} {R} {t : trace} (h : Owe O jb x N m₁ V e (a ++ r) R) (hp : Put O x.fd t a) :
    Owe O jb x N m₁ V e r fun t' => R (t ++ t') := by
  obtain ⟨ws, h1, rfl⟩ := hp
  refine ⟨fun t' m' d ms w J ⟨ws', h3, h4⟩ hd => h.done _ m' d ms w J ⟨ws ++ ws', by rw [O.app, h1, h3, List.map_append], by rw [List.flatten_append, h4]⟩ hd,
    fun t' m' d ms w J hd ⟨ws', h3, h4, h5⟩ => h.undo _ m' d ms w J hd ⟨ws ++ ws', ?_, ?_, ?_⟩⟩
  · rw [List.flatten_append]; exact (List.prefix_append_right_inj _).2 h3
  · rw [List.flatten_append, List.length_append, List.length_append]; omega
  · rw [O.app, h1, List.map_append]; exact h5.imp (fun h => by rw [h, List.append_assoc]) fun h => by rw [h]

/-- A variable as a piece is loose from what `append` writes. -/
theorem BE.loose {O : Sys xi ge} {T : TextLib xi ge} {jb xb tx m₀ m₁ V} (B : BE O T f jb xb tx m₀ e m₁ V) {v y : ident × type} {n : Nat} {s} (hv : v ∈ bvs) (hy : y ∈ bvs) (hn : y.1 ≠ v.1) :
    Loose (AW O.toOs jb (V v.1) 0 n) ⟨.Vptr (V y.1) (ofs 0), s⟩ := fun b o h _ i _ hh => by
  simp only [Common.Values.val.Vptr.injEq] at h
  obtain ⟨rfl, -⟩ := h
  exact hh.elim (B.L.old B.vs hy) fun hh => hh.elim (B.L.old B.ve hy) fun hh => hh.elim (fun hh => hn (B.L.inj _ hy _ hv hh.1)) fun hh => B.L.old B.vj hy hh.1

theorem ok_var {b : block} {s : List UInt8} (h : Held m b 0 s) (hs : s.length < 2 ^ 63) : PcOk m ⟨.Vptr b (ofs 0), s⟩ :=
  ⟨.inl ⟨_, _, rfl⟩, hs, .inr ⟨_, _, rfl, h, by dsimp only; omega⟩⟩

/-- A part of the record is appended. -/
theorem wp_part {O : Sys xi ge} {T : TextLib xi ge} {jb xb tx m₀ m₁ V} (B : BE O T f jb xb tx m₀ e m₁ V) {x : Jr} {N l r : Nat} {d : Bool} {ms} {k : Int} {ps : List Pc} {a : expr} {rest : statement} {q : List UInt8} {v : ident × type}
    (hv : v ∈ bvs) (hr : [JJ, LEN].contains (idOf r) = false) (gJ : PTree.get JJ le = some (.Vptr jb (ofs 0))) (gL : PTree.get LEN le = some (.Vlong (lr x.len))) (hk : k = ps.length)
    (hva : Exec.evalExpr ge e le m a = some (.Vptr (V v.1) (ofs 0))) (hca : sem_cast (.Vptr (V v.1) (ofs 0)) (typeof a) (tptr tV) m = some (.Vptr (V v.1) (ofs 0)))
    (w : Only (BW O.toOs jb V) m₁ m) (G : Jown O.toOs m jb { x with len := l, dirty := d, ms := ms }) (hdy : x.dirty = true → d = true) (hs : Slots m (V v.1) ps) (hok : ∀ p ∈ ps, PcOk m p) (hlo : ∀ p ∈ ps, Loose (AW O.toOs jb (V v.1) 0 ps.length) p)
    (hrm : Room m (V v.1) 0 (16 * ps.length)) (hfew : ps.length < 2 ^ 31) (hne : 0 < (cat ps).length) (hsh : (cat ps).length < 2 ^ 63) (H : Owe O.toOs jb x N m₁ V e (cat ps ++ q) Q.ret)
    (hq : ∀ t m' ms v', Only (AW O.toOs jb (V v.1) 0 ps.length) m m' → Only (BW O.toOs jb V) m₁ m' → Jown O.toOs m' jb { x with len := l + (cat ps).length, dirty := true, ms := ms } →
      Owe O.toOs jb x N m₁ V e q (Q.after t).ret → Put O.toOs x.fd t (cat ps) → Wp xi ge f rest (Q.after t) e (PTree.set (idOf r) v' le) m') : Wp xi ge f (appS r a k rest) Q e le m := by
  have up : ∀ {m'}, Only (AW O.toOs jb (V v.1) 0 ps.length) m m' → Only (BW O.toOs jb V) m₁ m' := fun w' => w.trans (w'.mono fun b i h =>
    h.elim (fun h => .inr (.inl h)) fun h => h.elim (fun h => .inr (.inr (.inl h))) fun h => h.elim (fun h => .inl ⟨_, hv, h.1⟩) fun h => .inr (.inr (.inr h)))
  refine wp_app O B.hj B.ha (l := x.len) (y := { x with len := l, dirty := d, ms := ms }) (ps := ps) B.ret B.lab (B.L.none _ (by decide)) (B.L.none _ (by decide)) hr gJ gL hk hva hca
    ⟨G.j, G.room, hs.vec hok hfew, hrm, rfl, hlo, G.js, G.je, fun h => B.L.old B.vj hv h.symm, B.L.old B.vs hv, B.L.old B.ve hv, hsh⟩
    (fun t m' ms v' w' J P => hq t m' ms v' w' (up w') J (H.next P) P) fun t m' w' J ⟨s, h1, h2, ws, h3, h4⟩ => H.undo t m' _ _ (up w') J hdy ⟨ws, ?_, ?_, h4.symm.symm⟩
  · rw [h3]; exact h1.trans (List.prefix_append _ _)
  · rw [h3, List.length_append]; rcases h2 with rfl | h2
    · show 0 < _; omega
    · omega

abbrev S2 : ident := idOf 2
abbrev HV : ident := idOf 119
abbrev V2 : ident := idOf 192
abbrev hvE : expr := .Evar HV (tarray tulong 4)
abbrev tailS : statement :=
  .Ssequence (.Ssequence (skip1 (.Scall (some (idOf 232)) (.Evar (idOf 120) (tfun [tuint, tptr .Tvoid, tulong] tuint)) [.Evar S2 tuint, hvE, .Esizeof (tarray tulong 4) tulong])) (.Sassign (.Evar S2 tuint) (tmp 232 tuint)))
    (slot1 V2 (.Ecast (addr S2 tuint) (tptr .Tvoid)) (ci 4 tint)
      (appS 233 (addr V2 tV) 1 (.Ssequence (skip1 (.Sassign (jf 16 tint) (ci 1 tint))) (.Ssequence (retS (ci 0 tint)) (.Ssequence (.Slabel FAIL failJ) failR)))))

theorem iS2 : (S2, tuint) ∈ bvs := by decide
theorem iHV : (HV, tarray tulong 4) ∈ bvs := by decide
theorem iV2 : (V2, tV) ∈ bvs := by decide

/-- The last part: the sum over the head and the text's own sum. -/
theorem wp_tail {O : Sys xi ge} {T : TextLib xi ge} {jb xb tx m₀ m₁ V} (B : BE O T f jb xb tx m₀ e m₁ V) (hh : hashFn xi ge) {x : Jr} {N l : Nat} {d : Bool} {ms} {s : BitVec 32} {h : List UInt8}
    (gJ : PTree.get JJ le = some (.Vptr jb (ofs 0))) (gL : PTree.get LEN le = some (.Vlong (lr x.len))) (w : Only (BW O.toOs jb V) m₁ m) (G : Jown O.toOs m jb { x with len := l, dirty := d, ms := ms }) (hdy : x.dirty = true → d = true)
    (hs : Held m (V S2) 0 (Homeros.le 4 s.toNat)) (hH : Held m (V HV) 0 h) (hhl : h.length = 32) (hN : l + 4 = N) (H : Owe O.toOs jb x N m₁ V e (Homeros.le 4 (Hash.hash s h).toNat) Q.ret) :
    Wp xi ge f tailS Q e le m := by
  have toW : ∀ {x o n b i}, x ∈ bvs → Span (V x.1) o n b i → BW O.toOs jb V b i := fun hx h => .inl ⟨_, hx, h.1⟩
  have ls : Mem.load .Mint32 m (V S2) (zOfInt (0 : Nat)) = some (.Vint (Hash.ofBV s)) := by
    rw [hs.load32 (le_length _ _) rfl, num_le _ _ (by have := s.isLt; omega)]
    rfl
  apply wp_seq; apply wp_seq
  refine wp_calls (hh (V HV) (ofs 0) h s) (B.L.none _ (by decide)) (vargs := [.Vint (Hash.ofBV s), .Vptr (V HV) (ofs 0), .Vlong (lr h.length)])
    (argsC ((eval_var (B.L.get _ iS2)).trans ls) rfl (argsC (eval_array (B.L.get _ iHV)) rfl (args1 (v := .Vlong (lr h.length)) (by rw [hhl]; simp only [Exec.evalExpr]; rfl) rfl))) ⟨rfl, hH.bytes (by omega), by omega⟩ ?_
  rintro _ _ m' ⟨rfl, hm, rfl⟩
  obtain rfl : m = m' := hm.symm
  refine wp_vset (n := 4) (v := .Vint (Hash.ofBV (Hash.hash s h))) (B.L.get _ iS2) rfl rfl (B.L.room w iS2 rfl) (eval_tmp (got_call _ _ _)) rfl fun m1 w1 h1 => ?_
  have hS1 : Held m1 (V S2) 0 (Homeros.le 4 (Hash.hash s h).toNat) := Held.of_store32 (Hash.hash s h).isLt h1
  have W1 := w.trans (w1.mono fun _ _ => toW iS2)
  have g1 : PTree.get JJ (set_opttemp (some (idOf 232)) (.Vint (Hash.ofBV (Hash.hash s h))) le) = some (.Vptr jb (ofs 0)) := (temps_gso _ _ (by decide)).trans gJ
  have g2 : PTree.get LEN (set_opttemp (some (idOf 232)) (.Vint (Hash.ofBV (Hash.hash s h))) le) = some (.Vlong (lr x.len)) := (temps_gso _ _ (by decide)).trans gL
  show Wp xi ge _ _ _ e (set_opttemp (some (idOf 232)) (Common.Values.val.Vint (Hash.ofBV (Hash.hash s h))) le) m1
  revert g1 g2; generalize set_opttemp (some (idOf 232)) (Common.Values.val.Vint (Hash.ofBV (Hash.hash s h))) le = le1; intro g1 g2
  have hsz : intOfZ (sizeof ge.genv_cenv tV) = 16 := by rw [B.hl.size]; rfl
  have Gv : ∀ {m m' y o n} {z : Jr}, y ∈ bvs → Jown O.toOs m jb z → Wrote (V y.1) o n m m' → Jown O.toOs m' jb z := fun hy h w =>
    ⟨h.j.keep w fun _ _ hs => B.L.old B.vj hy hs.1.symm, h.room.keep w, h.js, h.je⟩
  refine wp_slot1 B.hl (p := ⟨.Vptr (V S2) (ofs 0), Homeros.le 4 (Hash.hash s h).toNat⟩) (B.L.get _ iV2) (B.L.room W1 iV2 hsz) (.inl ⟨_, _, rfl⟩) (eval_cast (eval_addr' (B.L.get _ iS2)) rfl) rfl
    (fun _ _ => ⟨by simp only [Exec.evalExpr]; rfl, rfl⟩) fun m2 w2 s2 => ?_
  have W2 := W1.trans (w2.mono fun _ _ => toW iV2)
  have hS2 := hS1.only w2 fun _ _ hs => (show V S2 ≠ V V2 from fun h => absurd (B.L.inj _ iS2 _ iV2 h) (by decide)) hs.1
  have c1 : cat [⟨.Vptr (V S2) (ofs 0), Homeros.le 4 (Hash.hash s h).toNat⟩] = Homeros.le 4 (Hash.hash s h).toNat := by simp [cat]
  refine wp_part B (v := (V2, tV)) (q := []) (r := 233) iV2 (by decide) g1 g2 (by rfl) (eval_addr' (B.L.get _ iV2)) rfl W2 (Gv iV2 (Gv iS2 G w1) w2) hdy s2
    (fun p hp => by rw [List.mem_singleton.1 hp]; exact ok_var hS2 (by rw [le_length]; decide)) (fun p hp => by rw [List.mem_singleton.1 hp]; exact B.loose iV2 iS2 (by decide)) (B.L.room W2 iV2 hsz) (by dsimp only [List.length]; decide)
    (by rw [c1, le_length]; decide) (by rw [c1, le_length]; decide) (by rw [c1, List.append_nil]; exact H) fun t m3 ms' v' w3 W3 J H' P => ?_
  rw [c1, le_length] at J
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_setJ (n := 4) B.hj.based J ((temps_gso _ _ (by decide)).trans g1) rfl rfl (by decide) (by omega) (v := .Vint (ir 1)) (w := .Vint (ir 1)) (by simp only [Exec.evalExpr]) rfl rfl (fun _ w l => J.j.putBased (b := true) w l) fun m4 w4 G4 => ?_
  subst hN
  obtain ⟨m5, h5, h6⟩ := H.done t m4 _ _ (W3.trans (w4.mono fun _ _ h => .inr h)) G4 (by rw [← c1]; exact P) rfl
  apply wp_seq
  refine wp_ret (i := ir 0) B.ret (by simp only [Exec.evalExpr]) rfl ⟨m5, h5, ?_⟩
  show Q.ret _ _ _
  simpa only [append_E0, E0_append, Post.after, seqPost] using h6

end Homeros.Reader
