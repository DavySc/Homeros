import HomerosProof.QSend

/-! # `tds_batch`: a batch -/

namespace Homeros.Reader.Sq

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source
open Homeros.Tds (low packet packets request headers widen)
open Homeros.Reader.Sv (retI wp_retI nullP ld8)

variable {xi : ExternalCalls} {ge : genv} {A : Out xi} {tb : block} {f : function} {Q : Post} {e : env} {le : temp_env} {m m' m'' : mem}

/-! ## The statements -/

abbrev bV : expr := .Evar (idOf 105) tStr
abbrev bP : expr := .Eaddrof bV (tptr tStr)
abbrev lowS (t : Nat) (v : expr) (n : Int) : statement := skip1 (.Scall (some (idOf t)) (.Evar (idOf 137) (tfun [tptr tStr, tulong, tulong] tint)) [bP, v, ci n tint])
/-- `c || call` -/
abbrev orC (c t o : Nat) (s : statement) : statement := .Sifthenelse (tmp c tint) (.Sset (idOf o) (ci 1 tint)) (.Ssequence s (.Sset (idOf o) (.Ecast (tmp t tint) tbool)))
abbrev txnE : expr := .Efield tD (idOf 30) tulong
abbrev stE : expr := .Efield tD (idOf 21) tint
abbrev zeroS : statement → statement := fun r => .Ssequence (skip1 (.Sassign (.Efield bV (idOf 2) cp) (ci 0 tint))) (.Ssequence (skip1 (.Sassign (.Efield bV (idOf 3) tulong) (ci 0 tint))) (.Ssequence (skip1 (.Sassign (.Efield bV (idOf 4) tulong) (ci 0 tint))) r))
abbrev heads : statement := .Ssequence (.Ssequence (.Ssequence (.Ssequence (lowS 165 (ci 22 tint) 4) (orC 165 167 166 (lowS 167 (ci 18 tint) 4))) (orC 166 169 168 (lowS 169 (ci 2 tint) 2))) (orC 168 171 170 (lowS 171 txnE 8))) (orC 170 173 172 (lowS 173 (ci 1 tint) 4))
abbrev wideS : statement := skip1 (.Scall (some (idOf 175)) (.Evar (idOf 141) (tfun [tptr tStr, cp] tint)) [bP, tmp 142 cp])
abbrev goS : statement := skip1 (.Scall (some (idOf 177)) (.Evar (idOf 136) (tfun [tptr tTds, tuchar, cp, tulong] tint)) [tmp 124 (tptr tTds), ci 1 tint, .Efield bV (idOf 2) cp, .Efield bV (idOf 3) tulong])
abbrev allS : statement := .Ssequence (.Ssequence (.Ssequence heads (orC 172 175 174 wideS)) (orC 174 177 176 goS)) (.Sset (idOf 93) (tmp 176 tint))
abbrev endS : statement := .Ssequence (skip1 (.Scall none (.Evar (idOf 100) (tfun [tptr tStr] .Tvoid)) [bP])) (.Ssequence (skip1 (.Sifthenelse (.Eunop .Onotbool (tmp 93 tint) tint) (skip1 (.Sassign stE (ci 4 tint))) .Sskip))
  (.Ssequence (skip1 (.Sifthenelse (tmp 93 tint) (skip1 (.Sset (idOf 178) (.Ecast neg1 tint))) (skip1 (.Sset (idOf 178) (.Ecast (ci 0 tint) tint))))) (.Sreturn (some (tmp 178 tint)))))
kernel_rfl batch_body : sq.body.tds_batch = .Ssequence (skip1 (.Sifthenelse (.Ebinop .One stE (ci 3 tint) tint) retN .Sskip)) (zeroS (.Ssequence allS endS))

/-! ## The parts, each called when the one before it did well -/

theorem wp_orC {P P' : Bool → trace → mem → Prop} {ok : Bool} {t₀ : trace} {v : val} {c t o : Nat} {s : statement} {l : List (ident × val)} (g : Tmp le l) (ht : (l.map Prod.fst).contains (idOf t) = false) (ho : (l.map Prod.fst).contains (idOf o) = false)
    (gc : PTree.get (idOf c) le = some v) (hv : ∀ m, bool_val v tint m = some (!ok)) (h : P ok t₀ m) (hf : ∀ t m, P false t m → P' false t m)
    (call : P true t₀ m → ∀ {Q' : Post}, (∀ t' i m' ok', Lib.Integers.Int.eq i Lib.Integers.Int.zero = ok' → P' ok' (t₀ ++ t') m' → Q'.normal t' e (PTree.set (idOf t) (.Vint i) le) m') → Wp xi ge f s Q' e le m)
    (hq : ∀ t' le' m' ok', PTree.get (idOf o) le' = some (Val.of_bool (!ok')) → Tmp le' l → P' ok' (t₀ ++ t') m' → Q.normal t' e le' m') : Wp xi ge f (orC c t o s) Q e le m := by
  refine wp_if (b := !ok) (eval_tmp gc) (hv m) ?_
  cases ok with
  | false => exact wp_set (v := .Vint (ir 1)) ev_ci (hq _ _ _ false (temps_gss _ _ _) (g.set _ _ ho) (by rw [append_E0]; exact hf _ _ h))
  | true =>
    apply wp_seq
    refine call h fun t' i m' ok' hi h' => ?_
    refine wp_set (eval_cast (eval_tmp (temps_gss _ _ _)) (Homeros.Reader.castT i)) ?_
    show Q.normal (t' ++ E0) _ _ _
    rw [append_E0]
    exact hq _ _ _ ok' (by rw [temps_gss, hi]) ((g.set _ _ ht).set _ _ ho) h'

/-- The string so far, or some string when a call failed. -/
def Sofar (A : Out xi) (tb b : block) (m₁ : mem) (s : List UInt8) (ok : Bool) (t : trace) (m : mem) : Prop :=
  if ok then Grown A tb b none (Span b 0 24) m₁ s t m else ∃ s', Grown A tb b none (Span b 0 24) m₁ s' t m

theorem Sofar.fail {b : block} {m₁ : mem} {s s' : List UInt8} {t : trace} (h : Sofar A tb b m₁ s false t m) : Sofar A tb b m₁ s' false t m := h

/-- One number more. -/
theorem wp_low {b : block} {m₁ : mem} {s : List UInt8} {t₀ : trace} {x : Nat} {v n : Nat} {a : expr} (D : Lows A ge) (hb : PTree.get (idOf 105) e = some (b, tStr)) (hn : PTree.get (idOf 137) e = none)
    (hs : s.length + n + 1 ≤ 2 ^ 63) (hv : v < 2 ^ 64) (h8 : n ≤ 8) (h : Grown A tb b none (Span b 0 24) m₁ s t₀ m) {w : val} (ha : Exec.evalExpr ge e le m a = some w) (hw : sem_cast w (typeof a) tulong m = some (.Vlong (lr v)))
    (hq : ∀ t' i m' ok', Lib.Integers.Int.eq i Lib.Integers.Int.zero = ok' → Sofar A tb b m₁ (s ++ low n v) ok' (t₀ ++ t') m' → Q.normal t' e (PTree.set (idOf x) (.Vint i) le) m') : Wp xi ge f (lowS x a n) Q e le m := by
  obtain ⟨a1, d', mv, st, sa⟩ := h
  refine wp_calls (D tb b d' s v n) hn (argsC (Homeros.Reader.eval_addr hb) rfl (argsC ha hw (args1 (v := .Vint (ir n)) (w := .Vlong (lr n)) ev_ci ?_))) ⟨rfl, sa, st.conn, hs, hv, h8⟩ ?_
  · show some (Common.Values.val.Vlong (Lib.Integers.Int64.repr (Lib.Integers.Int.signed (ir n)))) = _
    rw [signed_ir ⟨by omega, by omega⟩]
  rintro t1 r m2 ⟨a2, d'', mv', st', hr⟩
  have hW : ∀ b' i, Span b 0 24 b' i → Span b 0 24 b' i := fun _ _ => id
  rcases hr with ⟨rfl, sa'⟩ | ⟨rfl, sa'⟩
  · exact hq t1 _ m2 true (by decide +kernel) (Grown.more hW a1 mv st a2 mv' st' sa')
  · exact hq t1 _ m2 false (by decide +kernel) ⟨s, Grown.more hW a1 mv st a2 mv' st' sa'⟩

/-- The text. -/
theorem wp_wide {b zb : block} {z : List UInt8} {m₁ : mem} {s : List UInt8} {t₀ : trace} (U : ∀ tb b d s zb z, Calls xi ge (idOf 141) [tptr tStr, cp] tint (u16Spec A tb b d s zb z)) (hb : PTree.get (idOf 105) e = some (b, tStr)) (hn : PTree.get (idOf 141) e = none)
    (gz : PTree.get (idOf 142) le = some (.Vptr zb (ofs 0))) (hs : s.length + 2 * z.length + 3 ≤ 2 ^ 63) (hz : Held m₁ zb 0 (z ++ [0])) (h0 : 0 ∉ z) (mz : Mine A tb m₁ zb) (hzb : zb ≠ b) (h : Grown A tb b none (Span b 0 24) m₁ s t₀ m)
    (hq : ∀ t' i m' ok', Lib.Integers.Int.eq i Lib.Integers.Int.zero = ok' → Sofar A tb b m₁ (s ++ widen z) ok' (t₀ ++ t') m' → Q.normal t' e (PTree.set (idOf 175) (.Vint i) le) m') : Wp xi ge f wideS Q e le m := by
  obtain ⟨a1, d', mv, st, sa⟩ := h
  have ng : ∀ {b : block}, ¬ Dat.gone none b := fun ⟨_, e⟩ => by cases e
  refine wp_calls (U tb b d' s zb z) hn (argsC (Homeros.Reader.eval_addr hb) rfl (args1 (eval_tmp gz) rfl))
    ⟨rfl, sa, st.conn, hs, mz.held st hz ng fun _ _ h => hzb h.1, h0, mz.step st, hzb, fun g => ng (mv.gone mz.valid g)⟩ ?_
  have hW : ∀ b' i, Span b 0 24 b' i → Span b 0 24 b' i := fun _ _ => id
  rintro t1 r m2 (⟨rfl, a2, d'', mv', st', sa'⟩ | ⟨rfl, s', a2, d'', mv', st', sa'⟩)
  · exact hq t1 _ m2 true (by decide +kernel) (Grown.more hW a1 mv st a2 mv' st' sa')
  · exact hq t1 _ m2 false (by decide +kernel) ⟨s', Grown.more hW a1 mv st a2 mv' st' sa'⟩

/-- How far a batch `l` came: whole, and the queue could go out; or a part of it, its last packet not; or the connection failed only when all of it was queued. -/
def Went (A : Out xi) (l : List (List UInt8)) (ok : Bool) (t : trace) : Prop :=
  if ok then A.acts t = l.map .put ++ [.flush true] else (∃ p, p <+: l ∧ p ≠ l ∧ (A.acts t = p.map .put ∨ A.acts t = p.map .put ++ [.bad])) ∨ A.acts t = l.map .put ++ [.flush false]

def Sent (A : Out xi) (tb b : block) (m₁ : mem) (l : List (List UInt8)) (ok : Bool) (t : trace) (m : mem) : Prop :=
  Went A l ok t ∧ ∃ d s, Moved m₁ none d ∧ Step A tb (fun _ => False) (fun b' i => Conn tb b' i ∨ Span b 0 24 b' i) m₁ m ∧ StrAt A tb m b d s

/-- The packets. -/
theorem wp_go {b : block} {m₁ : mem} {s : List UInt8} {t₀ : trace} {pkt : Nat} (L : Lay ge) (S : ∀ tb ty pkt sb s, Calls xi ge (idOf 136) [tptr tTds, tuchar, cp, tulong] tint (tsendSpec A tb ty pkt sb s)) (hc : A.conn m₁ tb)
    (hb : PTree.get (idOf 105) e = some (b, tStr)) (hn : PTree.get (idOf 136) e = none) (hbt : b ≠ tb) (gt : PTree.get (idOf 124) le = some (.Vptr tb (ofs 0))) (hs : s ≠ []) (hsl : s.length < 2 ^ 62)
    (hp : Mem.load .Mint32 m₁ tb (zOfInt (700 : Nat)) = some (.Vint (ir pkt))) (hp1 : 8 < pkt) (hp2 : pkt < 32768) (hr : Room m₁ tb 696 4) (h : Grown A tb b none (Span b 0 24) m₁ s t₀ m)
    (hq : ∀ t' i m' ok', Lib.Integers.Int.eq i Lib.Integers.Int.zero = ok' → Sent A tb b m₁ (packets (pkt - 8) 1 1 s) ok' (t₀ ++ t') m' → Q.normal t' e (PTree.set (idOf 177) (.Vint i) le) m') : Wp xi ge f goS Q e le m := by
  obtain ⟨a1, d', mv, st, sa⟩ := h
  have ng : ∀ {b : block}, ¬ Dat.gone none b := fun ⟨_, e⟩ => by cases e
  have st' : Step A tb (fun _ => False) (Span b 0 24) m₁ m := st.mono (fun _ _ => ng) fun _ _ _ => id
  cases d' with
  | none => exact absurd (sa.none rfl) hs
  | some x =>
  obtain ⟨q, c⟩ := x
  obtain ⟨k, hqb⟩ := sa.some q c rfl
  have evb : ∀ {m}, Exec.evalExpr ge e le m bV = some (.Vptr b (ofs 0)) := by intro m; simp only [Exec.evalExpr, Homeros.Reader.lval_var hb]; rfl
  refine wp_calls (S tb 1 pkt q s) hn (argsC (eval_tmp gt) rfl (argsC (v := .Vint (ir 1)) ev_ci rfl (argsC (v := .Vptr q (ofs 0)) ((eval_fld L.s rfl evb rfl (by omega)).trans (by rw [Nat.zero_add]; exact sa.p)) rfl
    (args1 (v := .Vlong (lr s.length)) ((eval_fld L.n rfl evb rfl (by omega)).trans sa.n) rfl))))
    ⟨rfl, st.conn, by omega, k.held, k.mine, hsl, ?_, hp1, hp2, room_tb hc st' hr⟩ ?_
  · exact Mem.load_unchanged_on _ _ _ _ _ _ _ st'.thru.rest (fun i _ => ⟨(A.tds hc).2, fun q => q.elim (A.tds hc).1 id, fun h => hbt h.1.symm⟩) hp
  rintro t1 r m2 ⟨s2, p, hpp, hr⟩
  have rest : ∃ d s, Moved m₁ none d ∧ Step A tb (fun _ => False) (fun b' i => Conn tb b' i ∨ Span b 0 24 b' i) m₁ m2 ∧ StrAt A tb m2 b d s :=
    ⟨some (q, c), s, mv, (st'.mono (fun _ _ => id) fun _ _ _ => .inr).trans s2 (fun _ _ => id) fun _ _ _ => .inl, sa.step s2 id (fun _ _ => id) (fun _ _ h => hbt h.1) fun q' _ g h => by
      obtain ⟨c', e⟩ := g; cases e; exact k.mine.ne h.1⟩
  rcases hr with ⟨rfl, rfl, a2⟩ | ⟨rfl, a2⟩
  · exact hq t1 _ m2 true (by decide +kernel) ⟨by simp [Went, A.app, a1, a2], rest⟩
  · refine hq t1 _ m2 false (by decide +kernel) ⟨?_, rest⟩
    rcases a2 with ⟨hne, a2⟩ | ⟨rfl, a2⟩
    · exact .inl ⟨p, hpp, hne, .inr (by simp [A.app, a1, a2])⟩
    · exact .inr (by simp [A.app, a1, a2])

/-! ## The function -/

/-- `tds_batch(t, sql)`: on a connection that is free, the batch's packets and nothing else; 0 when they are all on their way, -1 when the connection failed (or memory ran out: then nothing was sent). -/
def batchSpec (A : Out xi) (tb : block) (st pkt txn : Nat) (zb : block) (z : List UInt8) : FunSpec where
  pre args m := args = [.Vptr tb (ofs 0), .Vptr zb (ofs 0)] ∧ A.conn m tb ∧ Held m zb 0 (z ++ [0]) ∧ 0 ∉ z ∧ Mine A tb m zb ∧ z.length < 2 ^ 60 ∧ Room m tb 552 4 ∧ Room m tb 696 4 ∧
    Mem.load .Mint32 m tb (zOfInt (552 : Nat)) = some (.Vint (ir st)) ∧ st < 2 ^ 31 ∧ Mem.load .Mint32 m tb (zOfInt (700 : Nat)) = some (.Vint (ir pkt)) ∧ 8 < pkt ∧ pkt < 32768 ∧
    Mem.load .Mint64 m tb (zOfInt (704 : Nat)) = some (.Vlong (lr txn)) ∧ txn < 2 ^ 64
  post _ m t r m' := Step A tb (fun _ => False) (fun b' _ => b' = tb) m m' ∧ ((st ≠ 3 ∧ r = .Vint (ir (-1)) ∧ A.acts t = [] ∧ Mem.load .Mint32 m' tb (zOfInt (552 : Nat)) = some (.Vint (ir st))) ∨
    (st = 3 ∧ ∃ ok : Bool, Went A (request pkt txn z) ok t ∧ r = .Vint (ir (if ok then 0 else -1)) ∧ Mem.load .Mint32 m' tb (zOfInt (552 : Nat)) = some (.Vint (ir (if ok then 4 else 3)))))

theorem keep_tb {W : block → Z → Prop} {c : memory_chunk} {o n : Nat} {v : val} (hc : A.conn m tb) (s : Step A tb (fun _ => False) W m m') (hn : intOfZ (size_chunk c) = n) (hW : ∀ i, Within o n i → ¬ W tb i) (hl : Mem.load c m tb (zOfInt o) = some v) :
    Mem.load c m' tb (zOfInt o) = some v :=
  Mem.load_unchanged_on _ _ _ _ _ _ _ s.thru.rest (fun i hi => ⟨(A.tds hc).2, fun q => q.elim (A.tds hc).1 id, hW i (by
    have h1 : intOfZ (zOfInt o) ≤ intOfZ i := hi.1
    have h2 : intOfZ i < intOfZ (ZArith.BinInt.Z.add (zOfInt o) (size_chunk c)) := hi.2
    simp only [intOfZ_zOfInt, intOfZ_add, hn] at h1 h2
    exact ⟨h1, h2⟩)⟩) hl

theorem request_ne {pkt txn : Nat} {z : List UInt8} (h : 8 < pkt) : [] ≠ request pkt txn z := by
  rw [show request pkt txn z = packets (pkt - 8) 1 1 (headers txn ++ widen z) from rfl, packets_eq (by omega)]; simp

theorem heads_len (txn : Nat) : (headers txn).length = 22 := by simp [headers, low_len]

theorem widen_len (z : List UInt8) : (widen z).length ≤ 2 * z.length := by
  suffices h : ∀ n (i : Nat), z.length - i ≤ n → (widen (z.drop i)).length ≤ 2 * (z.length - i) by simpa using h z.length 0 (by omega)
  intro n
  induction n with
  | zero => intro i hi; rw [List.drop_eq_nil_of_le (by omega)]; simp [widen]
  | succ n ih =>
    intro i hi
    by_cases h : i < z.length
    · have l1 := lenAt_le z i h
      have n4 : (Homeros.Tds.units (pointAt z i)).length ≤ Homeros.lenAt z i := by
        obtain ⟨n1, n2, -⟩ := units_len (pointAt z i)
        by_cases q : Homeros.lenAt z i = 1
        · have := n2 ((pointAt_lt h).2 q); omega
        · omega
      have := ih (i + Homeros.lenAt z i) (by omega)
      rw [widen_at h, List.length_append, flat_len]; omega
    · rw [List.drop_eq_nil_of_le (by omega)]; simp [widen]

theorem batch_ok (L : Lay ge) (D : Lows A ge) (U : ∀ tb b d s zb z, Calls xi ge (idOf 141) [tptr tStr, cp] tint (u16Spec A tb b d s zb z))
    (S : ∀ tb ty pkt sb s, Calls xi ge (idOf 136) [tptr tTds, tuchar, cp, tulong] tint (tsendSpec A tb ty pkt sb s)) (X : ∀ tb b d s, Calls xi ge (idOf 100) [tptr tStr] .Tvoid (sfreeSpec A tb b d s))
    (tb : block) (st pkt txn : Nat) (zb : block) (z : List UInt8) : Satisfies xi ge (.Internal sq.fn.tds_batch) (batchSpec A tb st pkt txn zb z) := by
  refine framed (by decide) (by decide) (by decide) ?_
  rintro args m ⟨rfl, hc, hz, h0, mz, hzl, rst, reo, lst, hst, lpk, hp1, hp2, ltx, htx⟩
  refine ⟨_, rfl, fun e m1 V E => ?_⟩
  have iz : (idOf 105, tStr) ∈ sq.fn.tds_batch.fn_vars := by decide
  have hz4 : intOfZ (sizeof ge.genv_cenv tStr) = 24 := by rw [L.size, intOfZ_zOfInt]
  have only : ∀ {P : ident → Prop}, P (idOf 105) → ∀ x ∈ sq.fn.tds_batch.fn_vars, P x.1 := fun h x hx => by cases List.mem_singleton.1 hx; exact h
  obtain ⟨s1, hm⟩ := E.enter hc (by intro x hx; cases List.mem_singleton.1 hx; show 0 < intOfZ (sizeof ge.genv_cenv tStr); omega)
  have g : Tmp (PTree.set (idOf 142) (.Vptr zb (ofs 0)) (PTree.set (idOf 124) (.Vptr tb (ofs 0)) (create_undef_temps sq.fn.tds_batch.fn_temps))) [(idOf 142, .Vptr zb (ofs 0)), (idOf 124, .Vptr tb (ofs 0))] := by
    intro x hx; simp only [List.mem_cons, List.not_mem_nil, or_false] at hx
    rcases hx with rfl | rfl <;> simp (config := {decide := true}) only [temps_gso, temps_gss]
  change Wp xi ge _ _ _ e (PTree.set (idOf 142) _ (PTree.set (idOf 124) _ _)) _
  revert g; generalize PTree.set (idOf 142) _ (PTree.set (idOf 124) _ _) = le1; intro g
  have mb := hm _ iz
  have eb := E.get _ iz
  have rb : Room m1 (V (idOf 105)) 0 24 := (E.own _ iz).room (n := 24) hz4
  have bz : V (idOf 105) ≠ zb := E.old mz.valid iz
  have ng : ∀ {b : block}, ¬ Dat.gone none b := fun ⟨_, e⟩ => by cases e
  generalize hw : V (idOf 105) = b at *
  have same : ∀ {c : memory_chunk} {o n : Nat} {v : val}, intOfZ (size_chunk c) = n → Mem.load c m tb (zOfInt o) = some v → Mem.load c m1 tb (zOfInt o) = some v := fun {c o n v} hn h => keep_tb (c := c) (o := o) (n := n) hc s1 hn (fun _ _ => id) h
  have etD : ∀ {le}, PTree.get (idOf 124) le = some (.Vptr tb (ofs 0)) → ∀ {m}, Exec.evalExpr ge e le m tD = some (.Vptr tb (ofs 0)) := fun h _ => by simp only [Exec.evalExpr, h]; rfl
  -- leaving
  have leave : ∀ {m' W}, Step A tb (fun _ => False) W m1 m' → ∃ m'', Mem.free_list m' (blocks_of_env ge e) = some m'' ∧ Step A tb (Var sq.fn.tds_batch.fn_vars V) (fun _ _ => False) m' m'' := fun st => E.exit hm st fun _ _ => id
  have out : ∀ {m' m''}, A.conn m' tb → Step A tb (Var sq.fn.tds_batch.fn_vars V) (fun _ _ => False) m' m'' → ∀ {v}, Mem.load .Mint32 m' tb (zOfInt (552 : Nat)) = some v → Mem.load .Mint32 m'' tb (zOfInt (552 : Nat)) = some v := by
    intro m' m'' hc' st v hl
    exact Mem.load_unchanged_on _ _ _ _ _ _ _ st.thru.rest (fun i _ => ⟨(A.tds hc').2, fun q => q.elim (A.tds hc').1 fun ⟨x, hx, e⟩ => only (P := fun i => V i ≠ tb) (by rw [hw]; exact mb.ne) x hx e, id⟩) hl
  have back : ∀ {m' m''}, Step A tb (fun _ => False) (fun b' i => b' = tb ∨ Span b 0 24 b' i) m1 m' → Step A tb (Var sq.fn.tds_batch.fn_vars V) (fun _ _ => False) m' m'' → Step A tb (fun _ => False) (fun b' _ => b' = tb) m m'' := fun st st' =>
    ((s1.mono (W' := fun b' _ => b' = tb) (fun _ _ => id) fun _ _ _ => False.elim).trans st (fun _ _ => id) fun b' i hv h => h.elim id fun h => (E.old hv iz (hw.trans h.1.symm)).elim).trans st'
      (fun b' hv ⟨x, hx, e⟩ => only (P := fun i => V i ≠ b') (E.old hv iz) x hx e) fun _ _ _ => False.elim
  rw [sq.fn.tds_batch.fn_body_eq, batch_body]
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool (!decide (st = 3))) (b := !decide (st = 3)) (eval_bin ((eval_fld L.state rfl (etD g.tail.head) rfl (by omega)).trans (by rw [Nat.zero_add]; exact same (c := .Mint32) (n := 4) rfl lst)) ev_ci ?_) (by simp [typeof]) ?_
  · refine (rfl : _ = some (Val.of_bool (!Lib.Integers.Int.eq (ir st) (ir (3 : Nat))))).trans ?_
    rw [ir_eq ⟨by omega, by omega⟩ ⟨by omega, by omega⟩]; congr 4; exact propext Int.ofNat_inj
  by_cases h3 : st = 3
  case neg =>
    rw [decide_eq_false h3]
    obtain ⟨m', hf, s'⟩ := leave (.refl (F := fun _ => False) (W := fun _ _ => False) s1.conn)
    exact Homeros.Reader.wp_ret rfl ev_neg rfl ⟨m', hf, back (.refl s1.conn) s', .inl ⟨h3, rfl, A.nil, out s1.conn s' (same rfl lst)⟩⟩
  subst h3
  apply wp_skip
  -- an empty string
  have ev : ∀ {m}, Exec.evalExpr ge e le1 m bV = some (.Vptr b (ofs 0)) := by intro m; simp only [Exec.evalExpr, Homeros.Reader.lval_var eb]; rfl
  have cut : ∀ {m o n}, 24 ≥ o + n → Room m b 0 24 → Room m b o n := fun h r i hi => r i ⟨by have := hi.1; omega, by have := hi.2; omega⟩
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_sfld (n := 8) (v := nullP) L.s rfl ev rfl rfl rfl (cut (by omega) rb) (by omega) ev_ci rfl rfl fun m2 w2 l2 => ?_
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_sfld (n := 8) (v := nullP) L.n rfl ev rfl rfl rfl (cut (by omega) (rb.keep w2)) (by omega) ev_ci rfl rfl fun m3 w3 l3 => ?_
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_sfld (n := 8) (v := nullP) L.cap rfl ev rfl rfl rfl (cut (by omega) ((rb.keep w2).keep w3)) (by omega) ev_ci rfl rfl fun m4 w4 l4 => ?_
  have w : Wrote b 0 24 m1 m4 := ((w2.mono fun _ _ h => ⟨h.1, by have := h.2.1; omega, by have := h.2.2; omega⟩).trans (w3.mono fun _ _ h => ⟨h.1, by have := h.2.1; omega, by have := h.2.2; omega⟩)).trans
    (w4.mono fun _ _ h => ⟨h.1, by have := h.2.1; omega, by have := h.2.2; omega⟩)
  have s4 := Step.wrote s1.conn w mb.ne mb.own
  have h4 : StrAt A tb m4 b none [] := {
    p := w4.load (o := 0) (w3.load (o := 0) l2 (n := 8) rfl fun i hi h => by have := hi.2; have := h.2.1; omega) (n := 8) rfl fun i hi h => by have := hi.2; have := h.2.1; omega
    n := w4.load (o := 8) l3 (n := 8) rfl fun i hi h => by have := hi.2; have := h.2.1; omega
    cap := l4
    room := rb.keep w
    mine := mb.step s4
    none := fun _ => rfl
    some := nofun }
  have tk : ∀ {c : memory_chunk} {o n : Nat} {v : val}, intOfZ (size_chunk c) = n → Mem.load c m tb (zOfInt o) = some v → Mem.load c m4 tb (zOfInt o) = some v := fun {c o n v} hn h =>
    keep_tb (c := c) (o := o) (n := n) s1.conn s4 hn (fun _ _ h => mb.ne h.1.symm) (same hn h)
  have tr : ∀ {o n}, Room m tb o n → Room m4 tb o n := fun h => room_tb s1.conn s4 (room_tb hc s1 h)
  have mz4 := (mz.step s1).step s4
  have hz4' : Held m4 zb 0 (z ++ [0]) := (mz.step s1).held s4 (mz.held s1 hz id fun _ _ => id) id fun _ _ h => bz h.1.symm
  have bi : ∀ {i : Lib.Integers.int} {ok : Bool}, Lib.Integers.Int.eq i Lib.Integers.Int.zero = ok → ∀ m, bool_val (.Vint i) tint m = some (!ok) := fun h m => by rw [← h]; rfl
  have bb : ∀ (ok : Bool) (m : mem), bool_val (Val.of_bool (!ok)) tint m = some (!ok) := fun ok m => by cases ok <;> rfl
  have nl : PTree.get (idOf 137) e = none := E.none _ (by decide)
  have wl := widen_len z
  -- the headers
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_seq; apply wp_seq; apply wp_seq; apply wp_seq; apply wp_seq
  refine wp_low (v := 22) (n := 4) (a := ci 22 tint) D eb nl (by simp) (by omega) (by omega) ⟨A.nil, none, .refl none, .refl s4.conn, h4⟩ ev_ci rfl fun t1 i1 m5 ok1 b1 p1 => ?_
  refine wp_orC (P' := Sofar A tb b m4 (low 4 22 ++ low 4 18)) (g.set _ _ rfl) rfl rfl (temps_gss _ _ _) (bi b1) p1 (fun _ _ h => h) (fun h {Q'} hq => wp_low (v := 18) (n := 4) (a := ci 18 tint) D eb nl (by simp [low_len]) (by omega) (by omega) h ev_ci rfl hq) fun t2 le2 m6 ok2 b2 g2 p2 => ?_
  refine wp_orC (P' := Sofar A tb b m4 (low 4 22 ++ low 4 18 ++ low 2 2)) g2 rfl rfl b2 (bb ok2) p2 (fun _ _ h => h) (fun h {Q'} hq => wp_low (v := 2) (n := 2) (a := ci 2 tint) D eb nl (by simp [low_len]) (by omega) (by omega) h ev_ci rfl hq) fun t3 le3 m7 ok3 b3 g3 p3 => ?_
  refine wp_orC (P' := Sofar A tb b m4 (low 4 22 ++ low 4 18 ++ low 2 2 ++ low 8 txn)) g3 rfl rfl b3 (bb ok3) p3 (fun _ _ h => h) (fun h {Q'} hq => wp_low (v := txn) (n := 8) (a := txnE) (w := .Vlong (lr txn)) D eb nl (by simp [low_len]) htx (by omega) h ?_ rfl hq) fun t4 le4 m8 ok4 b4 g4 p4 => ?_
  · obtain ⟨-, _, -, st, -⟩ := h
    refine (eval_fld L.txn rfl (etD g3.tail.head) rfl (by omega)).trans ?_
    exact keep_tb (o := 704) (n := 8) s4.conn (st.mono (F' := fun _ => False) (fun _ _ => ng) fun _ _ _ => id) rfl (fun _ _ h => mb.ne h.1.symm) (tk (n := 8) rfl ltx)
  refine wp_orC (P' := Sofar A tb b m4 (headers txn)) g4 rfl rfl b4 (bb ok4) p4 (fun _ _ h => h) (fun h {Q'} hq => wp_low (v := 1) (n := 4) (a := ci 1 tint) D eb nl (by simp [low_len]) (by omega) (by omega) h ev_ci rfl hq) fun t5 le5 m9 ok5 b5 g5 p5 => ?_
  -- the text
  refine wp_orC (P' := Sofar A tb b m4 (headers txn ++ widen z)) g5 rfl rfl b5 (bb ok5) p5 (fun _ _ h => h)
    (fun h {Q'} hq => wp_wide U eb (E.none _ (by decide)) g5.head (by rw [heads_len]; omega) hz4' h0 mz4 bz.symm h hq) fun t6 le6 m10 ok6 b6 g6 p6 => ?_
  -- the packets
  refine wp_orC (P' := Sent A tb b m4 (request pkt txn z)) g6 rfl rfl b6 (bb ok6) p6 (fun t m h => ?_)
    (fun h {Q'} hq => wp_go L S s4.conn eb (E.none _ (by decide)) mb.ne g6.tail.head (fun q => by have := congrArg List.length q; rw [List.length_append, heads_len, List.length_nil] at this; omega)
      (by rw [List.length_append, heads_len]; omega) (tk (n := 4) rfl lpk) hp1 hp2 (tr reo) h hq) fun t7 le7 m11 ok7 b7 g7 p7 => ?_
  · obtain ⟨s', a, d', mv, st, sa⟩ := h
    exact ⟨.inl ⟨[], List.nil_prefix, request_ne (by omega), .inl a⟩, d', s', mv, st.mono (fun _ _ => ng) fun _ _ _ => .inr, sa⟩
  refine wp_set (eval_tmp b7) ?_
  have g8 := g7.put (idOf 93) (Val.of_bool (!ok7)) rfl
  revert g8; generalize PTree.set (idOf 93) _ le7 = le8; intro g8
  obtain ⟨went, d, s', mv, st, sa⟩ := p7
  -- the string goes
  apply wp_seq
  refine wp_calls (X tb b d s') (E.none _ (by decide)) (args1 (Homeros.Reader.eval_addr eb) rfl) ⟨rfl, sa, st.conn⟩ ?_
  rintro t8 v m12 ⟨a8, s8⟩
  have gone : ∀ b', Mem.valid_block m4 b' → ¬ d.gone b' := fun b' hv g => ng (mv.gone hv g)
  have st8 : Step A tb (fun _ => False) (fun b' i => Conn tb b' i ∨ Span b 0 24 b' i) m4 m12 := st.trans s8 (fun b' hv => gone b' hv) fun _ _ _ => .inr
  have ls : Mem.load .Mint32 m12 tb (zOfInt (552 : Nat)) = some (.Vint (ir 3)) := keep_tb (o := 552) (n := 4) s4.conn st8 rfl (fun i hi h => by
    have h1 := hi.1; have h2 := hi.2
    rcases h with ⟨-, h | h⟩ | h
    · have : intOfZ i < (0 : Nat) + (552 : Nat) := h.2; omega
    · have := h.1; omega
    · exact mb.ne h.1.symm) (tk (n := 4) rfl lst)
  have rs : Room m12 tb 552 4 := room_tb s4.conn st8 (tr rst)
  -- busy
  apply wp_seq; apply wp_seq; apply wp_skip
  have busy : ∀ {Q : Post}, (∀ m13, Step A tb (fun _ => False) (fun b' i => b' = tb ∨ Span b 0 24 b' i) m4 m13 → Mem.load .Mint32 m13 tb (zOfInt (552 : Nat)) = some (.Vint (ir (if ok7 then 4 else 3))) → Q.normal E0 e le8 m13) →
      Wp xi ge sq.fn.tds_batch (.Sifthenelse (.Eunop .Onotbool (tmp 93 tint) tint) (skip1 (.Sassign stE (ci 4 tint))) .Sskip) Q e le8 m12 := by
    intro Q hq
    have st9 := st8.mono (F' := fun _ => False) (W' := fun b' i => b' = tb ∨ Span b 0 24 b' i) (fun _ _ => id) fun _ _ _ h => h.imp (fun h => h.1) id
    refine wp_if (v := Val.of_bool ok7) (b := ok7) (eval_un (eval_tmp g8.head) (by cases ok7 <;> rfl)) (by cases ok7 <;> rfl) ?_
    cases ok7 with
    | false => exact wp_skip (hq _ st9 ls)
    | true =>
      apply wp_seq; apply wp_skip
      refine wp_sfld (n := 4) (v := .Vint (ir 4)) L.state rfl (etD g8.tail.tail.head) rfl rfl rfl rs (by omega) ev_ci rfl rfl fun m13 w13 l13 => ?_
      have s13 := Step.here s8.conn (Homeros.Reader.Only.thru w13) id (fun b q => ⟨id, fun i h => (A.tds s8.conn).1 (h.1 ▸ q)⟩) fun i h q => by have := h.2.1; have : intOfZ i < (0 : Nat) + (552 : Nat) := q.2; omega
      exact hq _ (st9.trans s13 (fun _ _ => id) fun _ _ _ h => .inl h.1) l13
  refine busy fun m13 s13 l13 => ?_
  apply wp_seq; apply wp_seq; apply wp_skip
  have tern : ∀ {Q : Post}, (∀ le', PTree.get (idOf 178) le' = some (.Vint (ir (if ok7 then 0 else -1))) → Q.normal E0 e le' m13) →
      Wp xi ge sq.fn.tds_batch (.Sifthenelse (tmp 93 tint) (skip1 (.Sset (idOf 178) (.Ecast neg1 tint))) (skip1 (.Sset (idOf 178) (.Ecast (ci 0 tint) tint)))) Q e le8 m13 := by
    intro Q hq
    refine wp_if (b := !ok7) (eval_tmp g8.head) (bb ok7 m13) ?_
    cases ok7 with
    | false => apply wp_seq; apply wp_skip; exact wp_set (eval_cast ev_neg rfl) (hq _ (temps_gss _ _ _))
    | true => apply wp_seq; apply wp_skip; exact wp_set (eval_cast (v := .Vint (ir 0)) ev_ci rfl) (hq _ (temps_gss _ _ _))
  refine tern fun le9 g9 => ?_
  have sz : Step A tb (fun _ => False) (fun b' i => b' = tb ∨ Span b 0 24 b' i) m1 m13 := (s4.mono (fun _ _ => id) fun _ _ _ => .inr).trans s13 (fun _ _ => id) fun _ _ _ => id
  obtain ⟨m14, hf, s14⟩ := leave sz
  refine wp_retT (eval_tmp g9) rfl rfl ⟨m14, hf, back sz s14, .inr ⟨rfl, ok7, ?_, rfl, out sz.conn s14 l13⟩⟩
  cases ok7 with
  | false => simpa [Went, A.app, A.nil, a8] using went
  | true => simpa [Went, A.app, A.nil, a8] using went

#print axioms batch_ok
end Homeros.Reader.Sq
