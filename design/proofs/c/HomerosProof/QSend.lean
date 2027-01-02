import HomerosProof.Q16

/-! # `tds_send`: a request as packets -/

namespace Homeros.Reader.Sq

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source
open Homeros.Tds (low packet packets)
open Homeros.Reader.Sv (retI wp_retI)

variable {xi : ExternalCalls} {ge : genv} {A : Out xi} {tb : block} {f : function} {Q : Post} {e : env} {le : temp_env} {m m' m'' : mem}

/-! ## Chars -/

theorem char_int (z : Int) : sem_cast (.Vint (ir z)) tint tschar m = some (.Vint (ir (sval (UInt8.ofNat (z % 256).toNat)))) := by
  refine (rfl : _ = some (Common.Values.val.Vint (Lib.Integers.Int.sign_ext (zOfInt 8) (ir z)))).trans ?_
  refine congrArg (fun x => some (Common.Values.val.Vint x)) (Eq.trans ?_ (sext8 (z % 256).toNat))
  have b := (⟨by show (0 : Int) < 8; omega, by show (8 : Int) ≤ 32; omega⟩ : (ZArith.BinInt.Z.lt .Z0 (zOfInt 8)) ∧ ZArith.BinInt.Z.le (zOfInt 8) (zOfInt 32))
  rw [Lib.Integers.Int.sign_ext_shr_shl_proof (zOfInt 8) (ir z) b, Lib.Integers.Int.sign_ext_shr_shl_proof (zOfInt 8) (ir ((z % 256).toNat : Nat)) b]
  congr 1; apply bv32_inj.1; rw [bv32_shl, bv32_shl]
  generalize hk : (bv32 _).toNat = k
  have hk : k = 24 := by rw [← hk]; decide +kernel
  subst hk
  apply BitVec.eq_of_toNat_eq
  rw [bv32_ir, bv32_ir, BitVec.toNat_shiftLeft, BitVec.toNat_shiftLeft, BitVec.toNat_ofInt, BitVec.toNat_ofInt, Nat.shiftLeft_eq, Nat.shiftLeft_eq]; omega

theorem char_bool (b : Bool) : sem_cast (Val.of_bool b) tint tschar m = some (.Vint (ir (sval (if b then 1 else 0)))) := by
  cases b
  · exact (char_int 0).trans rfl
  · exact (char_int 1).trans rfl
theorem char_byte {a : Nat} : sem_cast (.Vint (ir a)) tuchar tschar m = some (.Vint (ir (sval (UInt8.ofNat a)))) := congrArg (fun x => some (Common.Values.val.Vint x)) (sext8 a)
theorem char_succ (c : UInt8) : sem_cast (.Vint (ir (sval c + 1))) tint tschar m = some (.Vint (ir (sval (c + 1)))) := by
  rw [char_int]; refine congrArg (fun x => some (Common.Values.val.Vint (ir (sval x)))) ?_
  apply UInt8.toNat_inj.1
  have := c.toNat_lt
  simp only [UInt8.toNat_ofNat', UInt8.toNat_add, sval]
  show _ = (c.toNat + 1) % 256
  split <;> omega

theorem div256 {i : Nat} (h : i < 2 ^ 63) : sem_binary_operation ge.genv_cenv .Odiv (.Vlong (lr i)) tulong (.Vint (ir 256)) tint m = some (.Vlong (lr (i / 256 : Nat))) := by
  show (if (Lib.Integers.Int64.eq (cast_int_long .Signed (ir 256)) Lib.Integers.Int64.zero) = true then none else some (Common.Values.val.Vlong (Lib.Integers.Int64.divu (lr i) (cast_int_long .Signed (ir 256))))) = _
  rw [show Lib.Integers.Int64.eq (cast_int_long .Signed (ir 256)) Lib.Integers.Int64.zero = false from by decide +kernel, show cast_int_long .Signed (ir 256) = lr (256 : Nat) from by decide +kernel]
  have u : ∀ n : Nat, n < 2 ^ 64 → Lib.Integers.Int64.unsigned (lr n) = zOfInt n := fun n hn => intOfZ_injective (by rw [intOfZ_Int64_unsigned, lr_nat n hn, intOfZ_zOfInt])
  show some (Common.Values.val.Vlong (Lib.Integers.Int64.repr (ZArith.BinInt.Z.div (Lib.Integers.Int64.unsigned (lr i)) (Lib.Integers.Int64.unsigned (lr (256 : Nat)))))) = _
  rw [u i (by omega), u 256 (by omega)]
  exact congrArg (fun z => some (Common.Values.val.Vlong (Lib.Integers.Int64.repr z))) (intOfZ_injective (by
    simp only [ZArith.BinInt.Z.div, intOfZ_zOfInt]; show (i : Int) / 256 = _; omega))

/-- One byte changed. -/
theorem _root_.Homeros.Held.put {b : block} {o i : Nat} {l : List UInt8} {c : UInt8} (h : Held m b o l) (hi : i < l.length) (w : Wrote b (o + i) 1 m m') (hc : Held m' b (o + i) [c]) : Held m' b o (l.set i c) := by
  have e : l = l.take i ++ ([l[i]] ++ l.drop (i + 1)) := by simp
  have hl : (l.take i).length = i := List.length_take_of_le (Nat.le_of_lt hi)
  rw [List.set_eq_take_append_cons_drop, ite_eq_left hi]
  rw [e] at h
  have h1 := h.split.1
  have h2 := h.split.2.split.2
  refine Held.append (h1.only w fun j hj h => by have := h.2.1; have := hj.2; omega) ?_
  show Held m' b _ ([c] ++ l.drop (i + 1))
  rw [hl] at h2 ⊢
  exact Held.append hc (h2.only w fun j hj h => by have := h.2.2; have := hj.1; simp only [List.length_singleton] at *; omega)

/-! ## The function -/

/-- What `tds_send` writes in the connection: its `Net`, and "a packet ended". -/
def Conn (tb : block) (b : block) (i : Z) : Prop := b = tb ∧ (Within 0 NET i ∨ Within 696 4 i)

/-- `tds_send(t, type, s, n)`: every packet of the message, in order, and then what is queued goes out; or the connection fails on the way. -/
def tsendSpec (A : Out xi) (tb : block) (ty pkt : Nat) (sb : block) (s : List UInt8) : FunSpec where
  pre args m := args = [.Vptr tb (ofs 0), .Vint (ir ty), .Vptr sb (ofs 0), .Vlong (lr s.length)] ∧ A.conn m tb ∧ ty < 256 ∧ Held m sb 0 s ∧ Mine A tb m sb ∧ s.length < 2 ^ 62 ∧
    Mem.load .Mint32 m tb (zOfInt (700 : Nat)) = some (.Vint (ir pkt)) ∧ 8 < pkt ∧ pkt < 32768 ∧ Room m tb 696 4
  post _ m t r m' := Step A tb (fun _ => False) (Conn tb) m m' ∧ ∃ p : List (List UInt8), p <+: packets (pkt - 8) ty 1 s ∧
    ((r = .Vint (ir 0) ∧ p = packets (pkt - 8) ty 1 s ∧ A.acts t = p.map .put ++ [.flush true]) ∨
     (r = .Vint (ir (-1)) ∧ (p ≠ packets (pkt - 8) ty 1 s ∧ A.acts t = p.map .put ++ [.bad] ∨ p = packets (pkt - 8) ty 1 s ∧ A.acts t = p.map .put ++ [.flush false])))

abbrev tD : expr := .Ederef (tmp 127 (tptr tTds)) tTds
abbrev pA : expr := .Evar (idOf 85) (tarray tschar 32768)
abbrev px (k : Int) : expr := .Ederef (.Ebinop .Oadd pA (ci k tint) cp) tschar
abbrev kT : expr := tmp 110 tulong
abbrev k8 : expr := .Ebinop .Oadd kT (ci 8 tint) tulong
abbrev netE : expr := .Eaddrof (.Efield tD (idOf 20) tNet) (tptr tNet)
abbrev minS : statement := .Ssequence (skip1 (.Sifthenelse (.Ebinop .Olt (tmp 3 tulong) (tmp 103 tulong) tint) (skip1 (.Sset (idOf 166) (.Ecast (tmp 3 tulong) tulong))) (skip1 (.Sset (idOf 166) (.Ecast (tmp 103 tulong) tulong))))) (.Sset (idOf 110) (tmp 166 tulong))
abbrev hdrS : statement := .Ssequence (.Ssequence (.Ssequence (skip1 (.Sassign (px 1) (.Ebinop .Oeq kT (tmp 3 tulong) tint)))
  (.Sassign (px 2) (.Ecast (.Ebinop .Odiv k8 (ci 256 tint) tulong) tschar))) (.Sassign (px 3) (.Ecast k8 tschar))) (.Sassign (px 6) (.Ebinop .Oadd (px 6) (ci 1 tint) tint))
abbrev sendS : statement := .Ssequence (skip1 (.Scall (some (idOf 167)) (.Evar (idOf 136) (tfun [tptr tNet, vp, tulong] tint)) [netE, pA, k8])) (.Sifthenelse (tmp 167 tint) retN .Sskip)
abbrev onS : statement := .Ssequence (skip1 (.Sset (idOf 2) (.Ebinop .Oadd (tmp 2 cp) kT cp))) (.Sset (idOf 3) (.Ebinop .Osub (tmp 3 tulong) kT tulong))
abbrev pktS : statement := .Ssequence minS (.Ssequence hdrS (.Ssequence (skip1 (.Scall none (.Evar (idOf 77) (tfun [vp, vp, tulong] vp)) [.Ebinop .Oadd pA (ci 8 tint) cp, tmp 2 cp, kT])) (.Ssequence sendS onS)))
kernel_rfl send_body : sq.body.tds_send = .Ssequence (skip1 (.Sset (idOf 103) (.Ecast (.Ebinop .Osub (.Efield tD (idOf 29) tuint) (ci 8 tint) tuint) tulong)))
  (.Ssequence (.Ssequence (skip1 (.Scall none (.Evar (idOf 78) (tfun [vp, tint, tulong] vp)) [pA, ci 0 tint, ci 8 tint])) (.Sassign (px 0) (.Ecast (tmp 14 tuchar) tschar)))
  (.Ssequence (.Sloop pktS (skip1 (.Sifthenelse (tmp 3 tulong) .Sskip .Sbreak)))
  (.Ssequence (skip1 (.Sassign (.Efield tD (idOf 28) tint) (ci 0 tint))) (.Ssequence (skip1 (.Scall (some (idOf 168)) (.Evar (idOf 137) (tfun [tptr tNet] tint)) [netE])) (.Sreturn (some (tmp 168 tint)))))))

/-- A message's first packet, and the rest. -/
theorem packets_eq {room ty id : Nat} {s : List UInt8} (h : 0 < room) : packets room ty id s =
    packet ty id (decide (min s.length room = s.length)) (s.take (min s.length room)) :: if s.length ≤ room then [] else packets room ty (id + 1) (s.drop (min s.length room)) := by
  rw [packets]
  by_cases q : s.length ≤ room
  · rw [ite_eq_left (.inl q), ite_eq_left q, Nat.min_eq_left q, List.take_length, decide_eq_true rfl]
  · rw [ite_eq_right (by omega), ite_eq_right q, Nat.min_eq_right (by omega), decide_eq_false (by omega)]

abbrev hdr (ty : Nat) (x1 x2 x3 : UInt8) (j : Nat) : List UInt8 := [UInt8.ofNat ty, x1, x2, x3, 0, 0, UInt8.ofNat j, 0]

theorem ofNat_succ (j : Nat) : UInt8.ofNat j + 1 = UInt8.ofNat (j + 1) := by
  apply UInt8.toNat_inj.1; simp only [UInt8.toNat_add, UInt8.toNat_ofNat']; show (j % 256 + 1) % 256 = _; omega

/-- A char stored in the packet's head. -/
theorem wp_hd {a : expr} {pb : block} {k : Nat} {l : List UInt8} {w : val} {c : UInt8} (hp : PTree.get (idOf 85) e = some (pb, tarray tschar 32768)) (hr : Room m pb 0 32768) (hk : k < l.length) (hl : l.length = 8) (h : Held m pb 0 l)
    (ha : Exec.evalExpr ge e le m a = some w) (hw : sem_cast w (typeof a) tschar m = some (.Vint (ir (sval c))))
    (hq : ∀ m', Wrote pb 0 32768 m m' → Held m' pb 0 (l.set k c) → Q.normal E0 e le m') : Wp xi ge f (.Sassign (px k) a) Q e le m :=
  wp_ch (o := 0 + k) (Homeros.Reader.eval_ixc (Homeros.Reader.eval_array hp) (.inr rfl) k (by omega)) (by omega) (fun i hi => hr i ⟨by have := hi.1; omega, by have := hi.2; omega⟩) ha hw fun m' w h' =>
    hq m' (w.mono fun _ _ h => ⟨h.1, by have := h.2.1; omega, by have := h.2.2; omega⟩) (h.put hk w h')

/-- The head of one packet. -/
theorem wp_hdr {pb : block} {k n ty j : Nat} {x1 x2 x3 : UInt8} (hp : PTree.get (idOf 85) e = some (pb, tarray tschar 32768)) (hr : Room m pb 0 32768) (h : Held m pb 0 (hdr ty x1 x2 x3 j))
    (gk : PTree.get (idOf 110) le = some (.Vlong (lr k))) (gn : PTree.get (idOf 3) le = some (.Vlong (lr n))) (hk : k < 2 ^ 62) (hn : n < 2 ^ 62)
    (hq : ∀ m', Wrote pb 0 32768 m m' → Held m' pb 0 (hdr ty (if decide (k = n) then 1 else 0) (UInt8.ofNat ((k + 8) / 256)) (UInt8.ofNat (k + 8)) (j + 1)) → Q.normal E0 e le m') : Wp xi ge f hdrS Q e le m := by
  have e8 : ∀ {m}, Exec.evalExpr ge e le m k8 = some (.Vlong (lr (k + 8 : Nat))) := eval_bin (eval_tmp gk) ev_ci (addk (k := 8) (by omega))
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_hd (k := 1) (w := Val.of_bool (decide (k = n))) hp hr (by show _ < 8; omega) rfl h (eval_bin (eval_tmp gk) (eval_tmp gn) ?_) (char_bool _) fun m1 w1 h1 => ?_
  · refine (rfl : _ = some (Val.of_bool (Lib.Integers.Int64.eq (lr k) (lr n)))).trans ?_
    rw [lr_eq (by omega) (by omega)]
  refine wp_hd (k := 2) hp (hr.keep w1) (by show _ < 8; omega) rfl h1 (eval_cast (eval_bin e8 ev_ci (div256 (by omega))) (char_long (by omega))) (Homeros.Reader.cast_char _) fun m2 w2 h2 => ?_
  refine wp_hd (k := 3) hp ((hr.keep w1).keep w2) (by show _ < 8; omega) rfl h2 (eval_cast e8 (char_long (by omega))) (Homeros.Reader.cast_char _) fun m3 w3 h3 => ?_
  have l6 := (Homeros.Reader.eval_atc (ge := ge) (le := le) (Homeros.Reader.eval_ixc (m := m3) (Homeros.Reader.eval_array hp) (.inr rfl) 6 (by omega)) (by omega)).trans (h3.char_at (i := 6) (by show 6 < 8; omega))
  refine wp_hd (k := 6) (c := UInt8.ofNat j + 1) (w := .Vint (ir (sval (UInt8.ofNat j) + 1))) hp (((hr.keep w1).keep w2).keep w3) (by show _ < 8; omega) rfl h3 (eval_bin l6 ev_ci ?_) (char_succ _) fun m4 w4 h4 => ?_
  · exact (rfl : _ = some (Common.Values.val.Vint (Lib.Integers.Int.add (ir (sval (UInt8.ofNat j))) (ir 1)))).trans (by rw [ir_add])
  rw [ofNat_succ] at h4
  exact hq m4 (((w1.trans w2).trans w3).trans w4) h4

theorem eval_net (L : Lay ge) (g : PTree.get (idOf 127) le = some (.Vptr tb (ofs 0))) : Exec.evalExpr ge e le m netE = some (.Vptr tb (ofs 0)) := by
  have h : Exec.evalExpr ge e le m tD = some (.Vptr tb (ofs 0)) := by simp only [Exec.evalExpr, g]; rfl
  simp only [Exec.evalExpr, Exec.evalLvalue] at h ⊢
  simp only [h, show typeof tD = tTds from rfl, L.net tb (ofs 0), ofs_add]

theorem room_tb {W : block → Z → Prop} (hc : A.conn m tb) (s : Step A tb (fun _ => False) W m m') {o n : Nat} (hr : Room m tb o n) : Room m' tb o n :=
  s.thru.room hr (A.tds hc).2 fun q => q.elim (A.tds hc).1 id

theorem prefix_rest {p q l : List (List UInt8)} (h : l = p ++ q) : p <+: l := ⟨q, h.symm⟩

theorem tsend_ok (L : Lay ge) (K : Asks A ge) (hsz : sizeof ge.genv_cenv (tarray tschar 32768) = zOfInt 32768) (tb : block) (ty pkt : Nat) (sb : block) (s : List UInt8) :
    Satisfies xi ge (.Internal sq.fn.tds_send) (tsendSpec A tb ty pkt sb s) := by
  refine framed (by decide) (by decide) (by decide) ?_
  rintro args m ⟨rfl, hc, hty, hs, msb, hsl, hpk, hp1, hp2, hre⟩
  refine ⟨_, rfl, fun e m1 V E => ?_⟩
  have iz : (idOf 85, tarray tschar 32768) ∈ sq.fn.tds_send.fn_vars := by decide
  have hz4 : intOfZ (sizeof ge.genv_cenv (tarray tschar 32768)) = 32768 := by rw [hsz, intOfZ_zOfInt]
  have only : ∀ {P : ident → Prop}, P (idOf 85) → ∀ x ∈ sq.fn.tds_send.fn_vars, P x.1 := fun h x hx => by cases List.mem_singleton.1 hx; exact h
  obtain ⟨s1, hm⟩ := E.enter hc (by intro x hx; cases List.mem_singleton.1 hx; show 0 < intOfZ (sizeof ge.genv_cenv (tarray tschar 32768)); omega)
  have g : Tmp (PTree.set (idOf 3) (.Vlong (lr s.length)) (PTree.set (idOf 2) (.Vptr sb (ofs 0)) (PTree.set (idOf 14) (.Vint (ir ty)) (PTree.set (idOf 127) (.Vptr tb (ofs 0)) (create_undef_temps sq.fn.tds_send.fn_temps)))))
      [(idOf 3, .Vlong (lr s.length)), (idOf 2, .Vptr sb (ofs 0)), (idOf 14, .Vint (ir ty)), (idOf 127, .Vptr tb (ofs 0))] := by
    intro x hx; simp only [List.mem_cons, List.not_mem_nil, or_false] at hx
    rcases hx with rfl | rfl | rfl | rfl <;> simp (config := {decide := true}) only [temps_gso, temps_gss]
  change Wp xi ge _ _ _ e (PTree.set (idOf 3) _ (PTree.set (idOf 2) _ (PTree.set (idOf 14) _ (PTree.set (idOf 127) _ _)))) _
  revert g; generalize PTree.set (idOf 3) _ (PTree.set (idOf 2) _ (PTree.set (idOf 14) _ (PTree.set (idOf 127) _ _))) = le1; intro g
  have mp := hm _ iz
  have ep := E.get _ iz
  have rp : Room m1 (V (idOf 85)) 0 32768 := (E.own _ iz).room (n := 32768) hz4
  have ps : V (idOf 85) ≠ sb := E.old msb.valid iz
  generalize hw : V (idOf 85) = pb at *
  let W : block → Z → Prop := fun b' i => Conn tb b' i ∨ b' = pb
  have msb1 := msb.step s1
  have hs1 : Held m1 sb 0 s := msb.held s1 hs id fun _ _ => id
  have re1 := room_tb hc s1 hre
  have pk1 : Mem.load .Mint32 m1 tb (zOfInt (700 : Nat)) = some (.Vint (ir pkt)) := (Mem.load_unchanged_on _ _ _ _ _ _ _ s1.thru.rest (fun i _ => ⟨(A.tds hc).2, fun q => q.elim (A.tds hc).1 id, id⟩) hpk)
  obtain ⟨room, hroom⟩ : ∃ room, room = pkt - 8 := ⟨_, rfl⟩
  have hS : ∀ b i, Span tb 0 NET b i → W b i := fun b i h => .inl ⟨h.1, .inl h.2⟩
  have hP : ∀ {o n} b i, Span pb o n b i → W b i := fun b i h => .inr h.1
  -- leaving
  have leave : ∀ {m'}, Step A tb (fun _ => False) W m1 m' → ∃ m'', Mem.free_list m' (blocks_of_env ge e) = some m'' ∧ Step A tb (fun _ => False) (Conn tb) m m'' := by
    intro m' st
    obtain ⟨m'', hf, s4⟩ := E.exit hm st (only (P := fun i => ¬ False) id)
    refine ⟨m'', hf, ((s1.mono (W' := Conn tb) (fun _ _ => id) fun _ _ _ => False.elim).trans st (fun _ _ => id) fun b' i hv h => h.elim id fun e => (E.old hv iz (hw.trans e.symm)).elim).trans s4
      (fun b' hv ⟨x, hx, e⟩ => (only (P := fun i => V i ≠ b') (E.old hv iz) x hx e).elim) fun _ _ _ => False.elim⟩
  rw [sq.fn.tds_send.fn_body_eq, send_body]
  apply wp_seq; apply wp_seq; apply wp_skip
  have etD : ∀ {le}, PTree.get (idOf 127) le = some (.Vptr tb (ofs 0)) → ∀ {m}, Exec.evalExpr ge e le m tD = some (.Vptr tb (ofs 0)) := fun h _ => by simp only [Exec.evalExpr, h]; rfl
  refine wp_set (eval_cast (w := .Vlong (lr room)) (eval_bin ((eval_fld L.pkt rfl (etD g.tail.tail.tail.head) rfl (by omega)).trans (by rw [Nat.zero_add]; exact pk1)) ev_ci (subk (k := 8) (by omega))) ?_) ?_
  · refine (rfl : _ = some (Common.Values.val.Vlong (Lib.Integers.Int64.repr (Lib.Integers.Int.unsigned (ir (pkt - 8 : Nat)))))).trans ?_
    rw [show Lib.Integers.Int.unsigned (ir (pkt - 8 : Nat)) = zOfInt (pkt - 8 : Nat) from intOfZ_injective (by rw [usg (by omega), intOfZ_zOfInt]), hroom]
  have g1 := g.put (idOf 103) (.Vlong (lr room)) rfl
  revert g1; generalize PTree.set (idOf 103) _ le1 = le2; intro g1
  apply wp_seq; apply wp_seq
  refine wp_calls (K.memset pb 8 (by omega)) (E.none _ (by decide)) (argsC (Homeros.Reader.eval_array ep) rfl (argsC ev_ci rfl (args1 (v := .Vint (ir 8)) (w := .Vlong (lr (8 : Nat))) ev_ci rfl))) ⟨rfl, fun i hi => rp i ⟨by have := hi.1; omega, by have := hi.2; omega⟩⟩ ?_
  rintro t v m2 ⟨rfl, w2, h2⟩
  refine wp_hd (k := 0) (l := List.replicate 8 0) (c := UInt8.ofNat ty) ep (rp.keep w2) (by decide) rfl h2 (eval_cast (eval_tmp g1.tail.tail.tail.head) char_byte) (Homeros.Reader.cast_char _) fun m3 w3 h3 => ?_
  have s3 : Step A tb (fun _ => False) W m1 m3 := (Step.wrote s1.conn ((w2.mono fun _ _ h => ⟨h.1, by have := h.2.1; omega, by have := h.2.2; omega⟩).trans w3) mp.ne mp.own).mono (fun _ _ => id) fun _ _ _ => hP _ _
  apply wp_seq
  let L' : List (ident × val) := [(idOf 103, .Vlong (lr room)), (idOf 127, .Vptr tb (ofs 0))]
  let T : Nat → temp_env → Prop := fun o le' => Tmp le' ((idOf 3, .Vlong (lr (s.length - o : Nat))) :: (idOf 2, .Vptr sb (ofs o)) :: L')
  let R : Nat → Nat → List (List UInt8) → trace → mem → Prop := fun o j p t m' => o ≤ s.length ∧ A.acts t = p.map .put ∧ Step A tb (fun _ => False) W m1 m' ∧ ∃ x1 x2 x3, Held m' pb 0 (hdr ty x1 x2 x3 j)
  let I : Nat → trace → Assn := fun k t e' le' m' => e' = e ∧ ∃ o j p, k = s.length - o ∧ T o le' ∧ R o j p t m' ∧ (o < s.length ∨ o = 0) ∧ packets room ty 1 s = p ++ packets room ty (j + 1) (s.drop o)
  refine wp_loop (I := I) (J := fun k t e' le' m' => e' = e ∧ ∃ o j p, T o le' ∧ R o j p t m' ∧ (o = s.length → packets room ty 1 s = p) ∧ (o < s.length → s.length - o < k ∧ packets room ty 1 s = p ++ packets room ty (j + 1) (s.drop o))) ?_ ?_
    (n := s.length) ⟨rfl, 0, 0, [], by omega, ?_, ⟨Nat.zero_le _, A.nil, s3, 0, 0, 0, h3⟩, .inr rfl, by simp⟩
  case refine_3 =>
    intro x hx
    simp only [L', List.mem_cons, List.not_mem_nil, or_false] at hx
    rcases hx with rfl | rfl | rfl | rfl
    · exact g1.tail.head
    · exact g1.tail.tail.head
    · exact g1.head
    · exact g1.tail.tail.tail.tail.head
  case refine_2 =>
    rintro k t e' le' m' ⟨rfl, o, j, p, gT, ⟨ho, ha, st, hh⟩, h1, h2⟩
    apply wp_seq; apply wp_skip
    refine wp_if (b := !decide (s.length - o = (0 : Nat))) (eval_tmp gT.head) ((Exec.bool_ulong ..).trans (by rw [← lr_eq (by omega) (by omega)]; rfl)) ?_
    by_cases hlt : o < s.length
    · rw [decide_eq_false (by omega)]
      obtain ⟨h3, h4⟩ := h2 hlt
      exact wp_skip ⟨s.length - o, h3, rfl, o, j, p, rfl, gT, ⟨ho, by rw [append_E0, append_E0]; exact ha, st, hh⟩, .inl hlt, h4⟩
    rw [decide_eq_true (by omega)]
    apply wp_break
    have hp := h1 (by omega)
    have gt : PTree.get (idOf 127) le' = some (.Vptr tb (ofs 0)) := gT.tail.tail.tail.head
    apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_sfld (n := 4) (v := .Vint (ir 0)) L.eom rfl (etD gt) rfl rfl rfl ((room_tb s1.conn st re1)) (by omega) ev_ci rfl rfl fun m4 w4 _ => ?_
    have s4 : Step A tb (fun _ => False) W m' m4 := (Step.here st.conn (Homeros.Reader.Only.thru w4) id (fun b q => ⟨id, fun i h => (A.tds st.conn).1 (h.1 ▸ q)⟩) fun i h q => by have := h.2.1; have : intOfZ i < (0 : Nat) + (552 : Nat) := q.2; omega).mono (fun _ _ => id)
      fun _ _ _ h => .inl ⟨h.1, .inr ⟨by have := h.2.1; omega, by have := h.2.2; omega⟩⟩
    have st4 := st.trans s4 (fun _ _ => id) fun _ _ _ => id
    apply wp_seq
    refine wp_calls (K.flush tb) (E.none _ (by decide)) (args1 (eval_net L gt) rfl) ⟨rfl, s4.conn⟩ ?_
    rintro t' v m5 ⟨s5, ok, rfl, a5⟩
    obtain ⟨m6, hf, s6⟩ := leave (st4.trans s5 (fun _ _ => id) fun _ _ _ => hS _ _)
    refine wp_retT (eval_tmp (temps_gss _ _ _)) rfl rfl ⟨m6, hf, s6, p, by rw [← hroom, hp]; exact List.prefix_refl _, ?_⟩
    rw [← hroom]
    cases ok with
    | true => exact .inl ⟨rfl, hp.symm, by simp [A.app, ha, a5]⟩
    | false => exact .inr ⟨rfl, .inr ⟨hp.symm, by simp [A.app, ha, a5]⟩⟩
  rintro k t e' le' m' ⟨rfl, o, j, p, rfl, gT, ⟨ho, ha, st, x1, x2, x3, hh⟩, hlo, hp⟩
  have gt : PTree.get (idOf 127) le' = some (.Vptr tb (ofs 0)) := gT.tail.tail.tail.head
  have gr : PTree.get (idOf 103) le' = some (.Vlong (lr room)) := gT.tail.tail.head
  obtain ⟨k, hk⟩ : ∃ k, k = min (s.length - o) room := ⟨_, rfl⟩
  -- how much goes in this packet
  apply wp_seq; apply wp_seq
  refine Homeros.Reader.wp_tern (b := decide (s.length - o < room)) (v1 := .Vlong (lr (s.length - o : Nat))) (v2 := .Vlong (lr room)) (eval_bin (eval_tmp gT.head) (eval_tmp gr) ((Exec.lt_ll ..).trans (by rw [lr_ltu (by omega) (by omega)]))) rfl
    (eval_cast (eval_tmp gT.head) rfl) (eval_cast (eval_tmp gr) rfl) ?_
  rw [show (if decide (s.length - o < room) then Common.Values.val.Vlong (lr (s.length - o : Nat)) else .Vlong (lr room)) = .Vlong (lr k) by by_cases q : s.length - o < room <;> simp [q, hk] <;> congr 2 <;> omega]
  refine wp_set (eval_tmp (temps_gss _ _ _)) ?_
  have gK := (gT.set (idOf 166) (.Vlong (lr k)) rfl).put (idOf 110) (.Vlong (lr k)) rfl
  revert gK; generalize PTree.set (idOf 110) _ (PTree.set (idOf 166) _ _) = le4; intro gK
  have rp' := mp.room st rp id
  apply wp_seq
  refine wp_hdr ep rp' hh gK.head gK.tail.head (by omega) (by omega) fun m4 w4 h4 => ?_
  have mp' := mp.step st
  have s4 := Step.wrote st.conn w4 mp'.ne mp'.own
  have st4 := st.trans s4 (fun _ _ => id) fun _ _ _ => hP _ _
  have hs4 : Held m4 sb 0 s := msb1.held st4 hs1 id fun i _ h => h.elim (fun h => msb.ne h.1) fun h => ps h.symm
  have hck : ((s.drop o).take k).length = k := by rw [List.length_take, List.length_drop]; omega
  have hsk : Held m4 sb o ((s.drop o).take k) := by
    have := Homeros.Reader.Held.from hs4 ho
    rw [Nat.zero_add] at this
    rw [← List.take_append_drop k (s.drop o)] at this
    exact this.split.1
  have pp : Exec.evalExpr ge e' le4 m4 pA = some (.Vptr pb (ofs 0)) := Homeros.Reader.eval_array ep
  apply wp_seq
  refine wp_calls (K.memcpy pb (0 + 8) sb o ((s.drop o).take k)) (E.none _ (by decide)) (argsC (Homeros.Reader.eval_ixc pp (.inr rfl) 8 (by omega)) rfl (argsC (eval_tmp gK.tail.tail.head) rfl (args1 (eval_tmp gK.head) rfl)))
    ⟨by rw [hck], hsk, fun i hi => (rp'.keep w4) i ⟨by have := hi.1; omega, by have := hi.2; rw [hck] at this; omega⟩, ps, by rw [hck]; omega, by rw [hck]; omega⟩ ?_
  rintro t' v m5 ⟨rfl, -, h5, w5⟩
  have mp4 := mp'.step s4
  have s5 := Step.wrote s4.conn w5 mp4.ne mp4.own
  have st5 := st4.trans s5 (fun _ _ => id) fun _ _ _ => hP _ _
  have h8 := h4.only w5 fun i hi h => by have := h.2.1; have : intOfZ i < (0 : Nat) + (8 : Nat) := hi.2; omega
  have hpk : Held m5 pb 0 (packet ty (j + 1) (decide (k = s.length - o)) ((s.drop o).take k)) := by
    refine Held.append (o := 0) ?_ h5
    rw [hck]; exact h8
  have hlen : (packet ty (j + 1) (decide (k = s.length - o)) ((s.drop o).take k)).length = k + 8 := by
    show (_ ++ _ : List UInt8).length = _
    rw [List.length_append, hck]; exact Nat.add_comm _ _
  have hpq := packets_eq (room := room) (ty := ty) (id := j + 1) (s := s.drop o) (by omega)
  rw [List.length_drop, ← hk] at hpq
  apply wp_seq; apply wp_seq
  refine wp_calls (K.send tb pb (packet ty (j + 1) (decide (k = s.length - o)) ((s.drop o).take k))) (E.none _ (by decide))
    (argsC (eval_net L gK.tail.tail.tail.tail.head) rfl (argsC (Homeros.Reader.eval_array ep) rfl (args1 (w := .Vlong (lr (k + 8 : Nat))) (eval_bin (eval_tmp gK.head) ev_ci (addk (k := 8) (by omega))) rfl)))
    ⟨by rw [hlen], st5.conn, mp4.step s5, hpk, by omega, by omega⟩ ?_
  rintro t' v m6 ⟨s6, ok, rfl, a6⟩
  have st6 := st5.trans s6 (fun _ _ => id) fun _ _ _ => hS _ _
  have asc : t ++ t' = t ++ (E0 ++ t') := rfl
  cases ok with
  | false =>
    refine wp_if (v := .Vint (ir (-1))) (b := true) (eval_tmp (temps_gss _ _ _)) rfl ?_
    obtain ⟨m7, hf, s7⟩ := leave st6
    refine Homeros.Reader.wp_ret rfl ev_neg rfl ⟨m7, hf, s7, p, by rw [← hroom, hp]; exact List.prefix_append _ _, .inr ⟨rfl, .inl ⟨?_, by simp [A.app, ha, a6]⟩⟩⟩
    rw [← hroom, hp, hpq]; simp
  | true =>
    refine wp_if (v := .Vint (ir 0)) (b := false) (eval_tmp (temps_gss _ _ _)) rfl (wp_skip ?_)
    have g6 := gK.set (idOf 167) (.Vint (ir 0)) rfl
    apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_set (eval_bin (eval_tmp g6.tail.tail.head) (eval_tmp g6.head) addc) ?_
    refine wp_set (eval_bin (w := .Vlong (lr k)) (eval_tmp ((temps_gso _ _ (by decide)).trans g6.tail.head)) (eval_tmp ((temps_gso _ _ (by decide)).trans g6.head)) (sub_ll ..)) ?_
    have g7 := (g6.tail.tail.tail.put (idOf 2) (.Vptr sb (ofs (o + k))) rfl).put (idOf 3) (.Vlong (lr (s.length - (o + k) : Nat))) rfl
    refine ⟨rfl, o + k, j + 1, p ++ [packet ty (j + 1) (decide (k = s.length - o)) ((s.drop o).take k)], ?_, ⟨by omega, by simp [A.app, ha, a6], st6, _, _, _, (mp4.step s5).held s6 (h8) id fun _ _ h => mp.ne h.1⟩, fun hq => ?_, fun hq => ⟨by omega, ?_⟩⟩
    · rw [lr_sub, show ((s.length - o : Nat) : Int) - (k : Int) = ((s.length - (o + k) : Nat) : Int) by omega]; exact g7
    · rw [hp, hpq, ite_eq_left (by omega)]
    · rw [hp, hpq, ite_eq_right (by omega), List.append_assoc, List.drop_drop]; rfl

#print axioms tsend_ok
end Homeros.Reader.Sq
