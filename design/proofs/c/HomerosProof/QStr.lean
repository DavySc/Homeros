import HomerosProof.QWorld

/-! # Str: `grow`, `str_add` and `str_free` (src/str/str.c) -/

namespace Homeros.Reader.Sq

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source
open Homeros.Reader.Sv (nullP ld8 retI dbl wp_retI adr)

variable {xi : ExternalCalls} {ge : genv} {A : Out xi} {tb : block} {f : function} {Q : Post} {e : env} {le : temp_env} {m m' m'' : mem}

abbrev stD : expr := .Ederef (tmp 2 (tptr tStr)) tStr
abbrev fS : expr := .Efield stD (idOf 2) cp
abbrev fN : expr := .Efield stD (idOf 3) tulong
abbrev fC : expr := .Efield stD (idOf 4) tulong
abbrev needE : expr := .Ebinop .Oadd (.Ebinop .Oadd fN (tmp 3 tulong) tulong) (ci 1 tint) tulong
abbrev neg1 : expr := .Eunop .Oneg (ci 1 tint) tint
abbrev retN : statement := skip1 (.Sreturn (some neg1))

abbrev capS : statement := .Ssequence (skip1 (.Sifthenelse fC (skip1 (.Sset (idOf 166) (.Ecast fC tulong))) (skip1 (.Sset (idOf 166) (.Ecast (ci 256 tint) tulong))))) (.Sset (idOf 82) (tmp 166 tulong))
abbrev dblS : statement := .Sloop (.Ssequence (skip1 (.Sifthenelse (.Ebinop .Olt (tmp 82 tulong) needE tint) .Sskip .Sbreak)) (skip1 (.Sset (idOf 82) (.Ebinop .Omul (tmp 82 tulong) (ci 2 tint) tulong)))) .Sskip
abbrev reS : statement := .Ssequence (skip1 (.Scall (some (idOf 167)) (.Evar (idOf 75) (tfun [vp, tulong] vp)) [fS, tmp 82 tulong])) (.Sset (idOf 83) (tmp 167 vp))
abbrev tookS : statement := .Ssequence (skip1 (.Sifthenelse (.Eunop .Onotbool (tmp 83 cp) tint) retN .Sskip)) (.Ssequence (skip1 (.Sassign fS (tmp 83 cp))) (skip1 (.Sassign fC (tmp 82 tulong))))

kernel_rfl grow_body : sq.body.grow = .Ssequence (skip1 (.Sifthenelse (.Ebinop .Ogt needE fC tint) (.Ssequence capS (.Ssequence dblS (.Ssequence reS tookS))) .Sskip)) (retI 0)
kernel_rfl add_body : sq.body.str_add = .Ssequence (.Ssequence (skip1 (.Scall (some (idOf 166)) (.Evar (idOf 84) (tfun [tptr tStr, tulong] tint)) [tmp 2 (tptr tStr), tmp 3 tulong])) (.Sifthenelse (tmp 166 tint) retN .Sskip))
  (.Ssequence (skip1 (.Sifthenelse (tmp 3 tulong) (skip1 (.Scall none (.Evar (idOf 77) (tfun [vp, vp, tulong] vp)) [.Ebinop .Oadd fS fN cp, tmp 85 cp, tmp 3 tulong])) .Sskip))
  (.Ssequence (skip1 (.Sassign fN (.Ebinop .Oadd fN (tmp 3 tulong) tulong))) (.Ssequence (skip1 (.Sassign (.Ederef (.Ebinop .Oadd fS fN cp) tschar) (ci 0 tint))) (retI 0))))

/-! ## Functions without variables in memory -/

/-- The body is done. -/
def Done (ge : genv) (S : FunSpec) (args : List val) (m₀ : mem) : Post where
  normal t e _ m := ∃ m', Mem.free_list m (blocks_of_env ge e) = some m' ∧ S.post args m₀ t .Vundef m'
  ret t v m' := S.post args m₀ t v m'

theorem plain {fn : function} {S : FunSpec} (hv : fn.fn_vars = []) (hp : (fn.fn_params.map Prod.fst).Nodup) (hd : ∀ x ∈ fn.fn_params.map Prod.fst, ∀ y ∈ fn.fn_temps.map Prod.fst, x ≠ y)
    (h : ∀ args m, S.pre args m → ∃ le, bind_parameter_temps fn.fn_params args (create_undef_temps fn.fn_temps) = some le ∧ Wp xi ge fn fn.fn_body (Done ge S args m) empty_env le m) :
    Satisfies xi ge (.Internal fn) S := by
  refine satisfies_internal (Entry := fun args m₀ e le m => e = empty_env ∧ m = m₀ ∧ bind_parameter_temps fn.fn_params args (create_undef_temps fn.fn_temps) = some le) ?_ ?_
  · intro args m hS
    obtain ⟨le, hb, -⟩ := h args m hS
    exact ⟨empty_env, le, m, ⟨by rw [hv]; exact .nil _, norepet_of_nodup hp, fun x y hx hy => hd x hx y hy, by rw [hv]; exact .nil _ _, hb⟩, rfl, rfl, hb⟩
  · intro args m₀ hS
    rw [triple_iff_wp]
    rintro e le m ⟨rfl, rfl, hb⟩
    obtain ⟨le', hb', hw⟩ := h args m hS
    rw [hb] at hb'; cases hb'; exact hw

theorem nov (k : ident) : PTree.get k (empty_env : env) = none := PTree.gempty _ _

theorem wp_ret1 {r : expr} {i : Lib.Integers.int} (hf : f.fn_return = tint) (hr : Exec.evalExpr ge empty_env le m r = some (.Vint i)) (ht : typeof r = tint) (h : Q.ret E0 (.Vint i) m) :
    Wp xi ge f (skip1 (.Sreturn (some r))) Q empty_env le m := Homeros.Reader.wp_ret hf hr ht ⟨m, rfl, h⟩

theorem ev_neg : Exec.evalExpr ge e le m neg1 = some (.Vint (ir (-1))) := by simp only [Exec.evalExpr]; rfl

theorem ev_ci {n : Int} : Exec.evalExpr ge e le m (ci n tint) = some (.Vint (ir n)) := by simp only [Exec.evalExpr]

/-! ## `grow` -/

theorem notP {q : block} {c : Nat} (h : Room m q 0 c) (hc : 0 < c) : sem_unary_operation .Onotbool (.Vptr q (ofs 0)) cp m = some (Val.of_bool false) := by
  show (Option.map _ (if Mem.weak_valid_pointer m q (Ptrofs.unsigned (ofs 0)) = true then _ else _)) = _
  rw [Homeros.Reader.Sv.weak_room h hc]; rfl

theorem Dat.cast {d : Dat} : sem_cast d.ptr cp vp m = some d.ptr := by cases d with | none => rfl | some x => rfl

theorem eval_st (g : PTree.get (idOf 2) le = some (.Vptr b (ofs 0))) : Exec.evalExpr ge e le m stD = some (.Vptr b (ofs 0)) := by simp only [Exec.evalExpr, g]; rfl
section
variable {b : block} {d : Dat} {s : List UInt8} (L : Lay ge) (g : PTree.get (idOf 2) le = some (.Vptr b (ofs 0))) (h : StrAt A tb m b d s)
include L g h
theorem eval_fS : Exec.evalExpr ge e le m fS = some d.ptr := (eval_fld L.s rfl (eval_st g) rfl (by omega)).trans (by rw [Nat.zero_add]; exact h.p)
theorem eval_fN : Exec.evalExpr ge e le m fN = some (.Vlong (lr s.length)) := (eval_fld L.n rfl (eval_st g) rfl (by omega)).trans h.n
theorem eval_fC : Exec.evalExpr ge e le m fC = some (.Vlong (lr d.cap)) := (eval_fld L.cap rfl (eval_st g) rfl (by omega)).trans h.cap
theorem eval_need {n : Nat} (gn : PTree.get (idOf 3) le = some (.Vlong (lr n))) : Exec.evalExpr ge e le m needE = some (.Vlong (lr (s.length + n + 1 : Nat))) :=
  eval_bin (eval_bin (eval_fN L g h) (eval_tmp gn) ((Exec.add_ll ..).trans (by rw [lr_add]; rfl))) (by simp only [Exec.evalExpr]) add1
end

theorem StrAt.caps {b d s} (h : StrAt A tb m b d s) : d.cap < 2 ^ 63 ∧ (d.cap = 0 ↔ d = Option.none) ∧ (d.cap = 0 ∨ s.length < d.cap) := by
  cases d with
  | none => exact ⟨by show 0 < _; omega, ⟨fun _ => rfl, fun _ => rfl⟩, .inl rfl⟩
  | some x =>
    obtain ⟨q, c⟩ := x
    have k := (h.some q c rfl).1
    have := A.size k.is
    exact ⟨this.2, ⟨fun e => by have e : c = 0 := e; omega, fun e => by cases e⟩, .inr k.fits⟩

/-- Room for `n` more bytes and the NUL. -/
def growSpec (A : Out xi) (tb b : block) (d : Dat) (s : List UInt8) (n : Nat) : FunSpec where
  pre args m := args = [.Vptr b (ofs 0), .Vlong (lr n)] ∧ StrAt A tb m b d s ∧ A.conn m tb ∧ s.length + n + 1 ≤ 2 ^ 63
  post _ m t v m' := A.acts t = [] ∧ ∃ d', StrAt A tb m' b d' s ∧ Moved m d d' ∧ Step A tb d.gone (Span b 0 24) m m' ∧ ((v = .Vint (ir 0) ∧ s.length + n + 1 ≤ d'.cap) ∨ v = .Vint (ir (-1)))

theorem wp_dbl {b : block} {d : Dat} {s : List UInt8} {n c : Nat} {l : List (ident × val)} (L : Lay ge) (h : StrAt A tb m b d s) (hn : s.length + n + 1 ≤ 2 ^ 63) (hc : 0 < c) (hc' : c < 2 ^ 64)
    (g : Tmp le ((idOf 82, .Vlong (lr c)) :: (idOf 2, .Vptr b (ofs 0)) :: (idOf 3, .Vlong (lr n)) :: l)) (hl : (l.map Prod.fst).contains (idOf 82) = false)
    (hq : ∀ c' le', c ≤ c' → c' < 2 ^ 64 → s.length + n + 1 ≤ c' → Tmp le' ((idOf 82, .Vlong (lr c')) :: (idOf 2, .Vptr b (ofs 0)) :: (idOf 3, .Vlong (lr n)) :: l) → Q.normal E0 empty_env le' m) :
    Wp xi ge f dblS Q empty_env le m := by
  let I : Nat → trace → Assn := fun k t e' le' m' => t = E0 ∧ e' = empty_env ∧ m' = m ∧ ∃ c', k = s.length + n + 1 - c' ∧ c ≤ c' ∧ c' < 2 ^ 64 ∧
    Tmp le' ((idOf 82, .Vlong (lr c')) :: (idOf 2, .Vptr b (ofs 0)) :: (idOf 3, .Vlong (lr n)) :: l)
  refine wp_loop (I := I) (J := fun n t e' le' m' => ∃ n' < n, I n' t e' le' m') ?_ ?_ (n := s.length + n + 1 - c) ⟨rfl, rfl, rfl, c, rfl, Nat.le_refl _, hc', g⟩
  case refine_2 =>
    rintro n t e' le' m' ⟨n', hn, h⟩
    exact wp_skip ⟨n', hn, by rw [append_E0]; exact h⟩
  rintro k t e' le1 m1 ⟨rfl, rfl, rfl, c', rfl, h1, h2, g1⟩
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool (decide (c' < s.length + n + 1))) (b := decide (c' < s.length + n + 1))
    (eval_bin (eval_tmp g1.head) (eval_need L g1.tail.head h g1.tail.tail.head) ((Exec.lt_ll ..).trans (by rw [lr_ltu (by omega) (by omega)]))) (by simp [typeof]) ?_
  by_cases hlt : c' < s.length + n + 1
  · rw [decide_eq_true hlt]
    apply wp_skip
    apply wp_seq; apply wp_skip
    refine wp_set (eval_bin (w := .Vint (ir 2)) (eval_tmp g1.head) (by simp only [Exec.evalExpr]) (dbl (by omega))) ?_
    exact ⟨s.length + n + 1 - c' * 2, by omega, rfl, rfl, rfl, c' * 2, rfl, by omega, by omega, g1.tail.put _ _ (by
      show (idOf 2 :: idOf 3 :: l.map Prod.fst).contains (idOf 82) = false
      simp only [List.contains_cons, hl]; rfl)⟩
  · rw [decide_eq_false hlt]
    exact wp_break (hq c' le1 h1 h2 (by omega) g1)

theorem grow_ok (L : Lay ge) (K : Asks A ge) (tb b : block) (d : Dat) (s : List UInt8) (n : Nat) : Satisfies xi ge (.Internal sq.fn.grow) (growSpec A tb b d s n) := by
  refine plain rfl (by decide) (by decide) ?_
  rintro args m ⟨rfl, h, hc, hn⟩
  refine ⟨_, rfl, ?_⟩
  let P : List (ident × val) := [(idOf 2, .Vptr b (ofs 0)), (idOf 3, .Vlong (lr n))]
  have g : Tmp (PTree.set (idOf 3) (.Vlong (lr n)) (PTree.set (idOf 2) (.Vptr b (ofs 0)) (create_undef_temps sq.fn.grow.fn_temps))) P := by
    intro x hx; simp only [P, List.mem_cons, List.not_mem_nil, or_false] at hx
    rcases hx with rfl | rfl <;> simp (config := {decide := true}) only [temps_gso, temps_gss]
  change Wp xi ge _ _ _ _ (PTree.set (idOf 3) _ (PTree.set (idOf 2) _ _)) _
  revert g; generalize PTree.set (idOf 3) _ (PTree.set (idOf 2) _ _) = le1; intro g
  obtain ⟨c1, c2, c3⟩ := h.caps
  rw [sq.fn.grow.fn_body_eq, grow_body]
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool (decide (d.cap < s.length + n + 1))) (b := decide (d.cap < s.length + n + 1))
    (eval_bin (eval_need L g.head h g.tail.head) (eval_fC L g.head h) ((Exec.gt_ll ..).trans (by rw [lr_ltu (by omega) (by omega)]))) (by simp [typeof]) ?_
  by_cases hlt : d.cap < s.length + n + 1
  case neg =>
    rw [decide_eq_false hlt]; apply wp_skip
    exact wp_ret1 rfl ev_ci rfl ⟨by simp only [A.app, A.nil]; rfl, d, h, .refl d, .refl hc, .inl ⟨rfl, by omega⟩⟩
  rw [decide_eq_true hlt]
  -- c, where the doubling starts
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
  obtain ⟨c, hc0, hcc, hcd, hset⟩ : ∃ c, 0 < c ∧ c < 2 ^ 63 ∧ d.cap ≤ c ∧ ∀ {Q : Post}, (∀ le2, le2 = PTree.set (idOf 166) (.Vlong (lr c)) le1 → Q.normal E0 empty_env le2 m) →
      Wp xi ge sq.fn.grow (.Sifthenelse fC (skip1 (.Sset (idOf 166) (.Ecast fC tulong))) (skip1 (.Sset (idOf 166) (.Ecast (ci 256 tint) tulong)))) Q empty_env le1 m := by
    have hb : bool_val (.Vlong (lr d.cap)) (typeof fC) m = some (!decide (d.cap = (0 : Nat))) := (Exec.bool_ulong ..).trans (by rw [← lr_eq (by omega) (by omega)]; rfl)
    by_cases h0 : d.cap = 0
    · refine ⟨256, by omega, by omega, by omega, fun hq => wp_if (eval_fC L g.head h) hb ?_⟩
      rw [decide_eq_true h0]; apply wp_seq; apply wp_skip
      exact wp_set (eval_cast (v := .Vint (ir 256)) (by simp only [Exec.evalExpr]) rfl) (hq _ rfl)
    · refine ⟨d.cap, by omega, c1, Nat.le_refl _, fun hq => wp_if (eval_fC L g.head h) hb ?_⟩
      rw [decide_eq_false h0]; apply wp_seq; apply wp_skip
      exact wp_set (eval_cast (eval_fC L g.head h) rfl) (hq _ rfl)
  refine hset ?_
  rintro le2 rfl
  refine wp_set (eval_tmp (temps_gss _ _ _)) ?_
  have g2 := (g.set (idOf 166) (.Vlong (lr c)) rfl).put (idOf 82) (.Vlong (lr c)) rfl
  apply wp_seq
  refine wp_dbl (l := []) L h hn hc0 (by omega) g2 rfl fun c' le3 h1 h2 h3 g3 => ?_
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_calls' (K.realloc tb d s c') (nov _) (argsC (eval_fS L g3.tail.head h) Dat.cast (args1 (eval_tmp g3.head) rfl)) ⟨rfl, hc, fun q c e => (h.some q c e).1, h.none, by omega, by omega, by omega⟩ ?_
  rintro t1 v m1 ⟨a1, h4⟩
  refine wp_set (eval_tmp (temps_gss _ _ _)) ?_
  have g4 := (g3.set (idOf 167) v rfl).put (idOf 83) v rfl
  change Wp xi ge _ _ _ _ (PTree.set (idOf 83) v (PTree.set (idOf 167) v le3)) _
  revert g4; generalize PTree.set (idOf 83) v (PTree.set (idOf 167) v le3) = le4; intro g4
  have nb : ¬ d.gone b := fun ⟨c, e⟩ => (h.some b c e).2 rfl
  apply wp_seq; apply wp_seq; apply wp_skip
  rcases h4 with ⟨rfl, s1, k⟩ | ⟨s1, q, rfl, mv, is, hd, mq⟩
  · refine wp_if (v := Val.of_bool true) (b := true) (eval_un (eval_tmp g4.head) rfl) rfl ?_
    refine wp_ret1 rfl ev_neg rfl ⟨by simp only [A.app, A.nil, a1]; rfl, d, h.step s1 id (fun _ _ => id) (fun _ _ => id) (fun _ _ _ => id), .refl d, s1.mono (fun _ _ => False.elim) (fun _ _ _ => False.elim), .inr rfl⟩
  have vb := s1.valid h.mine.valid
  have hqb : q ≠ b := fun e => (mv q c' rfl).elim (fun g => nb (e ▸ g)) fun n => n (e ▸ h.mine.valid)
  have r1 := h.mine.room s1 h.room nb
  have b1 := h.mine.step s1
  refine wp_if (v := Val.of_bool false) (b := false) (eval_un (eval_tmp g4.head) (notP (A.room is) (by omega))) rfl ?_
  apply wp_skip
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_sfld (n := 8) L.s rfl (eval_st g4.tail.tail.head) rfl rfl rfl (fun i hi => r1 i ⟨by have := hi.1; omega, by have := hi.2; omega⟩) (by omega) (eval_tmp g4.head) rfl rfl fun m2 w2 l2 => ?_
  apply wp_seq; apply wp_skip
  refine wp_sfld (n := 8) L.cap rfl (eval_st g4.tail.tail.head) rfl rfl rfl (fun i hi => (r1.keep w2) i ⟨by have := hi.1; omega, by have := hi.2; omega⟩) (by omega) (eval_tmp g4.tail.head) rfl rfl fun m3 w3 l3 => ?_
  have s2 := Step.wrote s1.conn w2 b1.ne b1.own
  have b2 := b1.step s2
  have s3 := Step.wrote s2.conn w3 b2.ne b2.own
  have fq : ∀ {o n}, ∀ i, ¬ Span b o n q i := fun i h => hqb h.1
  have ld : ∀ {o : Nat} {v}, 8 ≤ o → o + 8 ≤ 16 → Mem.load .Mint64 m b (zOfInt o) = some v → Mem.load .Mint64 m3 b (zOfInt o) = some v := fun h1 h2 hl =>
    w3.load (w2.load (h.mine.load s1 hl (n := 8) rfl nb fun _ _ => id) (n := 8) rfl fun i hi h => by have := hi.1; have := h.2.2; omega) (n := 8) rfl fun i hi h => by have := hi.2; have := h.2.1; omega
  have st : Step A tb d.gone (Span b 0 24) m m3 := ((s1.mono (W' := Span b 0 24) (fun _ _ => id) (fun _ _ _ => False.elim)).trans s2 (fun _ _ => False.elim) fun _ i _ h => ⟨h.1, by have := h.2.1; omega, by have := h.2.2; omega⟩).trans s3
    (fun _ _ => False.elim) fun _ i _ h => ⟨h.1, by have := h.2.1; omega, by have := h.2.2; omega⟩
  have kq : Kept A tb m1 q c' s := ⟨is, hd, by omega, mq⟩
  refine wp_ret1 rfl ev_ci rfl ⟨by simp only [A.app, A.nil, a1]; rfl, some (q, c'), ?_, mv, st, .inl ⟨rfl, h3⟩⟩
  exact {
    p := w3.load (c := .Mint64) (o := 0) l2 (n := 8) rfl fun i hi h => by have := hi.2; have := h.2.1; omega
    n := ld (by omega) (by omega) h.n
    cap := l3
    room := (r1.keep w2).keep w3
    mine := b2.step s3
    none := fun e => by cases e
    some := fun q' c'' e => by cases e; exact ⟨(kq.step s2 id fun i => fq i).step s3 id fun i => fq i, hqb⟩ }

#print axioms grow_ok
/-! ## `str_add` -/

theorem add2 {a b : Nat} : sem_binary_operation ge.genv_cenv .Oadd (.Vlong (lr a)) tulong (.Vlong (lr b)) tulong m = some (.Vlong (lr (a + b : Nat))) := (Exec.add_ll ..).trans (by rw [lr_add]; rfl)

/-- A char stored. -/
theorem wp_ch {x a : expr} {b : block} {o : Nat} {w : val} {c : UInt8} (hp : Exec.evalExpr ge e le m x = some (.Vptr b (ofs o))) (ho : o < 2 ^ 64) (hr : Room m b o 1)
    (ha : Exec.evalExpr ge e le m a = some w) (hw : sem_cast w (typeof a) tschar m = some (.Vint (ir (sval c))))
    (hq : ∀ m', Wrote b o 1 m m' → Held m' b o [c] → Q.normal E0 e le m') : Wp xi ge f (.Sassign (.Ederef x tschar) a) Q e le m := by
  obtain ⟨m', hs, hW, hh⟩ := store8 c hr
  refine wp_assign (loc := b) (ofs := ofs o) (bf := .Full) ?_ ha hw ?_ (hq m' hW hh)
  · simp only [Exec.evalLvalue, hp]
  · show Mem.store _ _ _ (Ptrofs.unsigned _) _ = _
    rw [unsigned_ofs ho]; exact hs

/-- `str_add(s, p, n)`: the bytes `x` come behind those that are there; or -1, and they do not. -/
def addSpec (A : Out xi) (tb b : block) (d : Dat) (s : List UInt8) (pb : block) (po : Nat) (x : List UInt8) : FunSpec where
  pre args m := args = [.Vptr b (ofs 0), .Vptr pb (ofs po), .Vlong (lr x.length)] ∧ StrAt A tb m b d s ∧ A.conn m tb ∧ s.length + x.length + 1 ≤ 2 ^ 63 ∧ Held m pb po x ∧ po + x.length < 2 ^ 64 ∧
    (x ≠ [] → Mine A tb m pb ∧ pb ≠ b ∧ ¬ d.gone pb)
  post _ m t v m' := A.acts t = [] ∧ ∃ d', Moved m d d' ∧ Step A tb d.gone (Span b 0 24) m m' ∧ ((v = .Vint (ir 0) ∧ StrAt A tb m' b d' (s ++ x)) ∨ (v = .Vint (ir (-1)) ∧ StrAt A tb m' b d' s))

/-- Its statement about all calls. -/
def Adds (A : Out xi) (ge : genv) : Prop := ∀ tb b d s pb po x, Calls xi ge (idOf 86) [tptr tStr, cp, tulong] tint (addSpec A tb b d s pb po x)

theorem add_ok (L : Lay ge) (K : Asks A ge) (G : ∀ tb b d s n, Calls xi ge (idOf 84) [tptr tStr, tulong] tint (growSpec A tb b d s n)) (tb b : block) (d : Dat) (s : List UInt8) (pb : block) (po : Nat) (x : List UInt8) :
    Satisfies xi ge (.Internal sq.fn.str_add) (addSpec A tb b d s pb po x) := by
  refine plain rfl (by decide) (by decide) ?_
  rintro args m ⟨rfl, h, hc, hn, hx, hpo, hpb⟩
  refine ⟨_, rfl, ?_⟩
  let P : List (ident × val) := [(idOf 2, .Vptr b (ofs 0)), (idOf 3, .Vlong (lr x.length)), (idOf 85, .Vptr pb (ofs po))]
  have g : Tmp (PTree.set (idOf 3) (.Vlong (lr x.length)) (PTree.set (idOf 85) (.Vptr pb (ofs po)) (PTree.set (idOf 2) (.Vptr b (ofs 0)) (create_undef_temps sq.fn.str_add.fn_temps)))) P := by
    intro x hx; simp only [P, List.mem_cons, List.not_mem_nil, or_false] at hx
    rcases hx with rfl | rfl | rfl <;> simp (config := {decide := true}) only [temps_gso, temps_gss]
  change Wp xi ge _ _ _ _ (PTree.set (idOf 3) _ (PTree.set (idOf 85) _ (PTree.set (idOf 2) _ _))) _
  revert g; generalize PTree.set (idOf 3) _ (PTree.set (idOf 85) _ (PTree.set (idOf 2) _ _)) = le1; intro g
  rw [sq.fn.str_add.fn_body_eq, add_body]
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_calls' (G tb b d s x.length) (nov _) (argsC (eval_tmp g.head) rfl (args1 (eval_tmp g.tail.head) rfl)) ⟨rfl, h, hc, hn⟩ ?_
  rintro t1 v m1 ⟨a1, d', h1, mv, s1, hv⟩
  have g1 := g.put (idOf 166) v rfl
  change Wp xi ge _ _ _ _ (PTree.set (idOf 166) v le1) _
  revert g1; generalize PTree.set (idOf 166) v le1 = le2; intro g1
  rcases hv with ⟨rfl, hcap⟩ | rfl
  case inr =>
    refine wp_if (v := .Vint (ir (-1))) (b := true) (eval_tmp g1.head) rfl ?_
    exact wp_ret1 rfl ev_neg rfl ⟨by simp only [A.app, A.nil, a1]; rfl, d', mv, s1, .inr ⟨rfl, h1⟩⟩
  refine wp_if (v := .Vint (ir 0)) (b := false) (eval_tmp g1.head) rfl ?_
  apply wp_skip
  obtain ⟨q, c, rfl⟩ : ∃ q c, d' = some (q, c) := by
    cases d' with
    | none => have : s.length + x.length + 1 ≤ 0 := hcap; omega
    | some y => exact ⟨y.1, y.2, rfl⟩
  have hcap : s.length + x.length + 1 ≤ c := hcap
  obtain ⟨k1, hqb⟩ := h1.some q c rfl
  have hc63 := (A.size k1.is).2
  have rq := A.room k1.is
  have gb := g1.tail.head
  have gn := g1.tail.tail.head
  have gp := g1.tail.tail.tail.head
  have eE : ∀ {m s'}, StrAt A tb m b (some (q, c)) s' → Exec.evalExpr ge empty_env le2 m (.Ebinop .Oadd fS fN cp) = some (.Vptr q (ofs (0 + s'.length))) := fun h =>
    eval_bin (eval_fS L gb h) (eval_fN L gb h) addc
  have vq : Mem.valid_block m q → d.gone q := fun hv => (mv q c rfl).elim id fun n => (n hv).elim
  -- the bytes
  have copy : ∀ {Q : Post}, (∀ m2, Wrote q s.length x.length m1 m2 → Held m2 q s.length x → Q.normal E0 empty_env le2 m2) →
      Wp xi ge sq.fn.str_add (.Sifthenelse (tmp 3 tulong) (skip1 (.Scall none (.Evar (idOf 77) (tfun [vp, vp, tulong] vp)) [.Ebinop .Oadd fS fN cp, tmp 85 cp, tmp 3 tulong])) .Sskip) Q empty_env le2 m1 := by
    intro Q hq
    refine wp_if (b := !decide (x.length = (0 : Nat))) (eval_tmp gn) ((Exec.bool_ulong ..).trans (by rw [← lr_eq (by omega) (by omega)]; rfl)) ?_
    by_cases h0 : x = []
    · subst h0
      exact wp_skip (hq m1 (Only.refl _ _) (Held.nil _ _ _))
    have hl : x.length ≠ 0 := fun q => h0 (List.eq_nil_of_length_eq_zero q)
    obtain ⟨mp, hpb1, hpb2⟩ := hpb h0
    rw [decide_eq_false hl]
    have hqp : q ≠ pb := fun e => hpb2 (vq (e ▸ mp.valid) |> fun g => e ▸ g)
    refine wp_calls (K.memcpy q s.length pb po x) (nov _) (argsC (eE h1) (by rw [Nat.zero_add]; rfl) (argsC (eval_tmp gp) rfl (args1 (eval_tmp gn) rfl)))
      ⟨rfl, mp.held s1 hx hpb2 fun i _ h => hpb1 h.1, fun i hi => rq i ⟨by have := hi.1; omega, by have := hi.2; omega⟩, hqp, by omega, hpo⟩ ?_
    rintro t v m2 ⟨rfl, -, h2, w2⟩
    exact hq m2 w2 h2
  apply wp_seq; apply wp_seq; apply wp_skip
  refine copy fun m2 w2 hd2 => ?_
  have s2 := Step.wrote s1.conn w2 k1.mine.ne k1.mine.own
  have b2 := h1.mine.step s2
  have q2 := k1.mine.step s2
  have h2 : StrAt A tb m2 b (some (q, c)) s :=
    { p := h1.mine.load s2 h1.p (n := 8) rfl id fun _ _ h => hqb h.1.symm
      n := h1.mine.load s2 h1.n (n := 8) rfl id fun _ _ h => hqb h.1.symm
      cap := h1.mine.load s2 h1.cap (n := 8) rfl id fun _ _ h => hqb h.1.symm
      room := h1.mine.room s2 h1.room id
      mine := b2
      none := nofun
      some := fun q' c' e => by
        cases e
        exact ⟨⟨A.keep k1.is s2.thru (fun h => h.elim k1.mine.own id) fun i hi => ⟨by have := hi.2.1; omega, by have := hi.2.2; omega⟩,
          k1.mine.held s2 k1.held id fun i hi h => by have := hi.2; have := h.2.1; omega, k1.fits, q2⟩, hqb⟩ }
  -- its length
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_sfld (n := 8) (v := .Vlong (lr (s ++ x).length)) L.n rfl (eval_st gb) rfl rfl rfl (fun i hi => h2.room i ⟨by have := hi.1; omega, by have := hi.2; omega⟩) (by omega)
    (eval_bin (eval_fN L gb h2) (eval_tmp gn) add2) (by rw [← List.length_append]; rfl) rfl fun m3 w3 l3 => ?_
  have s3 := Step.wrote s2.conn w3 b2.ne b2.own
  have b3 := b2.step s3
  have q3 := q2.step s3
  have l0 : ld8 m3 b (.Vptr q (ofs 0)) := w3.load h2.p (n := 8) rfl fun i hi h => by have := hi.2; have := h.2.1; omega
  have r3 : Room m3 q 0 c := (rq.keep w2).keep w3
  have hl : (s ++ x).length = s.length + x.length := List.length_append
  -- the NUL
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_ch (c := 0) (o := 0 + (s ++ x).length) (eval_bin (v := .Vptr q (ofs 0)) (w := .Vlong (lr (s ++ x).length)) ?_ ?_ addc) (by omega) (fun i hi => r3 i ⟨by have := hi.1; omega, by have := hi.2; omega⟩)
    ev_ci rfl fun m4 w4 h4 => ?_
  · exact (eval_fld L.s rfl (eval_st gb) rfl (by omega)).trans (by rw [Nat.zero_add]; exact l0)
  · exact (eval_fld L.n rfl (eval_st gb) rfl (by omega)).trans l3
  have s4 := Step.wrote s3.conn w4 q3.ne q3.own
  refine wp_ret1 rfl ev_ci rfl ⟨by simp only [A.app, A.nil, a1]; rfl, some (q, c), mv, ?_, .inl ⟨rfl, ?_⟩⟩
  · refine ((s1.trans' s2 (fun _ _ => False.elim) fun b' i hv h => .inr (h.1 ▸ vq (h.1 ▸ hv))).trans' s3 (fun _ _ => False.elim) fun _ i _ h => .inl ⟨h.1, by have := h.2.1; omega, by have := h.2.2; omega⟩).trans' s4
      (fun _ _ => False.elim) fun b' i hv h => .inr (h.1 ▸ vq (h.1 ▸ hv))
  · have t : ∀ {o n}, ∀ i, ¬ Span q o n b i := fun i h => hqb h.1.symm
    have t' : ∀ {o n}, ∀ i, ¬ Span b o n q i := fun i h => hqb h.1
    refine { p := b3.load s4 l0 (n := 8) rfl id fun i _ => t i, n := b3.load s4 l3 (n := 8) rfl id fun i _ => t i, cap := b3.load s4 (w3.load h2.cap (n := 8) rfl fun i hi h => by have := hi.1; have := h.2.2; omega) (n := 8) rfl id fun i _ => t i,
             room := b3.room s4 (b2.room s3 h2.room id) id, mine := b3.step s4, none := nofun, some := fun q' c' e => ?_ }
    cases e
    have i3 := ((h2.some q c rfl).1.step s3 id t').is
    refine ⟨⟨A.keep i3 s4.thru (fun h => h.elim q3.own id) fun i hi => ⟨by have := hi.2.1; omega, by have := hi.2.2; omega⟩, ?_, by omega, q3.step s4⟩, hqb⟩
    refine q3.held s4 (q2.held s3 (Held.append ?_ ?_) id fun i _ => t' i) id fun i hi h => by have := hi.2; have := h.2.1; omega
    · exact ((h2.some q c rfl).1).held
    · rw [Nat.zero_add]; exact hd2

#print axioms add_ok

/-! ## Functions with variables in memory -/

theorem framed {fn : function} {S : FunSpec} (hv : (fn.fn_vars.map Prod.fst).Nodup) (hp : (fn.fn_params.map Prod.fst).Nodup) (hd : ∀ x ∈ fn.fn_params.map Prod.fst, ∀ y ∈ fn.fn_temps.map Prod.fst, x ≠ y)
    (h : ∀ args m, S.pre args m → ∃ le, bind_parameter_temps fn.fn_params args (create_undef_temps fn.fn_temps) = some le ∧
      ∀ e m1 V, Lcl ge m fn.fn_vars e m1 V → Wp xi ge fn fn.fn_body (Done ge S args m) e le m1) :
    Satisfies xi ge (.Internal fn) S := by
  refine satisfies_internal (Entry := fun args m₀ e le m => Entered ge m₀ fn.fn_vars empty_env e m ∧ bind_parameter_temps fn.fn_params args (create_undef_temps fn.fn_temps) = some le) ?_ ?_
  · intro args m hS
    obtain ⟨le, hb, -⟩ := h args m hS
    obtain ⟨e, m1, ha, hE⟩ := enter ge fn.fn_vars m empty_env hv
    exact ⟨e, le, m1, ⟨norepet_of_nodup hv, norepet_of_nodup hp, fun x y hx hy => hd x hx y hy, ha, hb⟩, hE, hb⟩
  · intro args m₀ hS
    rw [triple_iff_wp]
    rintro e le m ⟨hE, hb⟩
    obtain ⟨le', hb', hw⟩ := h args m₀ hS
    rw [hb] at hb'; cases hb'
    obtain ⟨V, L⟩ := lcl hE hv
    exact hw e m V L

/-- One of the function's variables. -/
def Var (vars : List (ident × type)) (V : ident → block) (b : block) : Prop := ∃ x ∈ vars, V x.1 = b

section
variable {vars : List (ident × type)} {V : ident → block} {m₀ m₁ : mem} {F : block → Prop} {W : block → Z → Prop}

theorem _root_.Homeros.Reader.Lcl.enter (L : Lcl ge m₀ vars e m₁ V) (hc : A.conn m₀ tb) (hs : ∀ x ∈ vars, 0 < intOfZ (sizeof ge.genv_cenv x.2)) :
    Step A tb (fun _ => False) (fun _ _ => False) m₀ m₁ ∧ ∀ x ∈ vars, Mine A tb m₁ (V x.1) := by
  have t : Thru (fun _ => False) (fun _ _ => False) m₀ m₁ := Homeros.Reader.Only.thru (L.ent.only.mono fun _ _ h => h)
  have s : Step A tb (fun _ => False) (fun _ _ => False) m₀ m₁ := Step.here hc t id (fun _ _ => ⟨id, fun _ => id⟩) fun _ => False.elim
  refine ⟨s, fun x hx => ⟨?_, fun q => ?_, fun q => L.new x hx (q ▸ (A.tds hc).2)⟩⟩
  · exact Mem.perm_valid_block _ _ (zOfInt 0) _ _ (L.own x hx (zOfInt 0) ⟨Int.le_refl _, by show intOfZ _ < intOfZ _; rw [intOfZ_zOfInt]; exact hs x hx⟩)
  · exact L.new x hx (A.valid hc ((A.still hc t id (fun _ _ => ⟨id, fun _ => id⟩) fun _ => False.elim).2 _ q))

/-- Returning frees them, and nothing else. -/
theorem _root_.Homeros.Reader.Lcl.exit (L : Lcl ge m₀ vars e m₁ V) (hm : ∀ x ∈ vars, Mine A tb m₁ (V x.1)) (s : Step A tb F W m₁ m) (hF : ∀ x ∈ vars, ¬ F (V x.1)) :
    ∃ m3, Mem.free_list m (blocks_of_env ge e) = some m3 ∧ Step A tb (Var vars V) (fun _ _ => False) m m3 := by
  have hx : ∀ {i b t}, PTree.get i e = some (b, t) → ∃ x ∈ vars, x.1 = i ∧ V x.1 = b ∧ x.2 = t := fun {i b t} hi => by
    by_cases hx : i ∈ vars.map Prod.fst
    · obtain ⟨x, hx', rfl⟩ := List.mem_map.1 hx
      rw [L.get x hx'] at hi; cases hi; exact ⟨x, hx', rfl, rfl, rfl⟩
    · rw [L.none i hx] at hi; cases hi
  obtain ⟨m3, h1, h2, h3⟩ := Homeros.leave' L.ent m fun i b t hi => by
    obtain ⟨x, hx, -, rfl, rfl⟩ := hx hi
    exact fun o ho => s.thru.perm _ _ _ _ (hm x hx).valid (fun q => q.elim (hm x hx).own (hF x hx)) (L.own x hx o ho)
  refine ⟨m3, h1, Step.here s.conn ⟨Mem.unchanged_on_implies _ _ _ _ h2 fun b _ hp _ i t hi => hp.2.1 ?_, fun b i k p _ hn => h3 b i k p fun i t hi => hn ?_⟩ ?_ ?_ fun _ => False.elim⟩
  · obtain ⟨x, hx, -, e, -⟩ := hx hi; exact ⟨x, hx, e⟩
  · obtain ⟨x, hx, -, e, -⟩ := hx hi; exact ⟨x, hx, e⟩
  · rintro ⟨x, hx, e⟩; exact ((hm x hx).step s).ne e
  · exact fun b q => ⟨fun ⟨x, hx, e⟩ => ((hm x hx).step s).own (e ▸ q), fun _ => id⟩
end

/-! ## `str_free` -/

def sfreeSpec (A : Out xi) (tb b : block) (d : Dat) (s : List UInt8) : FunSpec where
  pre args m := args = [.Vptr b (ofs 0)] ∧ StrAt A tb m b d s ∧ A.conn m tb
  post _ m t _ m' := A.acts t = [] ∧ Step A tb d.gone (Span b 0 24) m m'

abbrev zV : expr := .Evar (idOf 99) tStr
kernel_rfl sfree_body : sq.body.str_free = .Ssequence (skip1 (.Scall none (.Evar (idOf 76) (tfun [vp] .Tvoid)) [fS]))
  (.Ssequence (.Ssequence (.Ssequence (skip1 (.Sassign (.Efield zV (idOf 2) cp) (ci 0 tint))) (.Sassign (.Efield zV (idOf 3) tulong) (ci 0 tint))) (.Sassign (.Efield zV (idOf 4) tulong) (ci 0 tint)))
    (.Sassign stD zV))

theorem assign_str (L : Lay ge) {b b' : block} {bs : List memval} (hb : b' ≠ b) (hl : Mem.loadbytes m b' (zOfInt (0 : Nat)) (zOfInt (24 : Nat)) = some bs)
    (hs : Mem.storebytes m b (zOfInt (0 : Nat)) bs = some m') : Exec.assignLoc ge.genv_cenv tStr m b (ofs 0) (.Vptr b' (ofs 0)) .Full = some m' := by
  have h0 : Ptrofs.unsigned (ofs 0) = zOfInt (0 : Nat) := unsigned_ofs (by omega)
  have hok : Exec.copyOk ge.genv_cenv tStr b (ofs 0) b' (ofs 0) := ⟨by rw [L.align, h0]; decide, by rw [L.align, h0]; decide, .inl hb⟩
  show (if _ then (match Mem.loadbytes _ _ _ _ with | some bytes => _ | none => none) else none) = _
  rw [ite_eq_left hok, h0, L.size, show zOfInt 24 = zOfInt (24 : Nat) from rfl, hl]
  exact hs

theorem sfree_ok (L : Lay ge) (K : Asks A ge) (tb b : block) (d : Dat) (s : List UInt8) : Satisfies xi ge (.Internal sq.fn.str_free) (sfreeSpec A tb b d s) := by
  refine framed (by decide) (by decide) (by decide) ?_
  rintro args m ⟨rfl, h, hc⟩
  refine ⟨_, rfl, fun e m1 V E => ?_⟩
  have iz : (idOf 99, tStr) ∈ sq.fn.str_free.fn_vars := by decide
  have hz : intOfZ (sizeof ge.genv_cenv tStr) = 24 := by rw [L.size, intOfZ_zOfInt]
  obtain ⟨s1, hm⟩ := E.enter hc (by intro x hx; cases List.mem_singleton.1 hx; show 0 < intOfZ (sizeof ge.genv_cenv tStr); omega)
  have g : PTree.get (idOf 2) (PTree.set (idOf 2) (.Vptr b (ofs 0)) (create_undef_temps sq.fn.str_free.fn_temps)) = some (.Vptr b (ofs 0)) := temps_gss _ _ _
  change Wp xi ge _ _ _ e (PTree.set (idOf 2) _ _) _
  revert g; generalize PTree.set (idOf 2) _ _ = le1; intro g
  have h1 := h.step s1 id (fun _ _ => id) (fun _ _ => id) fun _ _ _ => id
  have mz := hm _ iz
  have hzb : V (idOf 99) ≠ b := E.old h.mine.valid iz
  have hzq : ¬ d.gone (V (idOf 99)) := fun ⟨c, e⟩ => E.new _ iz (h.some _ c e).1.mine.valid
  have ev : ∀ {m}, Exec.evalExpr ge e le1 m zV = some (.Vptr (V (idOf 99)) (ofs 0)) := by intro m; simp only [Exec.evalExpr, lval_var (E.get _ iz)]; rfl
  have es : ∀ {m s'}, StrAt A tb m b d s' → Exec.evalExpr ge e le1 m fS = some d.ptr := fun h => (eval_fld L.s rfl (by simp only [Exec.evalExpr, g]; rfl) rfl (by omega)).trans (by rw [Nat.zero_add]; exact h.p)
  rw [sq.fn.str_free.fn_body_eq, sfree_body]
  apply wp_seq
  refine wp_calls (K.free tb d s) (E.none _ (by decide)) (args1 (es h1) Dat.cast) ⟨rfl, s1.conn, fun q c e => (h1.some q c e).1⟩ ?_
  rintro t2 v m2 ⟨a2, s2⟩
  have nb : ¬ d.gone b := fun ⟨c, e⟩ => (h.some b c e).2 rfl
  have rb := h1.mine.room s2 h1.room nb
  have rz := mz.room s2 ((E.own _ iz).room (n := 24) hz) hzq
  have mz2 := mz.step s2
  have cut : ∀ {m o n}, 24 ≥ o + n → Room m (V (idOf 99)) 0 24 → Room m (V (idOf 99)) o n := fun h r i hi => r i ⟨by have := hi.1; omega, by have := hi.2; omega⟩
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_sfld (n := 8) (v := nullP) L.s rfl ev rfl rfl rfl (cut (by omega) rz) (by omega) ev_ci rfl rfl fun m3 w3 _ => ?_
  refine wp_sfld (n := 8) (v := nullP) L.n rfl ev rfl rfl rfl (cut (by omega) (rz.keep w3)) (by omega) ev_ci rfl rfl fun m4 w4 _ => ?_
  refine wp_sfld (n := 8) (v := nullP) L.cap rfl ev rfl rfl rfl (cut (by omega) ((rz.keep w3).keep w4)) (by omega) ev_ci rfl rfl fun m5 w5 _ => ?_
  have w : Wrote (V (idOf 99)) 0 24 m2 m5 := ((w3.mono fun _ _ h => ⟨h.1, by have := h.2.1; omega, by have := h.2.2; omega⟩).trans (w4.mono fun _ _ h => ⟨h.1, by have := h.2.1; omega, by have := h.2.2; omega⟩)).trans
    (w5.mono fun _ _ h => ⟨h.1, by have := h.2.1; omega, by have := h.2.2; omega⟩)
  have s3 := Step.wrote s2.conn w mz2.ne mz2.own
  have b3 := (h1.mine.step s2).step s3
  obtain ⟨bs, m6, hb, hst, -, w6⟩ := copy_ok (rz.keep w) (rb.keep w)
  have s4 := Step.wrote s3.conn w6 b3.ne b3.own
  refine wp_assign (loc := b) (ofs := ofs 0) (bf := .Full) (v2 := .Vptr (V (idOf 99)) (ofs 0)) (v := .Vptr (V (idOf 99)) (ofs 0)) (m' := m6) ?_ ev rfl ?_ ?_
  · have : ∀ {m}, Exec.evalExpr ge e le1 m (tmp 2 (tptr tStr)) = some (.Vptr b (ofs 0)) := eval_tmp g
    exact (by simp only [Exec.evalLvalue, this] : Exec.evalLvalue ge e le1 m5 stD = some (b, ofs 0, .Full))
  · exact assign_str L hzb hb hst
  · have st : Step A tb d.gone (fun b' i => Span b 0 24 b' i ∨ b' = V (idOf 99)) m1 m6 :=
      ((s2.mono (fun _ _ => id) fun _ _ _ => False.elim).trans s3 (fun _ _ => False.elim) fun _ _ _ h => .inr h.1).trans s4 (fun _ _ => False.elim) fun _ _ _ h => .inl h
    obtain ⟨m7, hf, s7⟩ := E.exit hm st fun x hx => by cases List.mem_singleton.1 hx; exact hzq
    have out : ∀ b, Mem.valid_block m b → V (idOf 99) ≠ b := fun b hb => E.old hb iz
    refine ⟨m7, hf, by simp only [A.app, A.nil, a2]; rfl, ((s1.mono (F' := d.gone) (W' := Span b 0 24) (fun _ _ => False.elim) fun _ _ _ => False.elim).trans st (fun _ _ => id) fun b' i hv h => h.elim id fun e => (out b' hv e.symm).elim).trans s7
      (fun b' hv ⟨x, hx, e⟩ => by cases List.mem_singleton.1 hx; exact (out b' hv e).elim) fun _ _ _ => False.elim⟩

#print axioms sfree_ok
end Homeros.Reader.Sq
