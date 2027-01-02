import HomerosProof.PSimp

/-! # The lexer: each of its functions does what Split.lean says -/

namespace Homeros.Reader.Sp

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source
open Homeros.Split
open Homeros.Reader.Sv (nullP ld8)
open Homeros.Reader.Sq (ev_neg)

variable {xi : ExternalCalls} {ge : genv} {A : Sq.Out xi}



variable {A : Sq.Out xi} {tb rb : block} {s : List UInt8} {e : env} {le : temp_env} {m m' : mem}

/-! ## `tsql_byte` -/

abbrev tTx : type := .Tstruct (idOf 3) at0
abbrev rT : expr := .Etempvar (idOf 62) (tptr tRd)
abbrev rF (i : Nat) (t : type) : expr := .Efield (.Ederef rT tRd) (idOf i) t
abbrev tBuf : type := .Tarray tschar (zOfInt 4096) at0
abbrev readS : statement := skip1 (.Scall (some (idOf 192)) (.Evar (idOf 61) (tfun [tptr tTx, tulong, tptr tschar, tulong] tulong)) [rF 2 (tptr tTx), tmp 63 tulong, rF 6 tBuf, .Esizeof tBuf tulong])
abbrev fillS : statement := .Ssequence (skip1 (.Sassign (rF 4 tulong) (tmp 63 tulong))) (.Ssequence (.Ssequence readS (.Sassign (rF 5 tulong) (tmp 192 tulong)))
  (skip1 (.Sifthenelse (.Eunop .Onotbool (rF 5 tulong) tint) (skip1 (.Sreturn (some neg1))) .Sskip)))
abbrev backS : statement := skip1 (.Sreturn (some (.Ecast (.Ederef (.Ebinop .Oadd (rF 6 tBuf) (.Ebinop .Osub (tmp 63 tulong) (rF 4 tulong) tulong) (tptr tschar)) tschar) tuchar)))
set_option maxRecDepth 100000 in
kernel_rfl byte_body : sp.body.tsql_byte = .Ssequence (skip1 (.Sifthenelse (.Ebinop .Oge (.Ebinop .Osub (tmp 63 tulong) (rF 4 tulong) tulong) (rF 5 tulong) tint) fillS .Sskip)) backS

theorem ch_at {i : Nat} (h : i < s.length) : ch s i = byte s i := by
  unfold ch byte; split
  · simp [List.getD, h]
  · contradiction

theorem eval_rf (gr : PTree.get (idOf 62) le = some (.Vptr rb (ofs 0))) {i d : Nat} {t : type} {c : memory_chunk} (hF : Fld ge tRd (idOf i) d) (hc : access_mode t = .By_value c) (hd : d < 2 ^ 32) :
    Exec.evalExpr ge e le m (rF i t) = Mem.load c m rb (zOfInt d) := by
  have := eval_fld (e := e) (le := le) (m := m) (x := .Ederef rT tRd) (o := 0) (t := t) hF rfl (by simp only [Exec.evalExpr, gr]; rfl) hc (by omega)
  rwa [Nat.zero_add] at this

/-- `(unsigned char)` of a `char`. -/
theorem zsv (a : UInt8) : Lib.Integers.Int.zero_ext (zOfInt 8) (ir (sval a)) = ir a.toNat := by
  have ha := a.toNat_lt
  apply bv32_inj.1; apply BitVec.eq_of_toNat_eq
  have := Lib.Integers.Int.zero_ext_mod_proof_api (zOfInt 8) (ir (sval a)) ⟨by change (0 : _root_.Int) ≤ 8; omega, by change (8 : _root_.Int) < 32; omega⟩
  have h2 := congrArg intOfZ this
  have h3 : ∀ z, intOfZ (ZArith.BinInt.Z.modulo z (zOfInt 256)) = intOfZ z % 256 := fun z => (intOfZ_zOfInt _).trans rfl
  rw [intOfZ_Int_unsigned] at h2
  have h4 := (h2.trans (h3 _))
  rw [intOfZ_Int_unsigned, bv32_ir] at h4
  rw [bv32_ir]
  apply Int.ofNat_inj.1
  refine h4.trans ?_
  simp only [BitVec.toNat_ofInt, sval]
  split <;> omega

theorem addcA {b : block} {p i : Nat} {z : Z} : sem_binary_operation ge.genv_cenv .Oadd (.Vptr b (ofs p)) (.Tarray tschar z at0) (.Vlong (lr i)) tulong m = some (.Vptr b (ofs (p + i))) := by
  rw [Exec.add_aul]; exact congrArg (fun x => some (Common.Values.val.Vptr b x)) (plus_ofs p i)

/-- `return (unsigned char)r->b[i - r->a];` with byte `i` in the window. -/
theorem back_ok (L : LayR ge) {f : function} (hf : f.fn_return = tint) {a n i : Nat} (w : Win A tb rb s m a n) (gr : PTree.get (idOf 62) le = some (.Vptr rb (ofs 0))) (gi : PTree.get (idOf 63) le = some (.Vlong (lr i)))
    (h1 : a ≤ i) (h2 : i < a + n) {N B : temp_env → mem → Prop} {R : val → mem → Prop} (h : R (.Vint (ir (ch s i))) m) : Go A ge f backS N B R empty_env le m := by
  have hl : i < s.length := by rcases w.le with h | h <;> omega
  have hsm := w.small
  have hj : i - a < ((s.drop a).take n).length := by simp only [List.length_take, List.length_drop]; omega
  have hb := w.held.char_at hj
  have hg : ((s.drop a).take n)[i - a] = s[i] := by simp only [List.getElem_take, List.getElem_drop]; congr 1; omega
  rw [hg] at hb
  have ea : Exec.evalExpr ge empty_env le m (.Ebinop .Osub (tmp 63 tulong) (rF 4 tulong) tulong) = some (.Vlong (lr (i - a : Nat))) :=
    eval_bin (eval_tmp gi) ((eval_rf gr L.a rfl (by decide)).trans w.ha) (by rw [show typeof (tmp 63 tulong) = tulong from rfl, show typeof (rF 4 tulong) = tulong from rfl, sub_ll, lr_sub, Int.ofNat_sub h1])
  have eb : Exec.evalExpr ge empty_env le m (rF 6 tBuf) = some (.Vptr rb (ofs 24)) := by
    have := eval_fldA (e := empty_env) (le := le) (m := m) (x := .Ederef rT tRd) (o := 0) (t := tschar) (n := zOfInt 4096) L.b rfl (by simp only [Exec.evalExpr, gr]; rfl)
    exact this
  have ep := eval_bin (t := tptr tschar) (x := .Vptr rb (ofs (24 + (i - a)))) eb ea (addcA)
  refine go_s (go_ret (v := .Vint (ir (ch s i))) ?_ (by rw [hf]; rfl) (free_empty m) h)
  refine eval_cast (v := .Vint (ir (sval s[i]))) ?_ ?_
  · rw [Exec.evalExpr, ep]
    show Mem.load .Mint8signed m rb (Ptrofs.unsigned (ofs (24 + (i - a)))) = _
    rw [unsigned_ofs (by omega)]; exact hb
  · show some (Common.Values.val.Vint (Lib.Integers.Int.zero_ext (zOfInt 8) (ir (sval s[i])))) = _
    rw [zsv]; simp [ch, hl]

theorem byte_ok (L : LayR ge) (hT : ∀ b o i n, Calls xi ge (idOf 61) [tptr tTx, tulong, tptr tschar, tulong] tulong (readSpec A tb s b o i n)) (i : Nat) :
    Satisfies xi ge (.Internal sp.fn.tsql_byte) (byteSpec A tb rb s i) := by
  refine func (le := PTree.set (idOf 63) (.Vlong (lr i)) (PTree.set (idOf 62) (.Vptr rb (ofs 0)) (create_undef_temps sp.fn.tsql_byte.fn_temps))) rfl (by decide) (by decide) rfl ?_
  rintro m ⟨⟨a, n, w⟩, hi⟩
  rw [sp.fn.tsql_byte.fn_body_eq, byte_body]
  generalize hle : PTree.set (idOf 63) _ _ = le
  have gr : PTree.get (idOf 62) le = some (.Vptr rb (ofs 0)) := by rw [← hle, temps_gso _ _ (by decide), temps_gss]
  have gi : PTree.get (idOf 63) le = some (.Vlong (lr i)) := by rw [← hle, temps_gss]
  have ea : ∀ {m : mem} {a : Nat}, Mem.load .Mint64 m rb (zOfInt (8 : Nat)) = some (.Vlong (lr a)) → Exec.evalExpr ge empty_env le m (.Ebinop .Osub (tmp 63 tulong) (rF 4 tulong) tulong) = some (.Vlong (lr ((i : Int) - a))) := fun h =>
    eval_bin (eval_tmp gi) ((eval_rf gr L.a rfl (by decide)).trans h) (by rw [show typeof (tmp 63 tulong) = tulong from rfl, show typeof (rF 4 tulong) = tulong from rfl, sub_ll, lr_sub])
  have hsm := w.small
  have hn : n < 2 ^ 31 := by rcases w.le with h | h <;> omega
  by_cases hin : a ≤ i ∧ i < a + n
  · refine go_seq (go_s (go_if (b := false) (eval_bin (ea w.ha) ((eval_rf gr L.n rfl (by decide)).trans w.hn) ?_) rfl nofun fun _ => go_skip (back_ok L rfl w gr gi hin.1 hin.2 ⟨rfl, .refl w⟩)))
    rw [← Int.ofNat_sub hin.1]; show some (Val.of_bool (!Lib.Integers.Int64.ltu (lr (i - a : Nat)) (lr n))) = _
    rw [lr_ltu (by omega) (by omega), decide_eq_true (by omega)]; rfl
  · refine go_seq (go_s (go_if (b := true) (eval_bin (ea w.ha) ((eval_rf gr L.n rfl (by decide)).trans w.hn) ?_) rfl (fun _ => ?_) nofun))
    · show some (Val.of_bool (!Lib.Integers.Int64.ltu (lr ((i : Int) - a)) (lr n))) = _
      have hlt := w.lt
      have h0 : Lib.Integers.Int64.ltu (lr ((i : Int) - a)) (lr n) = false := by
        by_cases h : a ≤ i
        · rw [← Int.ofNat_sub h, lr_ltu (by omega) (by omega)]; exact decide_eq_false (by omega)
        · obtain ⟨j, hj⟩ : ∃ j : Nat, (j : Int) = i - a + 18446744073709551616 := ⟨((i : Int) - a + 18446744073709551616).toNat, by omega⟩
          have : lr ((i : Int) - a) = lr j := by
            apply bv64_inj.1; rw [bv64_repr, bv64_repr, intOfZ_zOfInt, intOfZ_zOfInt]; apply BitVec.eq_of_toNat_eq; simp only [BitVec.toNat_ofInt]; omega
          rw [this, lr_ltu (by omega) (by omega)]
          rcases w.le with h | h <;> exact decide_eq_false (by omega)
      rw [h0]; rfl
    refine go_seq (go_s ?_)
    have setF : ∀ {m : mem} {d k : Nat} {x : expr} {j : Nat} {N B : temp_env → mem → Prop} {R : val → mem → Prop} {le : temp_env}, PTree.get (idOf 62) le = some (.Vptr rb (ofs 0)) → Fld ge tRd (idOf j) d → d % 8 = 0 → d + 8 ≤ 24 → Room m rb 0 4128 →
        Exec.evalExpr ge empty_env le m x = some (.Vlong (lr k)) → typeof x = tulong → (∀ m', Wrote rb d 8 m m' → Mem.load .Mint64 m' rb (zOfInt d) = some (.Vlong (lr k)) → N le m') → Go A ge sp.fn.tsql_byte (.Sassign (rF j tulong) x) N B R empty_env le m := by
      intro m d k x j N B R le gr hF h8 hd hr hx ht h
      refine wp_sfld (n := 8) (o := 0) (d := d) (v := .Vlong (lr k)) hF rfl (by simp only [Exec.evalExpr, gr]; rfl) rfl rfl (by rw [Nat.zero_add]; exact h8) ?_ (by omega) hx (by rw [ht]; rfl) rfl fun m' hw hl => ⟨A.nil, rfl, h m' (by rw [Nat.zero_add] at hw; exact hw) (by rw [Nat.zero_add] at hl; exact hl)⟩
      intro q hq; exact hr q (by unfold Within at hq ⊢; omega)
    refine setF gr L.a (by decide) (by decide) w.room (eval_tmp gi) rfl fun m1 w1 l1 => ?_
    have s1 := Sq.Step.wrote w.conn w1 w.mine.ne w.mine.own
    have i1 := w.mine.step s1
    have t1 := w.mine.load (n := 8) s1 w.ht rfl id fun q hq hs => by have := hs.2; unfold Within at *; omega
    have r1 := w.mine.room s1 w.room id
    generalize hk : min 4096 (s.length - i) = k
    refine go_seq (go_seq (go_s (go_call (vargs := [.Vptr tb (ofs 0), .Vlong (lr i), .Vptr rb (ofs 24), .Vlong (lr (4096 : Nat))]) (hT rb 24 i 4096) (PTree.gempty _ _)
      (argsC (v := .Vptr tb (ofs 0)) ((eval_rf gr L.t rfl (by decide)).trans t1) rfl (argsC (eval_tmp gi) rfl (argsC (v := .Vptr rb (ofs 24)) ?_ rfl (args1 (v := .Vlong (lr (4096 : Nat))) ?_ rfl))))
      ⟨rfl, s1.conn, i1, fun q hq => r1 q (by unfold Within at *; omega), hi, by decide⟩ fun t v m2 hq => ?_)))
    · exact eval_fldA (e := empty_env) (x := .Ederef rT tRd) (o := 0) (t := tschar) (n := zOfInt 4096) L.b rfl (by simp only [Exec.evalExpr, gr]; rfl)
    · rfl
    obtain ⟨hq, s2, rfl, h2⟩ := hq
    rw [hk]
    refine ⟨hq, ?_⟩
    have i2 := i1.step s2
    have gr' : PTree.get (idOf 62) (set_opttemp (some (idOf 192)) (.Vlong (lr k)) le) = some (.Vptr rb (ofs 0)) := (temps_gso _ _ (by decide)).trans gr
    have gi' : PTree.get (idOf 63) (set_opttemp (some (idOf 192)) (.Vlong (lr k)) le) = some (.Vlong (lr i)) := (temps_gso _ _ (by decide)).trans gi
    refine setF gr' L.n (by decide) (by decide) (i1.room s2 r1 id) (eval_tmp (temps_gss _ _ _)) rfl fun m3 w3 l3 => ?_
    have s3 := Sq.Step.wrote s2.conn w3 i2.ne i2.own
    have s13 : Sq.Step A tb (fun _ => False) (Span rb 16 4104) m1 m3 := (s2.mono (fun _ _ => id) fun _ _ _ h => ⟨h.1, by have := h.2; unfold Within at *; omega⟩).trans s3 (fun _ _ => id) fun _ _ _ h => ⟨h.1, by have := h.2; unfold Within at *; omega⟩
    have s03 : Sq.Step A tb (fun _ => False) (Span rb 8 4112) m m3 := (s1.mono (fun _ _ => id) fun _ _ _ h => ⟨h.1, by have := h.2; unfold Within at *; omega⟩).trans s13 (fun _ _ => id) fun _ _ _ h => ⟨h.1, by have := h.2; unfold Within at *; omega⟩
    have w' : Win A tb rb s m3 i k := {
      ht := w.mine.load (n := 8) s03 w.ht rfl id fun q hq hs => by have := hs.2; unfold Within at *; omega
      ha := i1.load (n := 8) s13 l1 rfl id fun q hq hs => by have := hs.2; unfold Within at *; omega
      hn := l3
      held := by
        have := i2.held s3 h2 id fun q hq hs => by have := hs.2; unfold Within at *; omega
        rwa [List.take_eq_take_iff.2 (show min 4096 (s.drop i).length = min k (s.drop i).length by rw [List.length_drop]; omega)] at this
      cap := by omega
      le := by omega
      lt := hi
      room := w.mine.room s03 w.room id
      mine := w.mine.step s03
      conn := s3.conn
      small := w.small }
    have hsa : Sa A tb rb s m m3 := ⟨s03, _, _, w'⟩
    refine go_s (go_if (b := decide (k = 0)) (eval_un ((eval_rf gr' L.n rfl (by decide)).trans l3) ?_) rfl (fun h => ?_) fun h => go_skip (back_ok L rfl w' gr' gi' (Nat.le_refl _) (by simp at h; omega) ⟨rfl, hsa⟩))
    · show some (Val.of_bool (!!Lib.Integers.Int64.eq (lr k) (lr (0 : Nat)))) = _
      rw [Bool.not_not, lr_eq (by omega) (by decide)]
    · refine go_s (go_ret (v := .Vint (ir (-1))) ev_neg rfl (free_empty _) ⟨?_, hsa⟩)
      rw [ch_ge (by simp at h; omega)]; rfl

/-! ## What the lexer's functions come to, for `run` -/

def cByte (s : List UInt8) : List V → Xs → Prop × V × Xs
  | [.r 0, .l i], x => (True, .i (ch s i), x)
  | _, x => (False, .u, x)
def cIs (p : Int → Bool) : List V → Xs → Prop × V × Xs
  | [.i c], x => (True, bi (p c), x)
  | _, x => (False, .u, x)
def cNumber (s : List UInt8) : List V → Xs → Prop × V × Xs
  | [.r 0, .l p], x => (p ≤ s.length, .l (number s p), x)
  | _, x => (False, .u, x)
/-- strchr of a character that is not NUL, in the string literal. -/
def cChr (sl : List UInt8) : List V → Xs → Prop × V × Xs
  | [.s 0, .i c], x => (0 < c ∧ c < 256, match sl.findIdx? (fun b => (b.toNat : Int) = c) with | some n => .s n | none => .nul, x)
  | _, x => (False, .u, x)

/-- The functions of `L`. -/
def lexF (s sl : List UInt8) (L : List ident) : Fns where
  ty f := if f ∈ L then
      if f = idOf 64 then some ([tptr tRd, tulong], tint)
      else if f = idOf 71 then some ([tptr tRd, tulong], tulong)
      else if f = idOf 57 then some ([tptr tschar, tint], tptr tschar)
      else some ([tint], tint)
    else none
  call f := if f = idOf 64 then cByte s else if f = idOf 71 then cNumber s else if f = idOf 57 then cChr sl
    else if f = idOf 66 then cIs isSpace else if f = idOf 67 then cIs isDigit else if f = idOf 68 then cIs isId else if f = idOf 82 then cIs isBlank else fun _ x => (False, .u, x)
  wr k t := t = tint ∧ (k = (0, idOf 7) ∨ k = (1, k0))

theorem ch_in {s : List UInt8} {i : Nat} : InInt (ch s i) := by
  unfold ch; split
  · have := s[i].toNat_lt; exact ⟨by omega, by omega⟩
  · exact ⟨by decide, by decide⟩

/-- Memory while a function of the lexer runs: `m₀` when it began. -/
structure J (A : Sq.Out xi) (tb rb : block) (s : List UInt8) (E : Env) (W : block → Z → Prop) (m₀ : mem) (x : Xs) (m : mem) : Prop where
  rx : Rx E x m
  step : Sq.Step A tb (fun _ => False) W m₀ m
  win : ∃ a n, Win A tb rb s m a n
  pl : ∀ k j o, E.fo k j = some o → Sq.Mine A tb m (E.at_ k).1 ∧ ((E.at_ k).1 = rb → 4120 ≤ (E.at_ k).2 + o)
  st : 0 < E.sl.length → Sq.Mine A tb m E.sb ∧ E.sb ≠ rb

variable {E : Env} {W : block → Z → Prop} {m₀ : mem} {x : Xs}

theorem J.sa (h : J A tb rb s E W m₀ x m) (hW : ∀ b i, Span rb 8 4112 b i → W b i) (k : Sa A tb rb s m m') : J A tb rb s E W m₀ x m' where
  step := h.step.trans k.step (fun _ _ => id) fun b i _ => hW b i
  win := k.win
  pl a j o ho := ⟨(h.pl a j o ho).1.step k.step, (h.pl a j o ho).2⟩
  st hl := ⟨(h.st hl).1.step k.step, (h.st hl).2⟩
  rx := by
    refine ⟨fun a j o ho => ?_, ?_⟩
    · have h1 := h.rx.one a j o ho
      obtain ⟨hm, hp⟩ := h.pl a j o ho
      have far : ∀ {n : Nat} i, Within ((E.at_ a).2 + o) n i → ¬ Span rb 8 4112 (E.at_ a).1 i := fun i hi hs => by
        have := hp hs.1; have := hs.2; unfold Within at *; omega
      revert h1; cases x (a, j) with
      | i n => exact fun h1 => ⟨hm.load k.step h1.1 rfl id far, h1.2⟩
      | l n => exact fun h1 => ⟨hm.load k.step h1.1 rfl id far, h1.2⟩
      | _ => exact id
    · by_cases hl : 0 < E.sl.length
      · exact (h.st hl).1.held k.step h.rx.str id fun i _ hs => (h.st hl).2 hs.1
      · have := List.eq_nil_of_length_eq_zero (Nat.eq_zero_of_not_pos hl); rw [this]; exact Held.nil _ _ _

/-- A function of numbers alone. -/
def isSpec (A : Sq.Out xi) (p : Int → Bool) (c : Int) : FunSpec where
  pre args _ := args = [.Vint (ir c)] ∧ InInt c
  post _ m t v m' := A.acts t = [] ∧ v = Val.of_bool (p c) ∧ m' = m
def numberSpec (A : Sq.Out xi) (tb rb : block) (s : List UInt8) (p : Nat) : FunSpec where
  pre args m := args = [.Vptr rb (ofs 0), .Vlong (lr p)] ∧ ((∃ a n, Win A tb rb s m a n) ∧ p ≤ s.length)
  post _ m t v m' := A.acts t = [] ∧ v = .Vlong (lr (number s p)) ∧ Sa A tb rb s m m'

/-- strchr (outside): the first `c` in the string, or NULL. -/
def chrSpec (A : Sq.Out xi) (b : block) (l : List UInt8) (c : Int) : FunSpec where
  pre args m := args = [.Vptr b (ofs 0), .Vint (ir c)] ∧ Held m b 0 (l ++ [0]) ∧ 0 ∉ l ∧ 0 < c ∧ c < 256
  post _ m t v m' := A.acts t = [] ∧ (v = match (l ++ [0]).findIdx? (fun b : UInt8 => (b.toNat : Int) = c) with | some n => .Vptr b (ofs n) | none => .Vlong (lr 0)) ∧ m' = m

/-- What is proved of a function that the lexer calls. -/
inductive Has (xi : ExternalCalls) (ge : genv) (A : Sq.Out xi) (tb rb : block) (s : List UInt8) (sb : block) (sl : List UInt8) : ident → Prop
  | byte (h : ∀ i, Calls xi ge (idOf 64) [tptr tRd, tulong] tint (byteSpec A tb rb s i)) : Has xi ge A tb rb s sb sl (idOf 64)
  | number (h : ∀ p, Calls xi ge (idOf 71) [tptr tRd, tulong] tulong (numberSpec A tb rb s p)) : Has xi ge A tb rb s sb sl (idOf 71)
  | chr (l : List UInt8) (hl : sl = l ++ [0]) (h0 : 0 ∉ l) (h : ∀ c, Calls xi ge (idOf 57) [tptr tschar, tint] (tptr tschar) (chrSpec A sb l c)) : Has xi ge A tb rb s sb sl (idOf 57)
  | space (h : ∀ c, Calls xi ge (idOf 66) [tint] tint (isSpec A isSpace c)) : Has xi ge A tb rb s sb sl (idOf 66)
  | digit (h : ∀ c, Calls xi ge (idOf 67) [tint] tint (isSpec A isDigit c)) : Has xi ge A tb rb s sb sl (idOf 67)
  | ident (h : ∀ c, Calls xi ge (idOf 68) [tint] tint (isSpec A isId c)) : Has xi ge A tb rb s sb sl (idOf 68)
  | blank (h : ∀ c, Calls xi ge (idOf 82) [tint] tint (isSpec A isBlank c)) : Has xi ge A tb rb s sb sl (idOf 82)

theorem does_is {p : Int → Bool} {g : ident} {vs : List V} {I : Xs → mem → Prop} (h : ∀ c, Calls xi ge g [tint] tint (isSpec A p c)) (hp : (cIs p vs x).1) (ho : ∀ v ∈ vs, v.ok E) (hI : I x m) :
    ∃ S, Calls xi ge g [tint] tint S ∧ S.pre (vs.map (val' E)) m ∧ ∀ tr v m', S.post (vs.map (val' E)) m tr v m' → A.acts tr = [] ∧ Is E (cIs p vs x).2.1 (some v) ∧ I (cIs p vs x).2.2 m' := by
  unfold cIs at *
  split at hp
  · refine ⟨_, h _, ⟨rfl, ho _ (.head _)⟩, ?_⟩
    rintro tr v m' ⟨hq, rfl, rfl⟩
    exact ⟨hq, is_bi rfl, hI⟩
  · exact hp.elim

theorem lexRuns {L : List ident} (hF : Fits ge e E) (h0 : E.at_ 0 = (rb, 0)) (hW : ∀ b i, Span rb 8 4112 b i → W b i) (hN : ∀ f ∈ L, PTree.get f e = none) (hL : ∀ f ∈ L, Has xi ge A tb rb s E.sb E.sl f)
    (hi : ∀ {k o x m n}, k = (0, idOf 7) ∨ k = (1, k0) → E.fo k.1 k.2 = some o → J A tb rb s E W m₀ x m → InInt n → ∃ m', Mem.store .Mint32 m (E.at_ k.1).1 (zOfInt ((E.at_ k.1).2 + o : Nat)) (.Vint (ir n)) = some m' ∧ J A tb rb s E W m₀ (put x k (.i n)) m') :
    Runs A ge e (lexF s E.sl L) E (J A tb rb s E W m₀) where
  fits := hF
  rx := J.rx
  nov f t h := by
    simp only [lexF] at h
    split at h
    · exact hN f ‹_›
    · cases h
  si h := hi h.2
  sl h := by obtain ⟨h, -⟩ := h; cases h
  call := by
    intro f ts t vs x m ht hp ho hI
    have hf : f ∈ L := by
      simp only [lexF] at ht; split at ht
      · assumption
      · cases ht
    have h := hL f hf
    simp only [lexF, ite_eq_left hf] at ht
    have at0 : val' E (.r 0) = .Vptr rb (ofs 0) := by rw [val', h0]
    cases h with
    | byte h =>
      cases ht; change (cByte s vs x).1 at hp; show ∃ S, _ ∧ _ ∧ ∀ tr v m', _ → _ ∧ Is E (cByte s vs x).2.1 _ ∧ J _ _ _ _ _ _ _ (cByte s vs x).2.2 _
      unfold cByte at *
      split at hp
      · refine ⟨_, h _, ⟨by rw [List.map, at0]; rfl, hI.win, ho _ (.tail _ (.head _))⟩, ?_⟩
        rintro tr v m' ⟨hq, rfl, hs⟩
        exact ⟨hq, is_i rfl ch_in, hI.sa hW hs⟩
      · exact hp.elim
    | number h =>
      cases ht; change (cNumber s vs x).1 at hp; show ∃ S, _ ∧ _ ∧ ∀ tr v m', _ → _ ∧ Is E (cNumber s vs x).2.1 _ ∧ J _ _ _ _ _ _ _ (cNumber s vs x).2.2 _
      unfold cNumber at *
      split at hp
      · refine ⟨_, h _, ⟨by rw [List.map, at0]; rfl, hI.win, hp⟩, ?_⟩
        rintro tr v m' ⟨hq, rfl, hs⟩
        obtain ⟨a, n, w⟩ := hs.win
        exact ⟨hq, is_l rfl (by have := number_le hp; have := w.small; omega), hI.sa hW hs⟩
      · exact hp.elim
    | chr l hsl h0 h =>
      cases ht; change (cChr E.sl vs x).1 at hp; show ∃ S, _ ∧ _ ∧ ∀ tr v m', _ → _ ∧ Is E (cChr E.sl vs x).2.1 _ ∧ J _ _ _ _ _ _ _ (cChr E.sl vs x).2.2 _
      unfold cChr at *
      split at hp
      · refine ⟨_, h _, ⟨rfl, by rw [← hsl]; exact hI.rx.str, h0, hp⟩, ?_⟩
        rintro tr v m' ⟨hq, rfl, rfl⟩
        refine ⟨hq, ?_, hI⟩
        rw [← hsl]
        split
        · rename_i n hn
          exact .inr ⟨rfl, (List.findIdx?_eq_some_iff_getElem.1 hn).1⟩
        · exact .inr ⟨rfl, trivial⟩
      · exact hp.elim
    | space h => cases ht; exact does_is h hp ho hI
    | digit h => cases ht; exact does_is h hp ho hI
    | ident h => cases ht; exact does_is h hp ho hI
    | blank h => cases ht; exact does_is h hp ho hI

/-! ## The classes of characters -/

/-- Nothing in memory matters. -/
def E0' : Env := { at_ := fun _ => (k0, 0), sk := fun _ => k0, fo := fun _ _ => none, var := fun _ => none, sid := k0, sb := k0, sl := [] }
/-- is_digit, if `d`. -/
def calls0 (d : Bool) : Fns := { ty := fun f => if d = true ∧ f = idOf 67 then some ([tint], tint) else none, call := fun _ => cIs isDigit, wr := fun _ _ => False }

theorem runs0 {d : Bool} (hD : d = true → ∀ c, Calls xi ge (idOf 67) [tint] tint (isSpec A isDigit c)) {m₀ : mem} : Runs A ge empty_env (calls0 d) E0' (fun _ m => m = m₀) where
  fits := ⟨fun _ => by show 0 < 2 ^ 32; decide, fun _ _ h => (nomatch h), fun _ _ _ _ h => (nomatch h), fun _ _ _ h => (nomatch h), fun h => (nomatch h), by show 0 < 1000; decide⟩
  rx _ := ⟨fun _ _ _ h => (nomatch h), Held.nil _ _ _⟩
  nov _ _ _ := PTree.gempty _ _
  call {f ts t vs x m} ht hp ho hI := by
    simp only [calls0] at ht; split at ht
    · rename_i h; obtain ⟨h1, rfl⟩ := h; cases ht; exact does_is (I := fun _ m => m = m₀) (hD h1) hp ho hI
    · cases ht
  si h := h.elim
  sl h := h.elim

/-- The two parts of `a; b`. -/
def fst' : statement → statement | .Ssequence a _ => a | s => s
def snd' : statement → statement | .Ssequence _ b => b | s => s

/-- A function `a; return t;` of one character. -/
theorem is_ok {d : Bool} (hD : d = true → ∀ c, Calls xi ge (idOf 67) [tint] tint (isSpec A isDigit c)) {fn : function} {a : statement} {t : Nat} {p : Int → Bool} (hv : fn.fn_vars = []) (hf : fn.fn_params = [(idOf 65, tint)]) (hr : fn.fn_return = tint)
    (hd : ∀ y ∈ fn.fn_temps.map Prod.fst, idOf 65 ≠ y) (hb : fn.fn_body = .Ssequence a (.Sreturn (some (tmp t tint))))
    (h : ∀ c, InInt c → To (calls0 d) E0' a [(idOf 65, .i c)] (lk []) [(idOf t, bi (p c))] (lk [])) (c : Int) :
    Satisfies xi ge (.Internal fn) (isSpec A p c) := by
  have := func (ge := ge) (A := A) (args := [.Vint (ir c)]) (P := fun _ => InInt c) (R := fun m v m' => v = Val.of_bool (p c) ∧ m' = m) hv (by rw [hf]; simp) (by rw [hf]; intro x hx y hy; simp only [List.map, List.mem_singleton] at hx; subst hx; exact hd y hy)
    (le := PTree.set (idOf 65) (.Vint (ir c)) (create_undef_temps fn.fn_temps)) (by rw [hf]; rfl) ?_
  · exact this
  · intro m hc
    rw [hb]
    refine go_seq (go_to (runs0 (m₀ := m) hD) ⟨?_, rfl⟩ (h c hc) fun le m' k => ?_)
    · intro i; show Is _ (if i = idOf 65 then _ else _) _
      split
      · subst_vars; rw [temps_gss]; exact is_i rfl hc
      · exact .u
    · refine go_rv (runs0 hD) k (v := bi (p c)) ?_ trivial ?_
      · rw [hr]; rn []
      · exact ⟨of_bi, k.i⟩

set_option maxRecDepth 100000
kernel_rfl space_body : sp.body.is_space = .Ssequence (fst' sp.body.is_space) (.Sreturn (some (tmp 196 tint)))
theorem space_ok (c : Int) : Satisfies xi ge (.Internal sp.fn.is_space) (isSpec A isSpace c) := by
  refine is_ok (d := false) nofun rfl rfl rfl (by decide) space_body (fun c hc => ?_) c
  constructor <;> rn [sp.body.is_space, fst', calls0, cIs] <;> rfl
kernel_rfl digit_body : sp.body.is_digit = .Ssequence (fst' sp.body.is_digit) (.Sreturn (some (tmp 192 tint)))
theorem digit_ok (c : Int) : Satisfies xi ge (.Internal sp.fn.is_digit) (isSpec A isDigit c) := by
  refine is_ok (d := false) nofun rfl rfl rfl (by decide) digit_body (fun c hc => ?_) c
  constructor <;> rn [sp.body.is_digit, fst', calls0, cIs] <;> rfl
kernel_rfl blank_body : sp.body.blank = .Ssequence (fst' sp.body.blank) (.Sreturn (some (tmp 193 tint)))
theorem blank_ok (c : Int) : Satisfies xi ge (.Internal sp.fn.blank) (isSpec A isBlank c) := by
  refine is_ok (d := false) nofun rfl rfl rfl (by decide) blank_body (fun c hc => ?_) c
  constructor <;> rn [sp.body.blank, fst', calls0, cIs] <;> rfl
kernel_rfl id_body : sp.body.is_id = .Ssequence (fst' sp.body.is_id) (.Sreturn (some (tmp 199 tint)))
theorem id_ok (hD : ∀ c, Calls xi ge (idOf 67) [tint] tint (isSpec A isDigit c)) (c : Int) : Satisfies xi ge (.Internal sp.fn.is_id) (isSpec A isId c) := by
  refine is_ok (d := true) (fun _ => hD) rfl rfl rfl (by decide) id_body (fun c hc => ?_) c
  constructor <;> rn [sp.body.is_id, fst', calls0, cIs]
  rfl

end Homeros.Reader.Sp
